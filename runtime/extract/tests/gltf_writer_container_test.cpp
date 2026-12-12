#include "gltf_writer_test_detail.hpp"

#include <clocale>

using namespace x3d::test::gltf_writer_detail;

TEST_SUITE_BEGIN("gltf_writer_container");

TEST_CASE("glb: an empty scene is a valid, bufferless asset") {
  const Glb g = exportScene("");
  CHECK(has(g.json, "\"asset\":{\"version\":\"2.0\""));
  CHECK(has(g.json, "\"scenes\":[{}]"));
  CHECK(!has(g.json, "\"buffers\""));
  CHECK(g.bin.empty());
  CHECK(g.report.nodes == 0);
}

TEST_CASE("glb: numbers are written with '.' whatever LC_NUMERIC is") {
  // snprintf follows LC_NUMERIC; a comma-decimal locale must not reach JSON.
  // Only the write runs under that locale (parsing is not under test here).
  const std::string text = "<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>"
                           "<PhysicalMaterial metallic='0.25' roughness='0.5'/></Appearance><Box/>"
                           "</Shape></Scene></X3D>";
  sdk::X3DDocument doc = sdk::parseDocument(text, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  sdk::SceneExtractor ex(ctx, doc.scene);
  const auto frame = ex.fullSnapshot();

  const char *previous = std::setlocale(LC_NUMERIC, nullptr);
  const std::string saved = previous ? previous : "C";
  const char *comma = nullptr;
  for (const char *name : {"de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "fr_FR.utf8", "de_DE"})
    if ((comma = std::setlocale(LC_NUMERIC, name))) break;
  if (!comma) MESSAGE("no comma-decimal locale installed; checking under the C locale");
  const std::string glb = sdk::writeGlb(ex, frame.added);
  std::setlocale(LC_NUMERIC, saved.c_str());

  REQUIRE(glb.size() >= 20);
  const std::string json = glb.substr(20, u32(glb, 12));
  CHECK(has(json, "\"metallicFactor\":0.25,\"roughnessFactor\":0.5"));
  CHECK(x3d::json::parse(json));
}

TEST_CASE("glb: malformed UTF-8 in a name becomes U+FFFD in the JSON chunk") {
  const Glb g = exportScene("<Transform DEF='Bad\xff" "Name' translation='1 0 0'>"
                            "<Shape><Box/></Shape></Transform>");
  CHECK_FALSE(has(g.json, "\xff"));
  CHECK(has(g.json, "Bad\xEF\xBF\xBDName"));
}

TEST_SUITE_END();
