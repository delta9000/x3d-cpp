#include "validate_test_detail.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/PixelTexture3D.hpp"
#include "x3d/nodes/ScreenFontStyle.hpp"
#include "x3d/nodes/Text.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_appearance");

TEST_CASE("validate checks projector distance sentinels and open field of view bounds") {
  const auto invalid = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                             R"(<TextureProjector nearDistance="-0.5" fieldOfView="0"/>)"
                             R"(<TextureProjectorParallel farDistance="0"/>)"
                             R"(<TextureProjector fieldOfView="3.141592653589793"/>)"
                             R"(</Scene></X3D>)");
  const auto diagnostics = only(invalid, Category::Range);
  REQUIRE(diagnostics.size() == 4);
  CHECK(diagnostics[0].message.find("TextureProjector.nearDistance: PROJECTOR_DISTANCE") != std::string::npos);
  CHECK(diagnostics[1].message.find("TextureProjector.fieldOfView: PROJECTOR_FIELD_OF_VIEW") != std::string::npos);
  CHECK(diagnostics[2].message.find("TextureProjectorParallel.farDistance: PROJECTOR_DISTANCE") != std::string::npos);
  CHECK(diagnostics[3].message.find("TextureProjector.fieldOfView: PROJECTOR_FIELD_OF_VIEW") != std::string::npos);

  const auto valid = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                           R"(<TextureProjector nearDistance="-1" farDistance="0.01" fieldOfView="3.1415925"/>)"
                           R"(<TextureProjectorParallel nearDistance="1" farDistance="-1"/>)"
                           R"(</Scene></X3D>)");
  CHECK(only(valid, Category::Range).empty());
}

TEST_CASE("Full profile uses the Text string count and character limits") {
  const auto document = [](const std::string &strings) {
    return parse(("<X3D version='4.0' profile='Full'><Scene><Shape><Text DEF='Label' string='" +
                  strings + "'/></Shape></Scene></X3D>").c_str());
  };
  std::string line;
  for (int i = 0; i < 100; ++i) line += "\xc3\xa9";
  std::string lines;
  for (int i = 0; i < 100; ++i) lines += "\"" + line + "\" ";
  auto boundary = document(lines);
  CHECK(sdk::validate(boundary).diagnostics.empty());
  auto session = sdk::RuntimeSession::create(std::move(boundary));
  const auto label = std::dynamic_pointer_cast<x3d::nodes::Text>(session->scene().resolve("Label"));
  REQUIRE(label);
  session->tick(0);
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
  REQUIRE(mesh);
  CHECK(mesh->positions.size() == 100 * 100 * 4);
  CHECK(mesh->indices.size() == 100 * 100 * 6);
  CHECK(label->getLineBounds().size() == 100);
  const auto issues = only(document(lines + "\"" + line + "a\""), Category::ProfileLimit);
  REQUIRE(issues.size() == 2);
  CHECK(std::ranges::any_of(issues, [](const auto &issue) {
    return bare(issue.message) == "Text.string allows at most 100 strings in Full";
  }));
  CHECK(std::ranges::any_of(issues, [](const auto &issue) {
    return bare(issue.message) == "Text.string allows at most 100 characters per string in Full";
  }));
}

