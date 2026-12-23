#include "gltf_writer_test_detail.hpp"

#include <algorithm>

using namespace x3d::test::gltf_writer_detail;

TEST_SUITE_BEGIN("gltf_writer_materials");

TEST_CASE("glb: material models map to PBR, unlit and alpha") {
  const Glb g = exportScene(
      "<Shape><Appearance><PhysicalMaterial baseColor='0.2 0.4 0.6' "
      "  metallic='0.25' roughness='0.5' emissiveColor='0 0 1'/></Appearance>"
      "  <Sphere/></Shape>"
      "<Shape><Appearance><Material transparency='0.5'/></Appearance>"
      "  <Sphere/></Shape>"
      "<Shape><Appearance><UnlitMaterial emissiveColor='0 1 0'/></Appearance>"
      "  <Sphere/></Shape>");
  CHECK(g.report.materials == 3);
  CHECK(has(g.json, "\"baseColorFactor\":[0.200000003,0.400000006,0.600000024,1]"));
  CHECK(has(g.json, "\"metallicFactor\":0.25,\"roughnessFactor\":0.5"));
  CHECK(has(g.json, "\"emissiveFactor\":[0,0,1]"));
  CHECK(has(g.json, "0.5],\"metallicFactor\":0"));
  CHECK(has(g.json, "\"alphaMode\":\"BLEND\""));
  CHECK(has(g.json, "\"baseColorFactor\":[0,1,0,1]"));
  CHECK(has(g.json, "\"extensions\":{\"KHR_materials_unlit\":{}}"));
  CHECK(has(g.json, "\"extensionsUsed\":[\"KHR_materials_unlit\"]"));
}

TEST_CASE("glb: alphaMode follows the Appearance, and AUTO blends what carries alpha") {
  const char *tri = "<IndexedFaceSet coordIndex='0 1 2 -1'>"
                    "<Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet>";
  auto shape = [&](const char *appearance, const char *geometry) {
    return exportScene((std::string("<Shape><Appearance ") + appearance +
                        "><Material transparency='0.5'/></Appearance>" + geometry + "</Shape>")
                           .c_str());
  };
  // 12.4.2: OPAQUE ignores the alpha it still writes; MASK cuts out at alphaCutoff.
  const Glb opaque = shape("alphaMode='OPAQUE'", tri);
  CHECK(has(opaque.json, "0.5],\"metallicFactor\":0"));
  CHECK(!has(opaque.json, "\"alphaMode\""));
  const Glb mask = shape("alphaMode='MASK' alphaCutoff='0.25'", tri);
  CHECK(has(mask.json, "\"alphaMode\":\"MASK\",\"alphaCutoff\":0.25"));
  const Glb blend = shape("alphaMode='BLEND'", tri);
  CHECK(has(blend.json, "\"alphaMode\":\"BLEND\""));
  const Glb automatic = shape("", tri);
  CHECK(has(automatic.json, "\"alphaMode\":\"BLEND\""));

  // 17.2.2.3: a ColorRGBA node replaces the alpha (COLOR_0 multiplies the
  // factor, so the factor's alpha goes to 1); a Color node keeps the material's.
  const Glb rgba = shape("", "<IndexedFaceSet coordIndex='0 1 2 -1'>"
                             "<Coordinate point='0 0 0 1 0 0 0 1 0'/>"
                             "<ColorRGBA color='1 0 0 0.25 0 1 0 0.25 0 0 1 0.25'/></IndexedFaceSet>");
  CHECK(has(rgba.json, "\"baseColorFactor\":[1,1,1,1]"));
  CHECK(has(rgba.json, "\"alphaMode\":\"BLEND\""));
  const Glb rgb = shape("", "<IndexedFaceSet coordIndex='0 1 2 -1'>"
                            "<Coordinate point='0 0 0 1 0 0 0 1 0'/>"
                            "<Color color='1 0 0 0 1 0 0 0 1'/></IndexedFaceSet>");
  CHECK(has(rgb.json, "\"baseColorFactor\":[1,1,1,0.5]"));
  CHECK(has(rgb.json, "\"alphaMode\":\"BLEND\""));
}

