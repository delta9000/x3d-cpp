// inline_confine_test.cpp
// SEC-3 regression for the default resolvers' call sites (X3DParse.cpp), not
// just confineLocalIncludePath itself (that unit is covered by
// path_confine_test.cpp). localFileInlineResolver used to build
// `baseUrl + "/" + url` with only a leading-'/' check, so an Inline url such as
// `../../outside.x3d` escaped the scene directory and was read verbatim — the
// same arbitrary-read the PROTO resolver was already hardened against.
//
// This test drives the real front door (parseFile) over a temp directory
// layout and asserts:
//   1. an Inline `../` escape above the confine root does not resolve (no
//      child scene spliced in, no read of the outside file), and
//   2. Inlines that stay inside the root still resolve (the guard must not
//      over-block), and
//   3. the cycle a -> b -> a still terminates (cycle guard intact on the new
//      canonical keys).
//
// Hermetic: builds a temp directory layout, asserts, tears it down.

#include "doctest/doctest.h"
#include "X3DParse.hpp"

#include <any>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

using namespace x3d::codec;
namespace fs = std::filesystem;

namespace {
void write(const fs::path &p, const std::string &content) {
  fs::create_directories(p.parent_path());
  std::ofstream(p) << content;
}

const char *kParent = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                      "<X3D profile=\"Interchange\" version=\"4.0\"><head/>"
                      "<Scene>\n"
                      "  <Inline url=\"%url%\"/>\n"
                      "</Scene></X3D>\n";

std::string parentWith(const std::string &url) {
  std::string s = kParent;
  s.replace(s.find("%url%"), 5, url);
  return s;
}

// These fixtures place their single authored Inline at the scene root.
bool rootInlineLoaded(const x3d::runtime::X3DDocument &doc) {
  REQUIRE(doc.scene.rootNodes.size() == 1);
  const auto &root = doc.scene.rootNodes.front();
  REQUIRE(root->nodeTypeName() == "Inline");
  return doc.scene.expandedInlineScenes.contains(root);
}

} // namespace

TEST_CASE("Inline urls are confined to the top-level file directory") {
  // <root>/Content/{parent_escape.x3d, parent_ok.x3d, cycle_a.x3d,
  // cycle_b.x3d, child.x3d} and <root>/outside.x3d above the Content tree.
  // parseFile defaults the confine root to the top-level file's own directory,
  // so Content/ is the root for every parse below.
  const fs::path root = fs::temp_directory_path() / "x3d_inline_confine_test";
  std::error_code ec;
  fs::remove_all(root, ec);
  const fs::path content = root / "Content";
  write(content / "child.x3d",
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<X3D profile=\"Interchange\" version=\"4.0\"><head/><Scene>\n"
        "  <Shape/>\n"
        "</Scene></X3D>\n");
  // A uniquely identifiable payload so an over-permissive resolver would be
  // observable (its DEF would appear in the parent's scene after splicing).
  write(root / "outside.x3d",
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<X3D profile=\"Interchange\" version=\"4.0\"><head/><Scene>\n"
        "  <Shape DEF='ESCAPED_LEAK'/>\n"
        "</Scene></X3D>\n");
  write(content / "parent_escape.x3d", parentWith("../outside.x3d"));
  write(content / "parent_deep_escape.x3d", parentWith("../../outside.x3d"));
  write(content / "parent_absolute.x3d", parentWith(root / "outside.x3d"));
  write(content / "parent_ok.x3d", parentWith("child.x3d"));
  write(content / "parent_dotted.x3d", parentWith("./child.x3d"));
  write(content / "cycle_a.x3d", parentWith("cycle_b.x3d"));
  write(content / "cycle_b.x3d", parentWith("cycle_a.x3d"));

  SUBCASE("a ../ escape is refused and does not leak") {
    // (1) SEC-3: escapes above the confine root are refused by the default
    // Inline resolver — the Inline stays un-expanded, and the outside file's
    // DEF must not leak into the parent scene.
    auto doc = parseFile((content / "parent_escape.x3d").string());
    CHECK_MESSAGE((!rootInlineLoaded(doc)),
                  "default Inline resolver: ../ escape above the root is not expanded");
    CHECK_MESSAGE((doc.scene.resolve("ESCAPED_LEAK") == nullptr),
                  "default Inline resolver: escaped file's contents do not leak");
  }

  SUBCASE("a ../../ escape is refused") {
    auto doc = parseFile((content / "parent_deep_escape.x3d").string());
    CHECK_MESSAGE((!rootInlineLoaded(doc)),
                  "default Inline resolver: ../../ escape above the root is not expanded");
  }

  SUBCASE("an absolute url is refused") {
    auto doc = parseFile((content / "parent_absolute.x3d").string());
    CHECK_MESSAGE((!rootInlineLoaded(doc)),
                  "default Inline resolver: absolute url is not expanded");
  }

  SUBCASE("a sibling inside the root expands") {
    // (2) The guard must not over-block: a sibling within the root resolves
    // (the Inline owns a loaded child scene), and a ./ spelling of the
    // same file resolves identically (SEC-4 canonical key).
    auto doc = parseFile((content / "parent_ok.x3d").string());
    CHECK_MESSAGE((rootInlineLoaded(doc)),
                  "default Inline resolver: sibling within the root still expands");
    REQUIRE(doc.scene.expandedInlineScenes.at(doc.scene.rootNodes.front())->rootNodes.size() == 1);
    CHECK(doc.scene.expandedInlineScenes.at(doc.scene.rootNodes.front())->rootNodes.front()->nodeTypeName() == "Shape");
  }

  SUBCASE("a ./ spelling of a sibling expands") {
    auto doc = parseFile((content / "parent_dotted.x3d").string());
    CHECK_MESSAGE((rootInlineLoaded(doc)),
                  "default Inline resolver: ./ spelling of a sibling still expands");
  }

  SUBCASE("an a -> b -> a cycle terminates") {
    // (3) Cycle termination survives the canonical-key change (a -> b -> a).
    auto doc = parseFile((content / "cycle_a.x3d").string());
    CHECK_MESSAGE((doc.scene.rootNodes.size() >= 1), "inline cycle a -> b -> a terminates");
  }

  fs::remove_all(root, ec);
}

#ifndef _WIN32
TEST_CASE("a backslash in a POSIX filename is not a path separator") {
  // On POSIX a backslash is an ordinary filename character. parseFile used to split
  // the base directory on it, so `dir/a\\b.x3d` got base `dir/a`, and the
  // sibling Inline `child.x3d` was looked up (and confined) under `dir/a/`.
  const fs::path root = fs::temp_directory_path() / "x3d_backslash_name_test";
  std::error_code ec;
  fs::remove_all(root, ec);
  write(root / "child.x3d",
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<X3D profile=\"Interchange\" version=\"4.0\"><head/><Scene>\n"
        "  <Shape/>\n"
        "</Scene></X3D>\n");
  write(root / "a\\b.x3d", parentWith("child.x3d"));
  auto doc = parseFile((root / "a\\b.x3d").string());
  CHECK_MESSAGE((rootInlineLoaded(doc)),
                "the sibling Inline resolves against the file's real directory");
  fs::remove_all(root, ec);
}
#endif