TEST_CASE("validate checks Layout alignment and LayoutGroup placement") {
  const auto valid = parse(R"(<X3D version='4.0'><Scene><LayerSet><LayoutLayer>)"
                           R"(<LayoutGroup><Layout align='"CENTER"'/><LayoutGroup>)"
                           R"(<Layout align='"RIGHT" "TOP"'/></LayoutGroup></LayoutGroup>)"
                           R"(</LayoutLayer></LayerSet></Scene></X3D>)");
  CHECK(only(valid, Category::Value).empty());
  CHECK(only(valid, Category::Syntax).empty());

  const auto invalid = parse(R"(<X3D version='4.0'><Scene>)"
                             R"(<LayoutGroup><Layout align='"LEFT"'/></LayoutGroup>)"
                             R"(<Group><LayoutGroup/></Group></Scene></X3D>)");
  const auto values = only(invalid, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(bare(values[0].message) == "Layout.align requires CENTER when a single value is supplied");
  const auto syntax = only(invalid, Category::Syntax);
  REQUIRE(syntax.size() == 2);
  for (const auto &issue : syntax)
    CHECK(bare(issue.message) == "LayoutGroup must be a child of LayoutLayer or LayoutGroup");
}

TEST_CASE("validate checks Layout field limits and reference types across encodings") {
  for (const auto &doc : {
           parse(R"(<X3D version='4.0' profile='Full'><Scene><LayerSet><LayoutLayer>)"
                 R"(<LayoutGroup><Layout align='"TOP" "LEFT"' offset='' size='0 -2' sizeUnits='"PIXEL" "WORLD" "FRACTION"'/></LayoutGroup>)"
                 R"(<LayoutGroup><Group containerField='layout'/><Group containerField='viewport'/></LayoutGroup>)"
                 R"(<LayoutGroup><Layout scaleMode='"NONE UNKNOWN" "PIXEL"' offsetUnits='"UNKNOWN" "PIXEL"'/></LayoutGroup>)"
                 R"(</LayoutLayer></LayerSet></Scene></X3D>)"),
           sdk::parseDocument(
               "#X3D V4.0 utf8\nPROFILE Full\n"
               R"(LayerSet { layers [ LayoutLayer { children [
                 LayoutGroup { layout Layout { align ["TOP" "LEFT"] offset [] size [0 -2] sizeUnits ["PIXEL" "WORLD" "FRACTION"] } }
                 LayoutGroup { layout Group {} viewport Group {} }
                 LayoutGroup { layout Layout { scaleMode ["NONE UNKNOWN" "PIXEL"] offsetUnits ["UNKNOWN" "PIXEL"] } }
               ] } ] })", sdk::Encoding::ClassicVRML),
           sdk::parseDocument(
               R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[)"
               R"({"LayerSet":{"-layers":[{"LayoutLayer":{"-children":[)"
               R"({"LayoutGroup":{"-layout":{"Layout":{"@align":["TOP","LEFT"],"@offset":[],"@size":[0,-2],"@sizeUnits":["PIXEL","WORLD","FRACTION"]}}}},)"
               R"({"LayoutGroup":{"-layout":{"Group":{}},"-viewport":{"Group":{}}}},)"
               R"({"LayoutGroup":{"-layout":{"Layout":{"@scaleMode":["NONE UNKNOWN","PIXEL"],"@offsetUnits":["UNKNOWN","PIXEL"]}}}})"
               R"(]}}]}}]}}})", sdk::Encoding::JSON),
       }) {
    const auto value = only(doc, Category::Value);
    for (const char *field : {"Layout.align", "Layout.offset requires", "Layout.sizeUnits",
                             "Layout.scaleMode", "Layout.offsetUnits",
                             "LayoutGroup.layout", "LayoutGroup.viewport"}) {
      CAPTURE(field);
      CHECK(std::ranges::any_of(value, [&](const auto &issue) {
        return issue.message.starts_with(field);
      }));
    }
    for (std::string_view field : {"Layout.scaleMode=", "Layout.offsetUnits="}) {
      CAPTURE(field);
      CHECK(std::ranges::any_of(value, [&](const auto &issue) {
        return issue.message.starts_with(field) &&
               issue.message.find("UNKNOWN' is not one of ") != std::string::npos;
      }));
    }
    const auto range = only(doc, Category::Range);
    REQUIRE(range.size() == 1);
    CHECK(bare(range.front().message) == "Layout.size requires positive finite values");
  }

  const auto valid = parse(R"(<X3D version='4.0' profile='Full'><Scene><LayerSet><LayoutLayer>)"
                           R"(<LayoutGroup><Layout align='"LEFT" "BOTTOM"' offset='-2' size='0.5')"
                           R"( offsetUnits='"WORLD"' sizeUnits='"FRACTION"' scaleMode='"STRETCH" "PIXEL"'/></LayoutGroup>)"
                           R"(<LayoutGroup><Layout align='"CENTER"'/></LayoutGroup>)"
                           R"(</LayoutLayer></LayerSet></Scene></X3D>)");
  CHECK(only(valid, Category::Value).empty());
  CHECK(only(valid, Category::Range).empty());
}

TEST_CASE("validate reports authored Text and FontStyle ranges in every encoding") {
  for (const auto &doc : {
           parse(R"(<X3D version='4.0' profile='Full'><Scene>
             <Shape><Text length='2 -1' maxExtent='-1'><FontStyle size='0' spacing='-1'/></Text></Shape>
             <Shape><Text length='0' maxExtent='0'><FontStyle size='-1' spacing='0'/></Text></Shape>
             </Scene></X3D>)"),
           sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
             R"(Shape { geometry Text { length [2 -1] maxExtent -1 fontStyle FontStyle { size 0 spacing -1 } } }
                Shape { geometry Text { length [0] maxExtent 0 fontStyle FontStyle { size -1 spacing 0 } } })",
             sdk::Encoding::ClassicVRML),
           sdk::parseDocument(R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[
             {"Shape":{"-geometry":{"Text":{"@length":[2,-1],"@maxExtent":-1,"-fontStyle":{"FontStyle":{"@size":0,"@spacing":-1}}}}}},
             {"Shape":{"-geometry":{"Text":{"@length":[0],"@maxExtent":0,"-fontStyle":{"FontStyle":{"@size":-1,"@spacing":0}}}}}}
             ]}}})", sdk::Encoding::JSON),
       }) {
    const auto ranges = only(doc, Category::Range);
    REQUIRE(ranges.size() == 5);
    CHECK(std::ranges::count_if(ranges, [](const auto &issue) {
      return issue.message.starts_with("FontStyle.size");
    }) == 2);
    for (const std::string_view field : {"FontStyle.spacing", "Text.maxExtent", "Text.length"}) {
      CAPTURE(field);
      CHECK(std::ranges::any_of(ranges, [&](const auto &issue) {
        return issue.message.starts_with(field);
      }));
    }
  }
}

