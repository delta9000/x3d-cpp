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
#include "InlineExpand.hpp"
#include "PathConfine.hpp"

#include <any>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

using namespace x3d::codec;
namespace runtime = x3d::runtime;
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
  write(content / "parent_absolute.x3d", parentWith((root / "outside.x3d").string()));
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

namespace {
const char *kSharedChild =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<X3D profile=\"Interchange\" version=\"4.0\"><head/><Scene>\n"
    "  <Transform DEF=\"T\" translation=\"1 2 3\"><Shape DEF=\"S\"><Box/></Shape></Transform>\n"
    "  <Shape USE=\"S\"/>\n"
    "  <TimeSensor DEF=\"C\" loop=\"true\"/>\n"
    "  <PositionInterpolator DEF=\"P\" key=\"0 1\" keyValue=\"0 0 0 1 0 0\"/>\n"
    "  <ROUTE fromNode=\"C\" fromField=\"fraction_changed\" toNode=\"P\" toField=\"set_fraction\"/>\n"
    "  <ROUTE fromNode=\"P\" fromField=\"value_changed\" toNode=\"T\" toField=\"set_translation\"/>\n"
    "</Scene></X3D>\n";

std::string parentNaming(const std::string &url, int count,
                         const std::string &profile = "Interchange") {
  std::string s = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                  "<X3D profile=\"" + profile + "\" version=\"4.0\"><head/><Scene>\n";
  for (int i = 0; i < count; ++i) s += "  <Inline url=\"" + url + "\"/>\n";
  return s + "</Scene></X3D>\n";
}

std::vector<std::shared_ptr<x3d::runtime::Scene>> mounted(const x3d::runtime::Scene &scene) {
  std::vector<std::shared_ptr<x3d::runtime::Scene>> out;
  for (const auto &root : scene.rootNodes)
    if (const auto it = scene.expandedInlineScenes.find(root); it != scene.expandedInlineScenes.end())
      out.push_back(it->second);
  return out;
}

x3d::core::SFVec3f translationOf(const x3d::runtime::Scene &child) {
  const auto &node = *child.defs.at("T");
  return std::any_cast<x3d::core::SFVec3f>(x3d::runtime::findField(node, "translation")->get(node));
}

// Each mount is its own document: no node, DEF, ROUTE or edit is shared.
void checkIndependent(const std::vector<std::shared_ptr<x3d::runtime::Scene>> &children) {
  std::unordered_set<const x3d::nodes::X3DNode *> nodes;
  for (const auto &child : children) {
    REQUIRE(child);
    REQUIRE(child->rootNodes.size() == 4);
    CHECK(child->routes.size() == 2);
    // DEF/USE sharing holds inside a mount.
    const auto &t = *child->defs.at("T");
    const auto kids = std::any_cast<x3d::runtime::MFNode>(x3d::runtime::findField(t, "children")->get(t));
    REQUIRE(kids.size() == 1);
    CHECK(kids.front() == child->defs.at("S"));
    CHECK(child->rootNodes[1] == child->defs.at("S"));
    for (const auto &[name, node] : child->defs) CHECK(nodes.insert(node.get()).second);
    CHECK(translationOf(*child) == x3d::core::SFVec3f{1, 2, 3});
  }
  auto &first = *children.front()->defs.at("T");
  x3d::runtime::findField(first, "translation")->set(first, std::any(x3d::core::SFVec3f{7, 7, 7}));
  for (std::size_t i = 1; i < children.size(); ++i)
    CHECK(translationOf(*children[i]) == x3d::core::SFVec3f{1, 2, 3});
}
} // namespace

TEST_CASE("Inlines naming one file in a pass share its parse but not its nodes") {
  const fs::path root = fs::temp_directory_path() / "x3d_inline_shared_parse_test";
  std::error_code ec;
  fs::remove_all(root, ec);
  write(root / "child.x3d", kSharedChild);
  write(root / "parent.x3d", parentNaming("child.x3d", 3));
  write(root / "single.x3d", parentNaming("child.x3d", 1));
  write(root / "script.x3d",
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<X3D profile=\"Immersive\" version=\"4.0\"><head/><Scene>\n"
        "  <Script DEF=\"T\"><![CDATA[ecmascript: function initialize() {}]]></Script>\n"
        "</Scene></X3D>\n");
  write(root / "scripts.x3d", parentNaming("script.x3d", 2, "Immersive"));
  const auto file = [&](const char *name) { return (root / name).string(); };

  SUBCASE("eager load: every request still reaches the resolver") {
    int calls = 0;
    const auto local = makeLocalFileInlineResolver(root.string());
    const runtime::InlineResolver counted = [&](const std::vector<std::string> &urls,
                                                const std::string &base) {
      ++calls;
      return local(urls, base);
    };
    auto doc = parseFile(file("parent.x3d"), root.string(), {}, localFileProtoResolver, counted);
    CHECK(calls == 3);
    const auto children = mounted(doc.scene);
    REQUIRE(children.size() == 3);
    CHECK(doc.scene.resolvedInlineRoutes.size() == 6);
    checkIndependent(children);
  }

  SUBCASE("eager load charges each use as a fresh parse would") {
    const auto one = parseFile(file("single.x3d")).parseStats.nodes;
    const auto three = parseFile(file("parent.x3d")).parseStats.nodes;
    CHECK(three == 3 * one); // one Inline and one child document per use
    ParseLimits limits;
    limits.maxNodes = three;
    CHECK_NOTHROW(parseFile(file("parent.x3d"), "", limits));
    limits.maxNodes = three - 1;
    CHECK_THROWS_AS(parseFile(file("parent.x3d"), "", limits), x3d::ParseResourceLimitError);
  }

  SUBCASE("deferred mounts in one pass are independent") {
    auto doc = parseFile(file("parent.x3d"), root.string(), {}, localFileProtoResolver,
                         [](const auto &urls, const auto &) -> std::shared_ptr<runtime::Scene> {
                           throw runtime::InlinePendingError(urls.at(0));
                         });
    CHECK(mounted(doc.scene).empty());
    std::vector<runtime::InlineWarning> warnings;
    runtime::expandInlines(doc.scene, makeLocalFileInlineResolver(root.string()), root.string(),
                           warnings);
    const auto children = mounted(doc.scene);
    REQUIRE(children.size() == 3);
    checkIndependent(children);
  }

  SUBCASE("a document a clone cannot reproduce is parsed for every use") {
    auto doc = parseFile(file("scripts.x3d"));
    const auto children = mounted(doc.scene);
    REQUIRE(children.size() == 2);
    CHECK(children[0]->defs.at("T") != children[1]->defs.at("T"));
    CHECK(children[0]->defs.at("T")->nodeTypeName() == "Script");
  }

  fs::remove_all(root, ec);
}
