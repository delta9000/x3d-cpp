#include "doctest/doctest.h"
// SFEnum/MFEnum readers accept MFString-style quoted tokens.

#include "ProtoNameMaps.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/sdk.hpp"
#include <string>

namespace sdk = x3d::sdk;

static const char *kScene = R"X3D(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0"><Scene>
  <NavigationInfo type='"FLY" "EXAMINE" "ANY"'/>
</Scene></X3D>)X3D";

static void expectKept(const sdk::X3DDocument &d, const std::string &label) {
  // Each writer must round the authored MFEnum back out (not drop it).
  std::string x = sdk::XmlWriter().writeDocument(d);
  std::string j = sdk::JsonWriter().writeDocument(d);
  std::string v = sdk::VrmlWriter().writeDocument(d);
  CHECK_MESSAGE((x.find("FLY") != std::string::npos && x.find("EXAMINE") != std::string::npos),
        (label + ": XML retains MFEnum tokens"));
  CHECK_MESSAGE((j.find("FLY") != std::string::npos && j.find("EXAMINE") != std::string::npos),
        (label + ": JSON retains MFEnum tokens"));
  CHECK_MESSAGE((v.find("FLY") != std::string::npos && v.find("EXAMINE") != std::string::npos),
        (label + ": VRML retains MFEnum tokens"));
}

TEST_CASE("enum quote: quoted SFEnum and MFEnum tokens survive every encoding") {
  sdk::X3DDocument orig = sdk::parseDocument(kScene, sdk::Encoding::XML);
  expectKept(orig, "parse(XML)");
  // Reparse each encoding's output and confirm the tokens still survive — proves
  // the quoted form every writer emits is accepted by every reader.
  expectKept(sdk::parseDocument(sdk::XmlWriter().writeDocument(orig),  sdk::Encoding::XML),         "rt(XML)");
  expectKept(sdk::parseDocument(sdk::JsonWriter().writeDocument(orig), sdk::Encoding::JSON),        "rt(JSON)");
  expectKept(sdk::parseDocument(sdk::VrmlWriter().writeDocument(orig), sdk::Encoding::ClassicVRML), "rt(VRML)");
}

// The readers' name->type lookup is derived from the writers' fieldTypeName(),
// so the two directions cannot drift apart. Every named type round-trips;
// "SFString"/"MFString" resolve to the string types (not SFEnum/MFEnum, which
// fieldTypeName() also spells that way); an unknown name falls back to SFString.
TEST_CASE("fieldTypeFromName inverts fieldTypeName") {
  using x3d::codec::fieldTypeFromName;
  using x3d::codec::fieldTypeName;
  using x3d::core::X3DFieldType;
  for (int i = 0; i < static_cast<int>(X3DFieldType::SFEnum); ++i) {
    const auto t = static_cast<X3DFieldType>(i);
    CHECK(fieldTypeFromName(fieldTypeName(t)) == t);
  }
  CHECK(fieldTypeFromName("SFString") == X3DFieldType::SFString);
  CHECK(fieldTypeFromName("MFString") == X3DFieldType::MFString);
  CHECK(fieldTypeFromName("SFVec3f") == X3DFieldType::SFVec3f);
  CHECK(fieldTypeFromName("SFFrobnicator") == X3DFieldType::SFString);
  CHECK(fieldTypeFromName("") == X3DFieldType::SFString);
}

// X3D 4.1 respelled some tokens (SPHERE-LOCAL -> SPHERE_LOCAL, CAMERASPACENORMAL
// -> CAMERA_SPACE_NORMAL, SPEED-1 -> SPEED_1). Readers take either spelling;
// writers use the spelling of the version the document declares.
static std::string respellScene(const char *version, const char *mode,
                                const char *applied) {
  return std::string(R"(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Full" version=")") + version + R"("><Scene>
  <Shape><IndexedFaceSet coordIndex="0 1 2 -1">
    <Coordinate point="0 0 0 1 0 0 0 1 0"/>
    <TextureCoordinateGenerator mode=")" + mode + R"("/>
  </IndexedFaceSet></Shape>
  <CollisionCollection appliedParameters=')" + applied + R"('/>
</Scene></X3D>)";
}