TEST_CASE("Text font style interfaces expose their fields and accept only font nodes") {
  namespace nodes = x3d::nodes;
  namespace core = x3d::core;
  const auto valid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text DEF='World'><FontStyle DEF='Font'><MetadataString DEF='Info'
      name='purpose'/></FontStyle></Text></Shape>
    <Shape><Text DEF='Screen'><ScreenFontStyle DEF='Face'/></Text></Shape>
    <Shape><Text DEF='Default'/></Shape>
    </Scene></X3D>)");
  const auto font = std::dynamic_pointer_cast<nodes::FontStyle>(valid.scene.resolve("Font"));
  REQUIRE(font);
  const nodes::X3DFontStyleNode &interface = *font;
  REQUIRE(interface.getMetadata());
  CHECK(interface.getMetadata() == valid.scene.resolve("Info"));
  CHECK(font->getFamily() == core::MFString{"SERIF"});
  CHECK(font->getHorizontal());
  CHECK(font->getJustify() == std::vector{core::JustifyChoices::BEGIN});
  CHECK(font->getLanguage().empty());
  CHECK(font->getLeftToRight());
  CHECK(font->getSize() == 1.0f);
  CHECK(font->getSpacing() == 1.0f);
  CHECK(font->getStyle() == core::FontStyleChoices::PLAIN);
  CHECK(font->getTopToBottom());
  for (const std::string_view name :
       {"metadata", "family", "horizontal", "justify", "language", "leftToRight",
        "size", "spacing", "style", "topToBottom"}) {
    CAPTURE(name);
    const auto field = std::ranges::find(font->fields(), name, &core::FieldInfo::x3dName);
    REQUIRE(field != font->fields().end());
    CHECK(field->access == core::AccessType::InputOutput);
  }
  CHECK(nodes::Text::acceptableFontStyleNodeTypes() == std::vector<std::string>{"X3DFontStyleNode"});
  const auto world = std::dynamic_pointer_cast<nodes::Text>(valid.scene.resolve("World"));
  const auto screen = std::dynamic_pointer_cast<nodes::Text>(valid.scene.resolve("Screen"));
  const auto implicit = std::dynamic_pointer_cast<nodes::Text>(valid.scene.resolve("Default"));
  REQUIRE(world);
  REQUIRE(screen);
  REQUIRE(implicit);
  CHECK(world->getFontStyle() == font);
  CHECK(std::dynamic_pointer_cast<nodes::ScreenFontStyle>(screen->getFontStyle()));
  CHECK_FALSE(implicit->getFontStyle());
  CHECK(only(valid, Category::Value).empty());

  const auto invalid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text><Group containerField='fontStyle'/></Text></Shape>
    </Scene></X3D>)");
  const auto value = only(invalid, Category::Value);
  REQUIRE(value.size() == 1);
  CHECK(bare(value.front().message) == "Text.fontStyle requires X3DFontStyleNode, got Group");
}

TEST_CASE("validate checks X3D 4.0 font language tag syntax") {
  const auto valid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text><FontStyle language='en-US'/></Text></Shape>
    <Shape><Text><FontStyle language=''/></Text></Shape>
    <Shape><Text><FontStyle language='x-private'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='zh-Hant'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='es-419'/></Text></Shape>
    </Scene></X3D>)");
  CHECK(only(valid, Category::Value).empty());
  const auto invalid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text><FontStyle language='en_US'/></Text></Shape>
    <Shape><Text><FontStyle language='419'/></Text></Shape>
    <Shape><Text><FontStyle language='a-123456789'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='en--GB'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='en-'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='é'/></Text></Shape>
    </Scene></X3D>)");
  const auto value = only(invalid, Category::Value);
  REQUIRE(value.size() == 6);
  CHECK(std::ranges::count_if(value, [](const auto &issue) {
    return bare(issue.message) == "FontStyle.language requires an RFC 3066 language tag";
  }) == 3);
  CHECK(std::ranges::count_if(value, [](const auto &issue) {
    return bare(issue.message) == "ScreenFontStyle.language requires an RFC 3066 language tag";
  }) == 3);
}

TEST_CASE("validate checks ScreenFontStyle point size, spacing and justification") {
  const auto doc = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text><ScreenFontStyle pointSize='0' spacing='-1'
      justify='"BEGIN" "FIRST" "END"'/></Text></Shape>
    <Shape><Text><ScreenFontStyle pointSize='12' spacing='0'
      justify='"" "END"'/></Text></Shape>
    </Scene></X3D>)");
  const auto range = only(doc, Category::Range);
  REQUIRE(range.size() == 2);
  CHECK(std::ranges::any_of(range, [](const auto &issue) {
    return issue.message.starts_with("ScreenFontStyle.pointSize");
  }));
  CHECK(std::ranges::any_of(range, [](const auto &issue) {
    return issue.message.starts_with("ScreenFontStyle.spacing");
  }));
  const auto value = only(doc, Category::Value);
  REQUIRE(value.size() == 1);
  CHECK(bare(value.front().message) == "ScreenFontStyle.justify accepts at most two values");
}

TEST_CASE("validate checks composed cube map pixel face dimensions") {
  const auto valid = parse(R"(<X3D version='4.0'><Scene><Shape><Appearance><ComposedCubeMapTexture>)"
                           R"(<PixelTexture containerField='frontTexture' image='2 2 1 0 1 2 3'/>)"
                           R"(<PixelTexture containerField='backTexture' image='2 2 1 0 0 0 0'/>)"
                           R"(<PixelTexture containerField='leftTexture'/>)"
                           R"(<ImageTexture containerField='rightTexture'/>)"
                           R"(</ComposedCubeMapTexture></Appearance></Shape></Scene></X3D>)");
  CHECK(only(valid, Category::Range).empty());

  const auto invalid = parse(R"(<X3D version='4.0'><Scene><Shape><Appearance><ComposedCubeMapTexture>)"
                             R"(<PixelTexture containerField='frontTexture' image='2 2 1 0 0 0 0'/>)"
                             R"(<PixelTexture containerField='backTexture' image='1 1 1 0'/>)"
                             R"(<PixelTexture containerField='leftTexture' image='1 2 1 0 0'/>)"
                             R"(<PixelTexture containerField='rightTexture' image='3 3 1 0 0 0 0 0 0 0 0 0'/>)"
                             R"(</ComposedCubeMapTexture></Appearance></Shape></Scene></X3D>)");
  const auto issues = only(invalid, Category::Range);
  REQUIRE(issues.size() == 3);
  CHECK(bare(issues[0].message).ends_with("must have identical dimensions"));
  CHECK(bare(issues[1].message).ends_with("must be square and power-of-two"));
  CHECK(bare(issues[2].message).ends_with("must be square and power-of-two"));
}