TEST_CASE("glb: url textures are referenced and t is flipped") {
  const Glb g = exportScene(
      "<Shape><Appearance><Material/>"
      "  <ImageTexture url='\"wood.tga\" \"wood.PNG\"' repeatS='false'/>"
      "</Appearance>"
      "<IndexedFaceSet coordIndex='0 1 2 -1' texCoordIndex='0 1 2 -1'>"
      "  <Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "  <TextureCoordinate point='0 0 1 0 0 1'/>"
      "</IndexedFaceSet></Shape>"
      "<Shape><Appearance><Material/><PixelTexture image='1 1 1 255'/>"
      "</Appearance><Box/></Shape>");
  CHECK(g.report.textures == 2);
  CHECK(g.report.droppedTextures == 0);
  CHECK(g.report.embeddedImages == 1); // the PixelTexture
  CHECK(has(g.json, "\"images\":[{\"uri\":\"wood.PNG\"},{\"bufferView\":"));
  CHECK(has(g.json, "\"mimeType\":\"image/png\""));
  CHECK(has(g.json, "\"samplers\":[{\"wrapS\":33071,\"wrapT\":10497}"));
  CHECK(has(g.json, "\"baseColorTexture\":{\"index\":0}"));
  CHECK(has(g.json, "\"TEXCOORD_0\":"));
  // The first mesh's views are position, normal, texcoord: 3 vertices each.
  // t = 0,0,1 authored becomes 1,1,0.
  const std::size_t uv = 3 * 12 * 2;
  auto f = [&](std::size_t i) {
    float v;
    std::memcpy(&v, g.bin.data() + uv + i * 4, 4);
    return v;
  };
  float tsum = f(1) + f(3) + f(5);
  CHECK(tsum == doctest::Approx(2.0f));
}

TEST_CASE("glb: a PixelTexture is embedded as a PNG, top row first") {
  // 1x2 RGB: X3D lists the bottom row first, so red is the bottom pixel.
  const Glb g = exportScene(
      "<Shape><Appearance><Material/>"
      "<PixelTexture image='1 2 3 0xFF0000 0x0000FF'/></Appearance><Box/></Shape>");
  REQUIRE(g.report.embeddedImages == 1);
  const std::size_t at = g.bin.find(std::string("\x89PNG\r\n\x1a\n", 8));
  REQUIRE(at != std::string::npos);
  CHECK(at % 4 == 0);
  // IHDR: width 1, height 2, depth 8, colour type 2 (RGB).
  const unsigned char *ihdr =
      reinterpret_cast<const unsigned char *>(g.bin.data()) + at + 16;
  CHECK(ihdr[3] == 1);
  CHECK(ihdr[7] == 2);
  CHECK(ihdr[8] == 8);
  CHECK(ihdr[9] == 2);
  // IDAT payload: zlib header (2), stored-block header (5), then two rows of
  // filter byte + RGB. The first row is the image's top: blue.
  const std::size_t idat = g.bin.find("IDAT", at);
  REQUIRE(idat != std::string::npos);
  const unsigned char *rows =
      reinterpret_cast<const unsigned char *>(g.bin.data()) + idat + 4 + 7;
  CHECK(rows[0] == 0);
  CHECK(rows[1] == 0x00);
  CHECK(rows[3] == 0xFF); // blue on top
  CHECK(rows[5] == 0xFF); // red below
  CHECK(rows[7] == 0x00);
  // One image shared by a second shape using an equal PixelTexture.
  const Glb two = exportScene(
      "<Shape><Appearance><Material/><PixelTexture image='1 1 1 255'/>"
      "</Appearance><Box/></Shape>"
      "<Shape><Appearance><Material/><PixelTexture image='1 1 1 255'/>"
      "</Appearance><Sphere/></Shape>");
  CHECK(two.report.embeddedImages == 1);
}