static std::string enumOf(const sdk::X3DDocument &d, const std::string &type,
                          const std::string &field) {
  std::string out;
  x3d::runtime::detail::forEachNode(d.scene, [&](x3d::nodes::X3DNode *n) {
    if (n->nodeTypeName() != type) return;
    for (const auto &f : n->fields())
      if (f.x3dName == field && f.getEnumString) out = f.getEnumString(*n);
  });
  return out;
}

TEST_CASE("FontStyle justify keeps empty alignment positions in every encoding") {
  const auto xml = sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <Shape><Text string='"H"'><FontStyle justify='"" "MIDDLE"'/></Text></Shape>
      </Scene></X3D>)", sdk::Encoding::XML);
  CHECK(enumOf(xml, "FontStyle", "justify") == "BEGIN MIDDLE");

  const auto classic = sdk::parseDocument(
      "#X3D V4.0 utf8\nPROFILE Full\n"
      R"(Shape { geometry Text { string ["H"] fontStyle FontStyle { justify ["" "END"] } } })",
      sdk::Encoding::ClassicVRML);
  CHECK(enumOf(classic, "FontStyle", "justify") == "BEGIN END");

  const auto json = sdk::parseDocument(R"({"X3D": {"@profile": "Full", "@version": "4.0",
      "Scene": {"-children": [{"Shape": {"-geometry": {"Text": {"@string": ["H"],
      "-fontStyle": {"FontStyle": {"@justify": ["END", ""]}}}}}}]}}})",
      sdk::Encoding::JSON);
  CHECK(enumOf(json, "FontStyle", "justify") == "END FIRST");
}

TEST_CASE("ScreenFontStyle keeps both justification axes across encodings") {
  const auto xml = sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <Shape><Text><ScreenFontStyle justify='"" "MIDDLE"'/></Text></Shape>
      </Scene></X3D>)", sdk::Encoding::XML);
  CHECK(enumOf(xml, "ScreenFontStyle", "justify") == "BEGIN MIDDLE");

  const auto classic = sdk::parseDocument(
      "#X3D V4.0 utf8\nPROFILE Full\n"
      R"(Shape { geometry Text { fontStyle ScreenFontStyle { justify ["" "END"] } } })",
      sdk::Encoding::ClassicVRML);
  CHECK(enumOf(classic, "ScreenFontStyle", "justify") == "BEGIN END");

  const auto json = sdk::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0",
      "Scene":{"-children":[{"Shape":{"-geometry":{"Text":{
      "-fontStyle":{"ScreenFontStyle":{"@justify":["END",""]}}}}}}]}}})",
      sdk::Encoding::JSON);
  CHECK(enumOf(json, "ScreenFontStyle", "justify") == "END FIRST");
}

TEST_CASE("enum respelling: either spelling reads, writers follow the version") {
  for (const char *version : {"4.0", "4.1"}) {
    for (auto spelling :
         {std::pair{"SPHERE-LOCAL", R"("BOUNCE" "SPEED-1")"},
          std::pair{"SPHERE_LOCAL", R"("BOUNCE" "SPEED_1")"}}) {
      // Plain locals: clang 14 cannot capture structured bindings in CAPTURE.
      const char *mode = spelling.first;
      const char *applied = spelling.second;
      CAPTURE(version);
      CAPTURE(mode);
      const auto d = sdk::parseDocument(respellScene(version, mode, applied),
                                        sdk::Encoding::XML);
      CHECK(enumOf(d, "TextureCoordinateGenerator", "mode") == "SPHERE_LOCAL");
      CHECK(enumOf(d, "CollisionCollection", "appliedParameters") == "BOUNCE SPEED_1");
      const bool legacy = std::string(version) == "4.0";
      const std::string wantMode = legacy ? "SPHERE-LOCAL" : "SPHERE_LOCAL";
      const std::string wantSpeed = legacy ? "SPEED-1" : "SPEED_1";
      const std::string other = legacy ? "SPHERE_LOCAL" : "SPHERE-LOCAL";
      for (const std::string &out :
           {sdk::XmlWriter().writeDocument(d), sdk::JsonWriter().writeDocument(d),
            sdk::VrmlWriter().writeDocument(d)}) {
        CHECK(out.find(wantMode) != std::string::npos);
        CHECK(out.find(other) == std::string::npos);
        CHECK(out.find(wantSpeed) != std::string::npos);
      }
      // Nothing is reported as an unknown token.
      for (const auto &w : d.readerWarnings) CHECK(w.detail.find("SPHERE") == std::string::npos);
    }
  }
}