TEST_CASE("Appearance accepts its specified material classes and optional properties") {
  namespace nodes = x3d::nodes;
  using nodes::InterfaceId;
  CHECK(nodes::Appearance::acceptableBackMaterialNodeTypes() ==
        std::vector<std::string>{"X3DOneSidedMaterialNode"});
  CHECK(nodes::Appearance::acceptableMaterialNodeTypes() ==
        std::vector<std::string>{"X3DMaterialNode"});
  for (const std::string type : {"Material", "PhysicalMaterial", "UnlitMaterial"}) {
    CAPTURE(type);
    CHECK(nodes::X3DInterfaceRegistry::nodeImplements(type, InterfaceId::X3DOneSidedMaterialNode));
    CHECK(nodes::X3DInterfaceRegistry::nodeImplements(type, InterfaceId::X3DMaterialNode));
    const auto doc = parse(("<X3D profile='Full' version='4.0'><Scene><Shape>"
        "<Appearance DEF='A'><" + type + " DEF='Front'/><" + type +
        " DEF='Back' containerField='backMaterial'/></Appearance><Box/>"
        "</Shape></Scene></X3D>").c_str());
    const auto appearance = std::dynamic_pointer_cast<nodes::Appearance>(doc.scene.resolve("A"));
    REQUIRE(appearance);
    CHECK(appearance->getMaterial() == doc.scene.resolve("Front"));
    CHECK(appearance->getBackMaterial() == doc.scene.resolve("Back"));
    CHECK(sdk::validate(doc).valid());
  }
  CHECK(nodes::X3DInterfaceRegistry::nodeImplements("TwoSidedMaterial", InterfaceId::X3DMaterialNode));
  CHECK_FALSE(nodes::X3DInterfaceRegistry::nodeImplements(
      "TwoSidedMaterial", InterfaceId::X3DOneSidedMaterialNode));
  const auto otherFields = parse(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><TwoSidedMaterial/><AcousticProperties/><FillProperties/>
      <LineProperties/><PointProperties/><PixelTexture/><TextureTransform/>
    </Appearance><Box/></Shape>
    <Shape><Appearance><TextureTransform3D/></Appearance><Box/></Shape>
    <Shape><Appearance><TextureTransformMatrix3D/></Appearance><Box/></Shape>
    <Shape><Appearance><MultiTextureTransform><TextureTransform/>
      <TextureTransform3D/></MultiTextureTransform></Appearance><Box/></Shape>
    <Shape><Appearance/></Shape>
  </Scene></X3D>)");
  CHECK(only(otherFields, Category::Value).empty());
}

TEST_CASE("validate diagnoses invalid Appearance child types across encodings") {
  for (const auto &doc : {
      parse(R"(<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>
        <Group containerField='shaders'/><PixelTexture containerField='fillProperties'/>
        <Box containerField='texture'/><Material/>
        <TwoSidedMaterial containerField='backMaterial'/>
      </Appearance><Box/></Shape></Scene></X3D>)"),
      sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
        "Shape { appearance Appearance { shaders [ Group {} ] fillProperties PixelTexture {} "
        "texture Box {} material Material {} backMaterial TwoSidedMaterial {} } geometry Box {} }",
        sdk::Encoding::ClassicVRML),
      sdk::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"Shape":{"-appearance":{"Appearance":{"-shaders":[{"Group":{}}],
          "-fillProperties":{"PixelTexture":{}},"-texture":{"Box":{}},
          "-material":{"Material":{}},"-backMaterial":{"TwoSidedMaterial":{}}}},
          "-geometry":{"Box":{}}}}
      ]}}})", sdk::Encoding::JSON),
  }) {
    const auto issues = only(doc, Category::Value);
    REQUIRE(issues.size() == 4);
    for (const std::string_view message : {
        "Appearance.shaders requires X3DShaderNode, got Group",
        "Appearance.fillProperties requires FillProperties, got PixelTexture",
        "Appearance.texture requires X3DTextureNode, got Box",
        "Appearance.backMaterial requires X3DOneSidedMaterialNode, got TwoSidedMaterial"}) {
      CAPTURE(message);
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.severity == Severity::Error && bare(issue.message) == message;
      }));
    }
  }
}

TEST_CASE("validate checks projector textures against X3DTexture2DNode across encodings") {
  for (const auto &doc : {
      parse(R"(<X3D profile='Full' version='4.0'><Scene>
        <TextureProjector><MultiTexture containerField='texture'/></TextureProjector>
        <TextureProjectorParallel><ImageTexture3D containerField='texture'/></TextureProjectorParallel>
        <TextureProjector><MovieTexture containerField='texture'/></TextureProjector>
      </Scene></X3D>)"),
      sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
        "TextureProjector { texture MultiTexture {} } "
        "TextureProjectorParallel { texture ImageTexture3D {} } "
        "TextureProjector { texture MovieTexture {} }", sdk::Encoding::ClassicVRML),
      sdk::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"TextureProjector":{"-texture":{"MultiTexture":{}}}},
        {"TextureProjectorParallel":{"-texture":{"ImageTexture3D":{}}}},
        {"TextureProjector":{"-texture":{"MovieTexture":{}}}}
      ]}}})", sdk::Encoding::JSON),
  }) {
    const auto issues = only(doc, Category::Value);
    REQUIRE(issues.size() == 2);
    for (const std::string_view message : {
        "TextureProjector.texture requires X3DTexture2DNode, got MultiTexture",
        "TextureProjectorParallel.texture requires X3DTexture2DNode, got ImageTexture3D"}) {
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.severity == Severity::Error && bare(issue.message) == message;
      }));
    }
  }
}