// An unlit X3D surface takes its colour from the emissive colour and texture:
// an Appearance with a texture and no Material (§12.2.5), or
// UnlitMaterial.emissiveTexture. KHR_materials_unlit reads the base colour.
TEST_CASE("glb: textures on unlit surfaces are the base colour texture") {
  const Glb g = exportScene(
      "<Shape><Appearance><ImageTexture url='\"photo.jpg\"'/></Appearance>"
      "  <Box/></Shape>"
      "<Shape><Appearance><PixelTexture image='1 1 3 0x00FF00'/></Appearance>"
      "  <Box/></Shape>"
      "<Shape><Appearance><UnlitMaterial emissiveColor='1 0 0'>"
      "  <ImageTexture containerField='emissiveTexture' url='\"glow.png\"'/>"
      "  <ImageTexture containerField='normalTexture' url='\"n.png\"'/>"
      "</UnlitMaterial></Appearance><Box/></Shape>");
  CHECK(g.report.textures == 3);
  CHECK(g.report.droppedTextures == 0);
  CHECK(g.report.unmappedTextureSlots == 1); // the unlit shape's normal map
  CHECK(g.report.embeddedImages == 1);
  CHECK(g.report.externalImages == 2);
  CHECK(count(g.json, "\"baseColorTexture\"") == 3);
  CHECK(count(g.json, "KHR_materials_unlit\":{}") == 3);
  CHECK(!has(g.json, "\"emissiveTexture\""));
  CHECK(!has(g.json, "\"normalTexture\""));
  CHECK(has(g.json, "\"baseColorFactor\":[1,0,0,1]"));
  CHECK(has(g.json, "{\"uri\":\"photo.jpg\"}"));
  CHECK(has(g.json, "{\"uri\":\"glow.png\"}"));
}

// UnlitMaterial colours are display-space (ADR-0027); glTF's are linear.
TEST_CASE("glb: unlit colours are decoded from sRGB, lit ones are not") {
  const Glb g = exportScene(
      "<Shape><Appearance><UnlitMaterial emissiveColor='0.5 1 0'/></Appearance><Box/></Shape>"
      "<Shape><Appearance><PhysicalMaterial baseColor='0.5 1 0'/></Appearance><Box/></Shape>");
  CHECK(has(g.json, "\"baseColorFactor\":[0.2140411"));
  CHECK(has(g.json, "\"baseColorFactor\":[0.5,1,0,1]"));
}

TEST_CASE("glb: out-of-range material values are clamped to valid glTF") {
  const Glb g = exportScene(
      "<Shape><Appearance><Material diffuseColor='2 -1 0.5' transparency='-3'/>"
      "</Appearance><Box/></Shape>"
      "<Shape><Appearance><PhysicalMaterial metallic='4' roughness='-2'/>"
      "</Appearance><Box/></Shape>");
  CHECK(has(g.json, "\"baseColorFactor\":[1,0,0.5,1]"));
  CHECK(has(g.json, "\"metallicFactor\":1,\"roughnessFactor\":0"));
}

TEST_CASE("glb: readImage embeds PNG and JPEG files and falls back to the url") {
  sdk::GltfWriteOptions options;
  std::vector<std::string> asked;
  options.readImage = [&](const std::string &url, const std::string &) {
    asked.push_back(url);
    if (url == "a.png") return std::string("\x89PNG\r\n\x1a\n-png-bytes-", 19);
    if (url == "b.jpg") return std::string("\xFF\xD8\xFF-jpeg-bytes-");
    if (url == "liar.png") return std::string("GIF89a not what it says");
    return std::string();
  };
  const std::string shape = "<Shape><Appearance><Material/><ImageTexture url='\"";
  const Glb g = exportScene(shape + "a.png\"'/></Appearance><Box/></Shape>" +
                            shape + "b.jpg\"'/></Appearance><Sphere/></Shape>" +
                            shape + "a.png\"'/></Appearance><Cone/></Shape>" +
                            shape + "liar.png\"'/></Appearance><Cylinder/></Shape>" +
                            shape + "gone.png\"'/></Appearance><Box/></Shape>",
                            options);
  CHECK(g.report.embeddedImages == 2); // a.png once, b.jpg
  CHECK(g.report.externalImages == 2); // liar.png, gone.png
  CHECK(count(g.json, "\"mimeType\":\"image/png\"") == 1);
  CHECK(count(g.json, "\"mimeType\":\"image/jpeg\"") == 1);
  CHECK(has(g.json, "{\"uri\":\"liar.png\"}"));
  CHECK(has(g.json, "{\"uri\":\"gone.png\"}"));
  CHECK(has(g.bin, "-png-bytes-"));
  CHECK(has(g.bin, "-jpeg-bytes-"));
  CHECK(std::count(asked.begin(), asked.end(), "a.png") == 1); // read once
}

