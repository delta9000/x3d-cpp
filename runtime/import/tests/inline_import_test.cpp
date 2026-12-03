// inline_import_test.cpp — meshInlineResolver: an X3D 4.1 InlineGeometry (or
// an Inline) names a mesh file the import library reads, also from a nested
// X3D document loaded through the same resolver.
#include "ImportInlineResolver.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"
#include "FieldRead.hpp"

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace x3d::runtime;

namespace {

void write(const fs::path &path, const std::string &text) {
  std::ofstream(path, std::ios::binary) << text;
}

std::string document(const std::string &body) {
  return "<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>";
}

std::shared_ptr<x3d::nodes::X3DNode> geometryOf(Scene &scene, const char *shape) {
  auto node = scene.resolve(shape);
  REQUIRE(node);
  const x3d::core::FieldInfo *f = findField(*node, "geometry");
  return std::any_cast<std::shared_ptr<x3d::nodes::X3DNode>>(f->get(*node));
}

} // namespace

TEST_CASE("meshInlineResolver: InlineGeometry reads a glTF file") {
  const fs::path dir = fs::temp_directory_path() / "x3d_inline_import_test";
  fs::remove_all(dir);
  fs::create_directories(dir / "sub");
  fs::copy_file(fs::path(X3D_IMPORT_FIXTURES) / "twobox.glb", dir / "sub" / "twobox.glb");
  write(dir / "sub" / "part.x3d",
        document(R"(<Shape DEF='Inner'><InlineGeometry url='"twobox.glb"'/></Shape>)"));
  write(dir / "scene.x3d", document(R"(
<Shape DEF='Direct'><InlineGeometry DEF='IG' solid='true' url='"sub/twobox.glb"'/></Shape>
<Inline url='"sub/part.x3d"'/>)"));

  auto doc = x3d::codec::parseFile((dir / "scene.x3d").string(), "", {},
                                   x3d::codec::localFileProtoResolver,
                                   importer::meshInlineResolver());
  for (const auto &w : doc.inlineWarnings) MESSAGE(w.detail);
  CHECK(doc.inlineWarnings.empty());
  auto direct = geometryOf(doc.scene, "Direct");
  REQUIRE(direct);
  CHECK(direct->nodeTypeName() == "IndexedTriangleSet");
  const x3d::core::FieldInfo *solid = findField(*direct, "solid");
  CHECK(std::any_cast<bool>(solid->get(*direct)));

  // The nested document's InlineGeometry loaded through the same resolver.
  bool nested = false;
  for (const auto &[node, original] : doc.scene.expandedInlines)
    if (original && original->nodeTypeName() == "InlineGeometry" && original.get() !=
        doc.scene.resolve("IG").get())
      nested = node->nodeTypeName() == "IndexedTriangleSet";
  CHECK(nested);
  fs::remove_all(dir);
}