TEST_CASE("validate checks front and back material class, textures and mappings") {
  const auto check = [](const std::string &materials, const std::string &issue) {
    const auto text = "<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>" +
                      materials + "</Appearance><Box solid='false'/></Shape></Scene></X3D>";
    const auto values = only(parse(text.c_str()), Category::Value);
    if (issue.empty()) {
      CHECK(values.empty());
    } else {
      REQUIRE(values.size() == 1);
      CHECK(values.front().severity == Severity::Error);
      CHECK(bare(values.front().message) == "Appearance.backMaterial " + issue);
    }
  };
  check("<Material containerField='backMaterial'/>", "requires a front material");
  check("<Material/><PhysicalMaterial containerField='backMaterial'/>",
        "requires the same one-sided material class as the front");
  check("<TwoSidedMaterial/><Material containerField='backMaterial'/>",
        "cannot be used with TwoSidedMaterial");

  const std::string front =
      "<UnlitMaterial emissiveTextureMapping='ink'>"
      "<PixelTexture DEF='Ink' containerField='emissiveTexture' image='1 1 3 0xffffff'/>"
      "</UnlitMaterial>";
  check(front + "<UnlitMaterial containerField='backMaterial' emissiveTextureMapping='ink'>"
        "<PixelTexture containerField='emissiveTexture' image='1 1 3 0xffffff'/>"
        "</UnlitMaterial>", "must share the front material's emissiveTexture");
  check(front + "<UnlitMaterial containerField='backMaterial' emissiveTextureMapping='paper'>"
        "<PixelTexture USE='Ink' containerField='emissiveTexture'/>"
        "</UnlitMaterial>", "must share the front material's emissiveTextureMapping");
  check(front + "<UnlitMaterial containerField='backMaterial' emissiveTextureMapping='ink'"
        " emissiveColor='0 1 0'><PixelTexture USE='Ink' containerField='emissiveTexture'/>"
        "</UnlitMaterial>", "");
}

TEST_CASE("validate checks mapping names within each MultiTextureCoordinate") {
  const auto doc = parse(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0 1 0 0 0 1 0'/>
      <MultiTextureCoordinate>
        <TextureCoordinate mapping='detail' point='0 0 1 0 0 1'/>
        <TextureCoordinate3D mapping='detail' point='0 0 0 1 0 0 0 1 0'/>
        <TextureCoordinate point='0 0 1 0 0 1'/>
        <TextureCoordinateGenerator/>
      </MultiTextureCoordinate>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0 1 0 0 0 1 0'/>
      <MultiTextureCoordinate>
        <TextureCoordinate mapping='detail' point='0 0 1 0 0 1'/>
        <TextureCoordinateGenerator/>
      </MultiTextureCoordinate>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  const auto values = only(doc, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(values.front().severity == Severity::Error);
  CHECK(bare(values.front().message) == "MultiTextureCoordinate.texCoord repeats mapping 'detail'");
}

TEST_CASE("validate checks authored 3D texture volumes") {
  const auto valid = parse(
      R"(<X3D version='4.0'><Scene><Shape><Appearance><PixelTexture3D/></Appearance></Shape>)"
      R"(<Shape><Appearance><PixelTexture3D image='1 1 1 1 0 1'/></Appearance></Shape>)"
      R"(<Shape><Appearance><ComposedTexture3D><PixelTexture/><PixelTexture/>)"
      R"(</ComposedTexture3D></Appearance></Shape></Scene></X3D>)");
  CHECK(only(valid, Category::Value).empty());
  CHECK(only(valid, Category::Range).empty());

  const auto invalid = parse(
      R"(<X3D version='4.0'><Scene><Shape><Appearance><PixelTexture3D image='0 0 0'/></Appearance></Shape>)"
      R"(<Shape><Appearance><PixelTexture3D image='5 1 1 1 0'/></Appearance></Shape>)"
      R"(<Shape><Appearance><PixelTexture3D image='1 3 1 1 0 0 0'/></Appearance></Shape>)"
      R"(<Shape><Appearance><PixelTexture3D image='1 1073741824 1073741824 1073741824 0'/></Appearance></Shape>)"
      R"(<Shape><Appearance><ComposedTexture3D><PixelTexture/><PixelTexture/><PixelTexture/>)"
      R"(</ComposedTexture3D></Appearance></Shape></Scene></X3D>)");
  const auto values = only(invalid, Category::Value);
  REQUIRE(values.size() == 3);
  CHECK(bare(values[0].message).ends_with("a power-of-two number of slices, got 3"));
  CHECK(bare(values[1].message).ends_with("fewer pixels than its dimensions require"));
  CHECK(bare(values[2].message).ends_with("a component count and three dimensions"));
  const auto ranges = only(invalid, Category::Range);
  REQUIRE(ranges.size() == 2);
  CHECK(bare(ranges[0].message).ends_with("requires positive power-of-two dimensions"));
  CHECK(bare(ranges[1].message).ends_with("component count must be between 0 and 4"));
}

TEST_CASE("PixelTexture3D packed RGBA words survive X3D readers and writers") {
  const sdk::X3DDocument inputs[] = {
      parse(R"(<X3D version='4.0' profile='Full'><Scene><Shape><Appearance>
        <PixelTexture3D DEF='Voxels' image='4 1 1 4 0x80000000 0xff102080 0xFFFFFFFF -1'/>
      </Appearance></Shape></Scene></X3D>)"),
      sdk::parseDocument(R"(#X3D V4.0 utf8
PROFILE Full
Shape { appearance Appearance { texture DEF Voxels PixelTexture3D {
  image [4 1 1 4 0x80000000 0xff102080 0xFFFFFFFF -1]
} } }
)", sdk::Encoding::ClassicVRML),
      sdk::parseDocument(R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[
        {"Shape":{"-appearance":{"Appearance":{"-texture":{"PixelTexture3D":{
          "@DEF":"Voxels","@image":[4,1,1,4,2147483648,4279246976,4294967295,-1]}}}}}}
      ]}}})", sdk::Encoding::JSON),
  };

  const x3d::core::MFInt32 expected{4, 1, 1, 4, -2147483647 - 1, -15720320, -1, -1};
  const auto checkImage = [&](const sdk::X3DDocument &doc) {
    const auto texture = std::dynamic_pointer_cast<x3d::nodes::PixelTexture3D>(doc.scene.resolve("Voxels"));
    REQUIRE(texture);
    CHECK(texture->getImage() == expected);
    CHECK(only(doc, Category::Value).empty());
    CHECK(only(doc, Category::Range).empty());
  };

  for (const auto &doc : inputs) {
    checkImage(doc);
    for (const auto &encoded : {sdk::XmlWriter().writeDocument(doc),
                                sdk::VrmlWriter().writeDocument(doc),
                                sdk::JsonWriter().writeDocument(doc)})
      checkImage(sdk::parseDocument(encoded));
  }
}