TEST_CASE("glb: TextureProperties boundary modes govern the sampler wrap") {
  // §18.4.9: with a TextureProperties node the texture's repeatS/T are ignored.
  const Glb g = exportScene(
      "<Shape><Appearance><Material/>"
      "  <ImageTexture url='\"wood.png\"' repeatS='true' repeatT='false'>"
      "    <TextureProperties boundaryModeS='CLAMP_TO_EDGE' boundaryModeT='MIRRORED_REPEAT'/>"
      "  </ImageTexture>"
      "</Appearance><Box/></Shape>");
  CHECK(has(g.json, "\"samplers\":[{\"wrapS\":33071,\"wrapT\":33648}"));
}

TEST_CASE("glb: a black emissiveColor keeps its emissiveTexture dark") {
  // The texture multiplies the colour, in X3D as in glTF, and both default to black.
  auto shape = [](const char *color) {
    return exportScene(std::string("<Shape><Appearance><Material ") + color +
                       "><ImageTexture containerField='emissiveTexture' url='\"glow.png\"'/>"
                       "</Material></Appearance><Box/></Shape>");
  };
  const Glb black = shape("");
  CHECK(has(black.json, "\"emissiveTexture\""));
  CHECK(!has(black.json, "\"emissiveFactor\""));
  CHECK(has(shape("emissiveColor='1 1 1'").json, "\"emissiveFactor\":[1,1,1]"));
}

TEST_CASE("glb: TextureProperties filters become the sampler's") {
  auto sampler = [](const std::string &properties) {
    return exportScene("<Shape><Appearance><ImageTexture url='\"a.png\"'>" + properties +
                       "</ImageTexture></Appearance><Box/></Shape>").json;
  };
  CHECK(has(sampler("<TextureProperties magnificationFilter='NEAREST_PIXEL' "
                    "minificationFilter='AVG_PIXEL_NEAREST_MIPMAP'/>"),
            "\"samplers\":[{\"magFilter\":9728,\"minFilter\":9985,\"wrapS\":"));
  CHECK(has(sampler("<TextureProperties magnificationFilter='AVG_PIXEL' "
                    "minificationFilter='NEAREST_PIXEL_AVG_MIPMAP'/>"),
            "\"samplers\":[{\"magFilter\":9729,\"minFilter\":9986,\"wrapS\":"));
  // DEFAULT and FASTEST are left to the viewer.
  CHECK(has(sampler("<TextureProperties minificationFilter='FASTEST'/>"),
            "\"samplers\":[{\"wrapS\":"));
  CHECK(has(sampler(""), "\"samplers\":[{\"wrapS\":"));
}

TEST_CASE("glb: an external image url is written as a valid URI") {
  const Glb g = exportScene(
      "<Shape><Appearance><ImageTexture url='\"my tex%20100%.png\"'/></Appearance><Box/></Shape>");
  CHECK(has(g.json, "{\"uri\":\"my%20tex%20100%25.png\"}"));
}

TEST_CASE("glb: materials and meshes keep their DEF names") {
  const Glb g = exportScene(
      "<Shape><Appearance><Material DEF='Red'/></Appearance><Box DEF='Crate'/></Shape>"
      "<Transform translation='3 0 0'><Shape><Appearance><Material USE='Red'/></Appearance>"
      "<Box USE='Crate'/></Shape></Transform>");
  CHECK(g.report.materials == 1);
  CHECK(g.report.meshes == 1);
  CHECK(has(g.json, "\"name\":\"Red\"}]"));
  CHECK(has(g.json, "\"name\":\"Crate\"}]"));
}

TEST_SUITE_END();