TEST_CASE("enum respelling: token mapping helpers") {
  using x3d::core::canonicalEnumTokens;
  using x3d::core::enumTokensForVersion;
  CHECK(canonicalEnumTokens("CAMERASPACENORMAL") == "CAMERA_SPACE_NORMAL");
  CHECK(canonicalEnumTokens("BOUNCE SLIP-2") == "BOUNCE SLIP_2");
  CHECK(canonicalEnumTokens("SPHERE") == "SPHERE");
  CHECK(enumTokensForVersion("CAMERA_SPACE_NORMAL", 4, 0) == "CAMERASPACENORMAL");
  CHECK(enumTokensForVersion("CAMERA_SPACE_NORMAL", 3, 3) == "CAMERASPACENORMAL");
  CHECK(enumTokensForVersion("CAMERA_SPACE_NORMAL", 4, 1) == "CAMERA_SPACE_NORMAL");
  CHECK(enumTokensForVersion("BOUNCE SLIP_2", 4, 0) == "BOUNCE SLIP-2");
}

// X3D 4.1 GaussianSplats.orientations is the first MFQuaternion field; every
// encoding carries it.
TEST_CASE("quaternion fields survive every encoding") {
  const char *scene = R"X3D(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Full" version="4.1"><Scene>
  <GaussianSplats positions="0 0 0 1 0 0" orientations="0 0 0 1 0.5 0.5 0.5 0.5"/>
</Scene></X3D>)X3D";
  auto orientations = [](const sdk::X3DDocument &d) {
    std::vector<x3d::core::SFQuaternion> out;
    x3d::runtime::detail::forEachNode(d.scene, [&](x3d::nodes::X3DNode *n) {
      if (n->nodeTypeName() != "GaussianSplats") return;
      for (const auto &f : n->fields())
        if (f.x3dName == "orientations")
          out = std::any_cast<std::vector<x3d::core::SFQuaternion>>(f.get(*n));
    });
    return out;
  };
  const auto d = sdk::parseDocument(scene, sdk::Encoding::XML);
  const std::vector<x3d::core::SFQuaternion> want{{0, 0, 0, 1}, {0.5, 0.5, 0.5, 0.5}};
  CHECK(orientations(d) == want);
  CHECK(orientations(sdk::parseDocument(sdk::XmlWriter().writeDocument(d), sdk::Encoding::XML)) == want);
  CHECK(orientations(sdk::parseDocument(sdk::JsonWriter().writeDocument(d), sdk::Encoding::JSON)) == want);
  CHECK(orientations(sdk::parseDocument(sdk::VrmlWriter().writeDocument(d), sdk::Encoding::ClassicVRML)) == want);
}

TEST_CASE("enum quote: enumerated values are written as X3D strings") {
  // ISO/IEC 19776-1 and 19776-2 define no enumeration type: each is an SFString
  // or MFString, so XML quotes every value of a list and ClassicVRML quotes all.
  const auto doc = sdk::parseDocument(R"X3D(<X3D profile="Immersive" version="4.0"><Scene>
  <Fog fogType="EXPONENTIAL"/>
  <Shape><Text string='"A"'><FontStyle justify='"MIDDLE" "END"' style="BOLD"/></Text></Shape>
</Scene></X3D>)X3D", sdk::Encoding::XML);
  const std::string xml = sdk::XmlWriter().writeDocument(doc);
  CHECK(xml.find("justify=\"&quot;MIDDLE&quot; &quot;END&quot;\"") != std::string::npos);
  CHECK(xml.find("style=\"BOLD\"") != std::string::npos);
  const std::string classic = sdk::VrmlWriter().writeDocument(doc);
  CHECK(classic.find("justify [ \"MIDDLE\" \"END\" ]") != std::string::npos);
  CHECK(classic.find("style \"BOLD\"") != std::string::npos);
  CHECK(classic.find("fogType \"EXPONENTIAL\"") != std::string::npos);
  CHECK(sdk::XmlWriter().writeDocument(sdk::parseDocument(classic, sdk::Encoding::ClassicVRML)).find(
            "justify=\"&quot;MIDDLE&quot; &quot;END&quot;\"") != std::string::npos);
}