TEST_CASE("validate diagnoses malformed or overflowing PixelTexture3D words") {
  for (const std::string image : {"4 0x80000000 1 1 0", "4 1 1 1 0x100000000",
                                  "4 1 1 1 4294967296", "4 1 1 1 -2147483649",
                                  "4 1 1 1 0xffZ"}) {
    CAPTURE(image);
    const std::string xml = "<X3D version='4.0' profile='Full'><Scene><Shape><Appearance>"
        "<PixelTexture3D image='" + image + "'/></Appearance></Shape></Scene></X3D>";
    const auto diagnostics = only(parse(xml.c_str()), Category::Value);
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().message.starts_with("PixelTexture3D.image="));
  }
}

TEST_CASE("validate allows at most two FontStyle justification axes") {
  const auto doc = parse(
      R"(<X3D version='4.0'><Scene><Shape><Text><FontStyle justify='"BEGIN" "FIRST"'/></Text></Shape>)"
      R"(<Shape><Text><FontStyle justify='"BEGIN" "FIRST" "END"'/></Text></Shape></Scene></X3D>)");
  const auto values = only(doc, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(bare(values.front().message) == "FontStyle.justify accepts at most two values");
}

TEST_CASE("PointProperties validates nonnegative attenuation and size fields") {
  const auto document = [](const std::string &fields) {
    return sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>"
        "<PointProperties " + fields + "/></Appearance><PointSet/></Shape></Scene></X3D>");
  };
  CHECK(only(document("attenuation='0 0 0' pointSizeMinValue='0' pointSizeMaxValue='0'"),
             Category::Range).empty());
  const auto issues = only(document("attenuation='1 -1 0' pointSizeScaleFactor='0.5' "
                                    "pointSizeMinValue='-2' pointSizeMaxValue='-1'"), Category::Range);
  REQUIRE(issues.size() == 4);
  for (const std::string_view field : {"attenuation", "pointSizeScaleFactor",
                                      "pointSizeMinValue", "pointSizeMaxValue"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
      return issue.message.find(field) != std::string::npos;
    }));
}

TEST_CASE("X3D 4.0 material and appearance values enforce their authored ranges") {
  const auto invalid = [](const std::string &material, const std::string &fields,
                          const std::string &appearance = "") {
    return only(sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene><Shape>"
        "<Appearance " + appearance + "><" + material + " " + fields + "/>"
        "</Appearance><Box/></Shape></Scene></X3D>"), Category::Range);
  };
  CHECK(invalid("Material", "ambientIntensity='1.5' shininess='-1' transparency='1.5' "
                            "diffuseColor='1.5 0 0' specularColor='0 1.5 0' emissiveColor='0 0 1.5'",
                "alphaCutoff='1.5'").size() == 7);
  CHECK(invalid("PhysicalMaterial", "metallic='1.5' roughness='-1' baseColor='1.5 0 0' "
                                    "occlusionStrength='1.5' transparency='-1'").size() == 5);
  CHECK(invalid("UnlitMaterial", "transparency='-1' emissiveColor='0 1.5 0'").size() == 2);
  CHECK(invalid("Material", "ambientIntensity='1' shininess='0' transparency='1'",
                "alphaCutoff='1'").empty());
}

TEST_CASE("validate rejects reversed PointProperties size limits") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene>)"
      R"(<Shape><Appearance><PointProperties pointSizeMinValue='2' pointSizeMaxValue='2'/>)"
      R"(</Appearance><PointSet/></Shape>)"
      R"(<Shape><Appearance><PointProperties pointSizeMinValue='2' pointSizeMaxValue='1'/>)"
      R"(</Appearance><PointSet/></Shape></Scene></X3D>)");
  const auto issues = only(doc, Category::Range);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().severity == Severity::Error);
  CHECK(bare(issues.front().message) == "PointProperties.pointSizeMinValue must not exceed pointSizeMaxValue");
}

TEST_CASE("validate distinguishes X3D 4.0 SFImage and PixelTexture profile dimensions") {
  const auto image = [](int width, int height) {
    std::string result = std::to_string(width) + " " + std::to_string(height) + " 1";
    for (int i = 0; i < width * height; ++i) result += " 0";
    return result;
  };
  const auto document = [](const std::string &profile, const std::string &body) {
    return sdk::parseDocument("<X3D version='4.0' profile='" + profile +
        "'><head><component name='Core' level='2'/><component name='Scripting' level='1'/>"
        "</head><Scene>" + body + "</Scene></X3D>", sdk::Encoding::XML);
  };
  const auto authored = [](const std::string &value) {
    return "<Script><field name='scriptImage' type='SFImage' accessType='initializeOnly' value='" +
        value + "'/></Script>"
        "<ProtoDeclare name='Picture'><ProtoInterface><field name='defaultImage' type='SFImage'"
        " accessType='initializeOnly' value='" + value +
        "'/><field name='overrideImage' type='SFImage' accessType='initializeOnly'/>"
        "</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
        "<ProtoInstance name='Picture'><fieldValue name='overrideImage' value='" + value +
        "'/></ProtoInstance>";
  };
  const auto pixelTexture = [](const std::string &value) {
    return "<Shape><Appearance><PixelTexture image='" + value + "'/></Appearance></Shape>";
  };
  for (const std::string profile : {"Core", "Interchange", "Interactive", "MPEG4Interactive",
                                    "Immersive", "CADInterchange", "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    const int generalLimit = profile == "MPEG4Interactive" || profile == "Core" ? 256 : 512;
    const int pixelLimit = profile == "Core" ? generalLimit : 512;
    CHECK(only(document(profile, authored(image(generalLimit, 1))), Category::ProfileLimit).empty());
    CHECK(only(document(profile, authored(image(1, generalLimit))), Category::ProfileLimit).empty());
    for (const auto &value : {image(generalLimit + 1, 1), image(1, generalLimit + 1)}) {
      const auto diagnostics = only(document(profile, authored(value)), Category::ProfileLimit);
      REQUIRE(diagnostics.size() == 3);
      for (const auto *field : {"scriptImage", "defaultImage", "overrideImage"})
        CHECK(std::ranges::any_of(diagnostics, [&](const auto &issue) {
          return bare(issue.message) == profile + " " + field +
              " requires SFImage dimensions no greater than " + std::to_string(generalLimit) + " per axis";
        }));
    }
    CHECK(only(document(profile, pixelTexture(image(pixelLimit, 1))), Category::ProfileLimit).empty());
    CHECK(only(document(profile, pixelTexture(image(1, pixelLimit))), Category::ProfileLimit).empty());
    CHECK(only(document(profile, pixelTexture(image(pixelLimit + 1, 1))), Category::ProfileLimit).size() == 1);
    CHECK(only(document(profile, pixelTexture(image(1, pixelLimit + 1))), Category::ProfileLimit).size() == 1);
  }

  const auto proto = "<ProtoDeclare name='Tex'><ProtoBody>" + pixelTexture(image(513, 1)) +
      "</ProtoBody></ProtoDeclare>";
  CHECK(only(document("MPEG4Interactive", proto), Category::ProfileLimit).size() == 1);
  const auto root = sdk::parseDocument(
      R"(<X3D version='4.0' profile='Full'><Scene><Inline url='&quot;tex.x3d&quot;'/></Scene></X3D>)",
      sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
        auto child = document("MPEG4Interactive", authored(image(257, 1)));
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  const auto issues = only(root, Category::ProfileLimit);
  REQUIRE(issues.size() == 3);
  CHECK(std::ranges::all_of(issues, [](const auto &issue) {
    return issue.message.starts_with("MPEG4Interactive ");
  }));
}

TEST_CASE("validate applies MedicalInterchange PixelTexture3D capacity on each axis") {
  const auto image = [](int width, int height, int depth) {
    std::string result = "1 " + std::to_string(width) + " " + std::to_string(height) +
        " " + std::to_string(depth);
    for (int i = 0; i < width * height * depth; ++i) result += " 0";
    return result;
  };
  const auto document = [](const std::string &profile, const std::string &value) {
    return sdk::parseDocument("<X3D version='4.0' profile='" + profile +
        "'><Scene><VolumeData><PixelTexture3D containerField='voxels' image='" + value +
        "'/></VolumeData></Scene></X3D>", sdk::Encoding::XML);
  };
  for (const auto &value : {image(256, 1, 1), image(1, 256, 1), image(1, 1, 256)})
    CHECK(only(document("MedicalInterchange", value), Category::ProfileLimit).empty());
  // Clause 33 also requires powers of two. Use the next power so this
  // exercises only the profile maximum.
  for (const auto &value : {image(512, 1, 1), image(1, 512, 1), image(1, 1, 512)}) {
    const auto issues = only(document("MedicalInterchange", value), Category::ProfileLimit);
    REQUIRE(issues.size() == 1);
    CHECK(bare(issues.front().message) ==
        "MedicalInterchange PixelTexture3D.image requires dimensions no greater than 256 per axis");
    CHECK(only(document("Full", value), Category::ProfileLimit).empty());
  }
}

TEST_CASE("validate uses the texture source profile for images initialized through IS") {
  const auto image = [](int width) {
    std::string text = "1 " + std::to_string(width) + " 1 1";
    for (int i = 0; i < width; ++i) text += " 0";
    return text;
  };
  const auto library = [](const std::string &defaultImage) {
    return "<ProtoDeclare name='Texture'><ProtoInterface><field name='voxels'"
        " accessType='initializeOnly' type='MFInt32' value='" + defaultImage +
        "'/></ProtoInterface><ProtoBody><PixelTexture3D>"
        "<IS><connect nodeField='image' protoField='voxels'/></IS>"
        "</PixelTexture3D></ProtoBody></ProtoDeclare>";
  };
  const auto instance = [](const std::string &name, const std::string &value) {
    return "<VolumeData><ProtoInstance name='" + name + "' containerField='voxels'>" +
        (value.empty() ? "" : "<fieldValue name='voxels' value='" + value + "'/>") +
        "</ProtoInstance></VolumeData>";
  };
  const auto xml = [](std::string_view version, std::string_view profile, const std::string &body) {
    return "<X3D version='" + std::string(version) + "' profile='" + std::string(profile) +
        "'><head><component name='Core' level='2'/></head><Scene>" + body + "</Scene></X3D>";
  };
  const auto diagnose = [](const auto &doc) {
    const auto issues = only(doc, Category::ProfileLimit);
    REQUIRE(issues.size() == 1);
    CHECK(bare(issues.front().message) ==
        "MedicalInterchange PixelTexture3D.image requires dimensions no greater than 256 per axis");
  };

  const auto local = [&](const std::string &def, const std::string &body) {
    return sdk::parseDocument(xml("4.0", "MedicalInterchange", library(def) + body));
  };
  diagnose(local(image(512), ""));
  diagnose(local(image(512), instance("Texture", "")));
  const auto safeDefault = image(256);
  const auto largeOverride = image(512);
  diagnose(local(safeDefault, instance("Texture", largeOverride)));
  CHECK(only(local(safeDefault, instance("Texture", safeDefault)), Category::ProfileLimit).empty());
  sdk::ValidateOptions withoutProfile;
  withoutProfile.profile = false;
  CHECK(std::ranges::none_of(
      sdk::validate(local(safeDefault, instance("Texture", largeOverride)), withoutProfile).diagnostics,
      [](const auto &issue) { return issue.category == Category::ProfileLimit; }));

  const auto nested = local(safeDefault,
      "<ProtoDeclare name='Wrapper'><ProtoInterface><field name='volumeImage' type='MFInt32'"
      " accessType='initializeOnly' value='" + largeOverride +
      "'/></ProtoInterface><ProtoBody><ProtoInstance name='Texture'>"
      "<IS><connect nodeField='voxels' protoField='volumeImage'/></IS>"
      "</ProtoInstance></ProtoBody></ProtoDeclare>" + instance("Wrapper", ""));
  diagnose(nested);

  const auto external = [&](std::string_view destVersion, std::string_view destProfile,
                            std::string_view sourceVersion, std::string_view sourceProfile) {
    return sdk::parseDocument(xml(destVersion, destProfile,
        "<ExternProtoDeclare name='Remote' url='&quot;texture.x3d#Texture&quot;'>"
        "<field name='voxels' accessType='initializeOnly' type='MFInt32'/>"
        "</ExternProtoDeclare>" + instance("Remote", largeOverride)),
        sdk::Encoding::XML, "", [&](const auto &, const auto &) {
          return sdk::parseDocument(xml(sourceVersion, sourceProfile, library(safeDefault)))
              .scene.findProto("Texture");
        });
  };
  diagnose(external("4.1", "Full", "4.0", "MedicalInterchange"));
  CHECK(only(external("4.0", "MedicalInterchange", "4.0", "Full"), Category::ProfileLimit).empty());
  CHECK(only(external("4.0", "MedicalInterchange", "4.1", "MedicalInterchange"), Category::ProfileLimit).empty());

  const auto loaded = sdk::parseDocument(
      xml("4.1", "Full", "<Inline url='&quot;texture.x3d&quot;'/>"),
      sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
        auto child = local(safeDefault, instance("Texture", largeOverride));
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(loaded.scene.expandedInlineScenes.size() == 1);
  diagnose(loaded);
}

TEST_CASE("validate diagnoses invalid property and transform Appearance child types across encodings") {
  for (const auto &doc : {
      parse(R"(<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>
        <Box containerField='acousticProperties'/>
        <Box containerField='lineProperties'/>
        <Box containerField='pointProperties'/>
        <Box containerField='material'/>
        <Box containerField='textureTransform'/>
      </Appearance><Box/></Shape></Scene></X3D>)"),
      sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
        "Shape { appearance Appearance { acousticProperties Box {} lineProperties Box {} "
        "pointProperties Box {} material Box {} textureTransform Box {} } geometry Box {} }",
        sdk::Encoding::ClassicVRML),
      sdk::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"Shape":{"-appearance":{"Appearance":{
          "-acousticProperties":{"Box":{}},"-lineProperties":{"Box":{}},
          "-pointProperties":{"Box":{}},"-material":{"Box":{}},
          "-textureTransform":{"Box":{}}}},
          "-geometry":{"Box":{}}}}
      ]}}})", sdk::Encoding::JSON),
  }) {
    const auto issues = only(doc, Category::Value);
    REQUIRE(issues.size() == 5);
    for (const std::string_view message : {
        "Appearance.acousticProperties requires AcousticProperties, got Box",
        "Appearance.lineProperties requires LineProperties, got Box",
        "Appearance.pointProperties requires PointProperties, got Box",
        "Appearance.material requires X3DMaterialNode, got Box",
        "Appearance.textureTransform requires X3DTextureTransformNode, got Box"}) {
      CAPTURE(message);
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.severity == Severity::Error && bare(issue.message) == message;
      }));
    }
  }
}

TEST_SUITE_END();
