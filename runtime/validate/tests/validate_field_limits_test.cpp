#include "validate_test_detail.hpp"
#include "doctest/doctest.h"
#include "FieldRead.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/nodes/WorldInfo.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_field_limits");

TEST_CASE("Core profile retains metadata and names at the Annex A limits") {
  std::string longestName;
  for (int i = 0; i < 25; ++i) longestName += "\xC3\xA9";
  std::string longestText;
  for (int i = 0; i < 7500; ++i) longestText += "\xF0\x9F\x8C\x90";
  REQUIRE(longestName.size() == 50);
  REQUIRE(longestText.size() == 30000);

  std::string xml = R"(<X3D version="4.0" profile="Core"><Scene>)";
  xml += R"(<MetadataSet DEF=")" + longestName + R"(" name="set">)";
  xml += R"(<MetadataDouble DEF="D" name="d" value=")";
  for (int i = 0; i < 1000; ++i) xml += "1.0000000000001 ";
  xml += R"("/><MetadataFloat DEF="F" name="f" value=")";
  for (int i = 0; i < 1000; ++i) xml += "0.25 ";
  xml += R"("/><MetadataInteger DEF="I" name="i" value=")";
  for (int i = 0; i < 20000; ++i) xml += "-7 ";
  xml += R"("/><MetadataString DEF="S" name="s" reference=")" + longestText + R"(" value=')";
  for (int i = 0; i < 10; ++i) xml += "\"" + longestText + "\" ";
  xml += R"('/>)";
  for (int i = 4; i < 500; ++i) xml += R"(<MetadataBoolean name="flag" value="true"/>)";
  xml += R"(</MetadataSet><MetadataString DEF="Copy" name="copy"/>)"
         R"(<MetadataDouble DEF="CopyD" name="copy"/><MetadataFloat DEF="CopyF" name="copy"/>)"
         R"(<MetadataInteger DEF="CopyI" name="copy"/><MetadataSet DEF="CopySet" name="copy"/>)"
         R"(<ROUTE fromNode="S" fromField="value_changed" toNode="Copy" toField="set_value"/>)"
         R"(<ROUTE fromNode="D" fromField="value_changed" toNode="CopyD" toField="set_value"/>)"
         R"(<ROUTE fromNode="F" fromField="value_changed" toNode="CopyF" toField="set_value"/>)"
         R"(<ROUTE fromNode="I" fromField="value_changed" toNode="CopyI" toField="set_value"/>)"
         R"(<ROUTE fromNode=")" + longestName +
         R"(" fromField="value_changed" toNode="CopySet" toField="set_value"/>)"
         R"(</Scene></X3D>)";

  auto doc = parse(xml.c_str());
  CHECK(sdk::validate(doc).valid());
  auto session = sdk::RuntimeSession::create(std::move(doc));
  const auto valueOf = [&](const std::string &def, const std::string &name = "value") {
    const auto node = session->scene().resolve(def);
    REQUIRE(node);
    const auto *field = sdk::findField(*node, name);
    REQUIRE(field);
    const auto value = sdk::readFieldValue(*node, *field);
    REQUIRE(value);
    return *value;
  };
  using namespace x3d::core;
  CHECK(*valueOf("D").get<MFDouble>() == MFDouble(1000, 1.0000000000001));
  CHECK(*valueOf("F").get<MFFloat>() == MFFloat(1000, 0.25f));
  CHECK(*valueOf("I").get<MFInt32>() == MFInt32(20000, -7));
  CHECK(*valueOf("S").get<MFString>() == MFString(10, longestText));
  CHECK(*valueOf("S", "reference").get<SFString>() == longestText);
  CHECK(valueOf(longestName).get<MFNode>()->size() == 500);

  double time = 0;
  const auto checkDelivery = [&](const std::string &def, const std::string &copy,
                                 X3DFieldType type, auto edited) {
    const auto source = session->scene().resolve(def);
    REQUIRE(source);
    CHECK(session->context().postEvent(source.get(), "set_value",
              sdk::FieldValue::of(type, edited)) == sdk::FieldWriteResult::Ok);
    session->tick(++time);
    CHECK(*valueOf(copy).get<decltype(edited)>() == edited);
  };
  auto strings = MFString(10, longestText);
  strings.back().replace(0, 4, "\xF0\x9F\x98\x80");
  checkDelivery("S", "Copy", X3DFieldType::MFString, strings);
  auto doubles = MFDouble(1000, 1.0000000000001);
  doubles.back() = -1.0000000000002;
  checkDelivery("D", "CopyD", X3DFieldType::MFDouble, doubles);
  auto floats = MFFloat(1000, 0.25f);
  floats.back() = -0.125f;
  checkDelivery("F", "CopyF", X3DFieldType::MFFloat, floats);
  auto integers = MFInt32(20000, -7);
  integers.back() = 123456;
  checkDelivery("I", "CopyI", X3DFieldType::MFInt32, integers);
  auto nodes = *valueOf(longestName).get<MFNode>();
  std::swap(nodes.front(), nodes.back());
  checkDelivery(longestName, "CopySet", X3DFieldType::MFNode, nodes);
}

TEST_CASE("X3D 4.0 metadata file limits check counts and UTF-8 octets") {
  const auto repeat = [](std::string_view token, int count) {
    std::string result;
    for (int i = 0; i < count; ++i) result += token;
    return result;
  };
  const std::string maxText = repeat("\xC3\xA9", 15000);
  const struct {
    std::string node;
    std::string diagnostic;
  } cases[] = {
      {"<MetadataDouble name='number' value='" + repeat("0 ", 1001) + "'/>",
       "MetadataDouble.value allows at most 1,000 values"},
      {"<MetadataFloat name='number' value='" + repeat("0 ", 1001) + "'/>",
       "MetadataFloat.value allows at most 1,000 values"},
      {"<MetadataInteger name='number' value='" + repeat("0 ", 20001) + "'/>",
       "MetadataInteger.value allows at most 20,000 values"},
      {"<MetadataSet name='items'>" + repeat("<MetadataString name='item'/>", 501) + "</MetadataSet>",
       "MetadataSet.value allows at most 500 values"},
      {"<MetadataBoolean name='" + maxText + "a'/>",
       "MetadataBoolean.name allows at most 30,000 UTF-8 octets"},
      {"<MetadataDouble name='number' reference='" + maxText + "a'/>",
       "MetadataDouble.reference allows at most 30,000 UTF-8 octets"},
      {"<MetadataString name='text' value='" + repeat("\"s\" ", 11) + "'/>",
       "MetadataString.value allows at most 10 strings"},
      {"<MetadataString name='text' value='\"" + maxText + "a\"'/>",
       "MetadataString.value allows at most 30,000 UTF-8 octets per string"},
  };
  for (const std::string profile : {"Core", "Interchange", "Interactive", "MPEG4Interactive",
                                   "Immersive", "Full", "CADInterchange", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const auto &test : cases) {
      const auto doc = parse(("<X3D version='4.0' profile='" + profile +
          "'><Scene>" + test.node + "</Scene></X3D>").c_str());
      const auto check = [&](const auto &scene) {
        const auto issues = only(scene, Category::ProfileLimit);
        REQUIRE(issues.size() == 1);
        CHECK(issues.front().severity == Severity::Warning);
        CHECK(bare(issues.front().message) == test.diagnostic + " in " + profile);
        sdk::ValidateOptions options;
        options.profile = false;
        CHECK(sdk::validate(scene, options).diagnostics.empty());
      };
      check(doc);
      if (profile == "Core") {
        check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(doc), sdk::Encoding::ClassicVRML));
        check(sdk::parseDocument(sdk::JsonWriter().writeDocument(doc), sdk::Encoding::JSON));
      }
    }
  }
}

TEST_CASE("Full profile validates matrix and time array limits at authored fields") {
  const struct {
    const char *type;
    const char *value;
    int limit;
  } cases[] = {
      {"MFMatrix3d", "1 2 3 4 5 6 7 8 9 ", 256},
      {"MFMatrix3f", "1 2 3 4 5 6 7 8 9 ", 256},
      {"MFMatrix4d", "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 ", 256},
      {"MFMatrix4f", "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 ", 256},
      {"MFTime", "123.125 ", 1000},
  };
  for (const auto &example : cases) {
    CAPTURE(std::string_view(example.type));
    std::string values;
    for (int i = 0; i < example.limit; ++i) values += example.value;
    for (bool exceeding : {false, true}) {
      CAPTURE(exceeding);
      if (exceeding) values += example.value;
      const auto xml = std::string("<X3D version='4.0' profile='Full'><Scene><Script>") +
          "<field name='sample' accessType='initializeOnly' type='" + example.type +
          "' value='" + values + "'/></Script></Scene></X3D>";
      const auto doc = parse(xml.c_str());
      const auto check = [&](const auto &encoded) {
        const auto issues = only(encoded, Category::ProfileLimit);
        REQUIRE(issues.size() == (exceeding ? 1u : 0u));
        if (exceeding) {
          CHECK(issues.front().severity == Severity::Warning);
          CHECK(bare(issues.front().message) == std::string("Script.sample allows at most ") +
                (example.limit == 256 ? "256" : "1,000") + " values in Full");
        }
        sdk::ValidateOptions options;
        options.profile = false;
        CHECK(sdk::validate(encoded, options).diagnostics.empty());
      };
      check(doc);
      check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(doc), sdk::Encoding::ClassicVRML));
      check(sdk::parseDocument(sdk::JsonWriter().writeDocument(doc), sdk::Encoding::JSON));
    }
  }
}

TEST_CASE("Full profile validates color, vector and rotation array file limits") {
  const struct {
    const char *type;
    const char *tuple;
    int limit;
  } cases[] = {
      {"MFColor", "0.25 0.5 1 ", 15000},
      {"MFColorRGBA", "0.25 0.5 1 0.75 ", 15000},
      {"MFVec2d", "1 2 ", 15000},
      {"MFVec2f", "1 2 ", 15000},
      {"MFVec3d", "1 2 3 ", 15000},
      {"MFVec3f", "1 2 3 ", 15000},
      {"MFVec4d", "1 2 3 4 ", 15000},
      {"MFVec4f", "1 2 3 4 ", 15000},
      {"MFRotation", "0 1 0 1 ", 1000},
  };
  for (const auto &example : cases) {
    CAPTURE(std::string_view(example.type));
    std::string values;
    for (int i = 0; i < example.limit; ++i) values += example.tuple;
    const auto document = [&](const std::string &payload) {
      const auto xml = std::string("<X3D version='4.0' profile='Full'><Scene><Script>") +
          "<field name='sample' accessType='inputOutput' type='" + example.type +
          "' value='" + payload + "'/></Script></Scene></X3D>";
      return parse(xml.c_str());
    };
    CHECK(only(document(values), Category::ProfileLimit).empty());
    const auto overflow = document(values + example.tuple);
    const auto check = [&](const auto &encoded) {
      const auto issues = only(encoded, Category::ProfileLimit);
      REQUIRE(issues.size() == 1);
      CHECK(bare(issues.front().message) == std::string("Script.sample allows at most ") +
            (example.limit == 1000 ? "1,000" : "15,000") + " values in Full");
      sdk::ValidateOptions options;
      options.profile = false;
      CHECK(sdk::validate(encoded, options).diagnostics.empty());
    };
    check(overflow);
    check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(overflow), sdk::Encoding::ClassicVRML));
    check(sdk::parseDocument(sdk::JsonWriter().writeDocument(overflow), sdk::Encoding::JSON));
  }
}

TEST_CASE("Full profile validates authored SFString and MFString limits in UTF-8 octets") {
  const auto document = [](const std::string &content, std::string_view edition = "4.0") {
    return parse(("<X3D version='" + std::string(edition) + "' profile='Full'><Scene>" +
                  content + "</Scene></X3D>").c_str());
  };
  std::string text;
  for (int i = 0; i < 15000; ++i) text += "\xc3\xa9";
  const auto worldInfo = [](const std::string &title, const std::string &info) {
    return "<WorldInfo title='" + title + "' info='" + info + "'/>";
  };
  std::string strings;
  for (int i = 0; i < 10; ++i) strings += "\"" + text + "\" ";
  CHECK(only(document(worldInfo(text, strings)), Category::ProfileLimit).empty());

  const auto oversized = document(worldInfo(text + "a", strings + "\"" + text + "b\""));
  const auto check = [](const auto &doc) {
    const auto issues = only(doc, Category::ProfileLimit);
    REQUIRE(issues.size() == 3);
    const auto hasMessage = [&](std::string_view message) {
      return std::ranges::any_of(issues, [&](const auto &issue) { return bare(issue.message) == message; });
    };
    CHECK(hasMessage("WorldInfo.title allows at most 30,000 UTF-8 octets in Full"));
    CHECK(hasMessage("WorldInfo.info allows at most 10 strings in Full"));
    CHECK(hasMessage("WorldInfo.info allows at most 30,000 UTF-8 octets per string in Full"));
    sdk::ValidateOptions options;
    options.profile = false;
    CHECK(sdk::validate(doc, options).diagnostics.empty());
  };
  check(oversized);
  check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(oversized), sdk::Encoding::ClassicVRML));
  check(sdk::parseDocument(sdk::JsonWriter().writeDocument(oversized), sdk::Encoding::JSON));
  CHECK(only(document(worldInfo(text + "a", strings), "4.1"), Category::ProfileLimit).empty());

  const std::string script = "<Script><field name='note' type='SFString' accessType='initializeOnly' value='" +
      text + "a'/></Script>";
  const auto scriptIssues = only(document(script), Category::ProfileLimit);
  REQUIRE(scriptIssues.size() == 1);
  CHECK(bare(scriptIssues.front().message) == "Script.note allows at most 30,000 UTF-8 octets in Full");

  const auto outsideTable = document("<Shape><Appearance><AcousticProperties DEF='Acoustics' description='" +
      text + "a'/></Appearance><Box/></Shape>");
  REQUIRE(outsideTable.scene.resolve("Acoustics"));
  CHECK(only(outsideTable, Category::ProfileLimit).empty());
}

TEST_CASE("Annex profiles count UTF-8 string limits on their listed nodes") {
  const auto doc = [](std::string_view profile, const std::string &body, std::string_view version = "4.0") {
    return sdk::parseDocument("<X3D version='" + std::string(version) + "' profile='" +
        std::string(profile) + "'><Scene>" + body + "</Scene></X3D>");
  };
  std::string text;
  for (int i = 0; i < 15'000; ++i) text += "\xc3\xa9";
  const std::string entries = "\"" + text + "\" \"1\" \"2\" \"3\" \"4\" \"5\" \"6\" \"7\" \"8\" \"9\"";
  const auto worldInfo = [](const std::string &title, const std::string &info) {
    return "<WorldInfo DEF='Info' title='" + title + "' info='" + info + "'/>";
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive", "Immersive",
                                    "CADInterchange", "MedicalInterchange"}) {
    CAPTURE(profile);
    const auto atLimit = doc(profile, worldInfo(text, entries));
    REQUIRE(sdk::validate(atLimit).diagnostics.empty());
    const auto info = std::dynamic_pointer_cast<x3d::nodes::WorldInfo>(atLimit.scene.resolve("Info"));
    REQUIRE(info);
    CHECK(info->getTitle() == text);
    REQUIRE(info->getInfo().size() == 10);
    CHECK(info->getInfo().front() == text);
    CHECK(info->getInfo().back() == "9");

    const auto over = doc(profile, worldInfo(text + "x", entries + " \"" + text + "x\""));
    const auto verify = [&](const auto &parsed) {
      const auto issues = only(parsed, Category::ProfileLimit);
      REQUIRE(issues.size() == 3);
      for (const std::string limit : {"title allows at most 30,000 UTF-8 octets",
                                      "info allows at most 10 strings",
                                      "info allows at most 30,000 UTF-8 octets per string"})
        CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
          return bare(issue.message) == "WorldInfo." + limit + " in " + profile;
        }));
    };
    verify(over);
    verify(sdk::parseDocument(sdk::VrmlWriter().writeDocument(over)));
    verify(sdk::parseDocument(sdk::JsonWriter().writeDocument(over)));
  }
  CHECK(only(doc("Interchange", worldInfo(text + "x", entries), "4.1"), Category::ProfileLimit).empty());
  CHECK(only(doc("Interchange", "<AudioClip description='" + text + "x'/>"), Category::ProfileLimit).empty());

  std::string hundredCharacters;
  for (int i = 0; i < 100; ++i) hundredCharacters += "\xc3\xa9";
  for (const std::string profile : {"Immersive", "MedicalInterchange"}) {
    std::string lines;
    for (int i = 0; i < 100; ++i) lines += "\"" + hundredCharacters + "\" ";
    const auto label = [](const std::string &strings) { return "<Shape><Text string='" + strings + "'/></Shape>"; };
    CHECK(only(doc(profile, label(lines)), Category::ProfileLimit).empty());
    const auto issues = only(doc(profile, label(lines + "\"" + hundredCharacters + "x\"")), Category::ProfileLimit);
    REQUIRE(issues.size() == 2);
  }

  const auto proto = [&](const std::string &defaultText, const std::string &instance) {
    return "<ProtoDeclare name='Info'><ProtoInterface>"
        "<field name='label' accessType='initializeOnly' type='SFString' value='" + defaultText +
        "'/></ProtoInterface><ProtoBody><WorldInfo><IS><connect nodeField='title' protoField='label'/>"
        "</IS></WorldInfo></ProtoBody></ProtoDeclare>" + instance;
  };
  const auto defaultIssue = only(doc("Immersive", proto(text + "x", "")), Category::ProfileLimit);
  REQUIRE(defaultIssue.size() == 1);
  CHECK(bare(defaultIssue[0].message) == "WorldInfo.title allows at most 30,000 UTF-8 octets in Immersive");
  const auto overrideIssue = only(doc("Immersive", proto(text,
      "<ProtoInstance name='Info'><fieldValue name='label' value='" + text +
      "x'/></ProtoInstance>")), Category::ProfileLimit);
  REQUIRE(overrideIssue.size() == 1);
  CHECK(bare(overrideIssue[0].message) == bare(defaultIssue[0].message));
}

TEST_CASE("Annex grouping limits count authored placements and keep 500 shared shapes") {
  auto body = std::string("<Shape><Box DEF='Shared'/></Shape>");
  const std::string extra = "<Shape><Box USE='Shared'/></Shape>";
  for (int i = 1; i < 500; ++i) body += extra;
  const auto authored = [](std::string_view profile, std::string_view node, const std::string &children) {
    const std::string type(node);
    return sdk::parseDocument("<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><" + type + ">" + children + "</" + type + "></Scene></X3D>");
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive", "Immersive",
                                    "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    for (const std::string_view node : {"Group", "Transform"}) {
      CAPTURE(node);
      auto atLimit = authored(profile, node, body);
      REQUIRE(sdk::validate(atLimit).diagnostics.empty());
      auto session = sdk::RuntimeSession::create(std::move(atLimit));
      session->tick(0);
      CHECK(session->fullSnapshot().added.size() == 500);

      const auto oversized = authored(profile, node, body + extra);
      const auto issues = only(oversized, Category::ProfileLimit);
      REQUIRE(issues.size() == 1);
      CHECK(bare(issues[0].message) == std::string(node) + ".children allows at most 500 values in " + profile);
    }
  }
  std::string cadChildren;
  for (int i = 0; i < 501; ++i) cadChildren += "<Group/>";
  CHECK(sdk::validate(authored("CADInterchange", "Group", cadChildren)).diagnostics.empty());
}

TEST_CASE("Full profile validates numeric array file limits and height overrides") {
  const auto world = [](const std::string &content) {
    return parse(("<X3D profile='Full' version='4.0'><Scene>" + content + "</Scene></X3D>").c_str());
  };
  const struct {
    const char *tag;
    const char *field;
    const char *type;
    const char *displayedLimit;
    int limit;
  } cases[] = {
      {"Script", "measurements", "MFDouble", "1,000", 1000},
      {"Script", "samples", "MFFloat", "1,000", 1000},
      {"Script", "indices", "MFInt32", "20,000", 20000},
      {"ElevationGrid", "height", "", "16,000", 16000},
      {"GeoElevationGrid", "height", "", "16,000", 16000},
      {"IntegerSequencer", "keyValue", "", "20,000", 20000},
  };
  for (const auto &example : cases) {
    CAPTURE(std::string_view(example.tag));
    CAPTURE(std::string_view(example.field));
    std::string values;
    for (int i = 0; i < example.limit; ++i) values += "0 ";
    const auto doc = [&](const std::string &payload) {
      if (*example.type)
        return world(std::string("<Script><field name='") + example.field + "' type='" + example.type +
            "' accessType='initializeOnly' value='" + payload + "'/></Script>");
      if (std::string_view(example.field) == "height")
        return world(std::string("<Shape><") + example.tag + " xDimension='128' zDimension='125' height='" +
            payload + "'/></Shape>");
      return world(std::string("<") + example.tag + " " + example.field + "='" + payload + "'/>");
    };
    CHECK(only(doc(values), Category::ProfileLimit).empty());
    const auto issues = only(doc(values + "0"), Category::ProfileLimit);
    REQUIRE(issues.size() == 1);
    CHECK(bare(issues.front().message) == std::string(example.tag) + "." + example.field +
        " allows at most " + example.displayedLimit + " values in Full");
  }
}

TEST_CASE("Full profile validates node lists including USE and prototype initialization") {
  const auto world = [](const std::string &content) {
    return parse(("<X3D profile='Full' version='4.0'><Scene>" + content + "</Scene></X3D>").c_str());
  };
  std::string children = "<Group DEF='Shared'/>";
  for (int i = 1; i < 500; ++i) children += "<Group USE='Shared'/>";
  const auto checkBoundary = [&](const auto &make, std::string_view message) {
    CHECK(only(make(children), Category::ProfileLimit).empty());
    const auto issues = only(make(children + "<Group USE='Shared'/>"), Category::ProfileLimit);
    REQUIRE(issues.size() == 1);
    CHECK(bare(issues.front().message) == message);
  };
  checkBoundary([&](const auto &nodes) { return world("<Group>" + nodes + "</Group>"); },
                "Group.children allows at most 500 values in Full");
  checkBoundary([&](const auto &nodes) {
    return world("<Script><field name='objects' type='MFNode' accessType='initializeOnly'>" +
                 nodes + "</field></Script>");
  }, "Script.objects allows at most 500 values in Full");
  checkBoundary([&](const auto &nodes) {
    return world("<ProtoDeclare name='Container'><ProtoInterface>"
        "<field name='items' type='MFNode' accessType='initializeOnly'/>"
        "</ProtoInterface><ProtoBody><Group><IS><connect nodeField='children' protoField='items'/>"
        "</IS></Group></ProtoBody></ProtoDeclare><ProtoInstance name='Container'>"
        "<fieldValue name='items'>" + nodes + "</fieldValue></ProtoInstance>");
  }, "Group.children allows at most 500 values in Full");

  std::string contours;
  for (int i = 0; i < 10; ++i) contours += "<Contour2D/>";
  const auto surface = [&](const auto &children) {
    return world("<Shape><NurbsTrimmedSurface>" + children + "</NurbsTrimmedSurface></Shape>");
  };
  CHECK(only(surface(contours), Category::ProfileLimit).empty());
  const auto issues = only(surface(contours + "<Contour2D/>"), Category::ProfileLimit);
  REQUIRE(issues.size() == 1);
  CHECK(bare(issues.front().message) == "NurbsTrimmedSurface.trimmingContour allows at most 10 values in Full");
}

TEST_CASE("Full and Immersive validate Script and prototype fields per access type") {
  constexpr std::array<std::string_view, 4> modes{
      "initializeOnly", "inputOnly", "outputOnly", "inputOutput"};
  const auto fields = [&](std::size_t limit, std::size_t overflowing) {
    std::string result;
    for (std::size_t mode = 0; mode < modes.size(); ++mode) {
      for (std::size_t i = 0; i < limit + (mode == overflowing); ++i) {
        result += "<field name='f" + std::to_string(mode) + "_" + std::to_string(i) +
            "' accessType='" + std::string(modes[mode]) + "' type='SFFloat'/>";
      }
    }
    return result;
  };
  for (const std::string profile : {"Full", "Immersive"}) {
    CAPTURE(profile);
    const auto document = [&](const std::string &fragment) {
      return parse(("<X3D version='4.0' profile='" + profile + "'><Scene>" +
          fragment + "</Scene></X3D>").c_str());
    };
    const auto check = [&](const std::string &node, std::size_t limit, const auto &wrap) {
      CAPTURE(node);
      CHECK(only(document(wrap(fields(limit, modes.size()))), Category::ProfileLimit).empty());
      for (std::size_t mode = 0; mode < modes.size(); ++mode) {
        CAPTURE(modes[mode]);
        const auto original = document(wrap(fields(limit, mode)));
        const auto checkError = [&](const auto &candidate) {
          const auto diagnostics = only(candidate, Category::ProfileLimit);
          REQUIRE(diagnostics.size() == 1);
          CHECK(diagnostics.front().severity == Severity::Warning);
          CHECK(bare(diagnostics.front().message) == node + " allows at most " +
                std::to_string(limit) + " " + std::string(modes[mode]) + " fields in " + profile);
        };
        checkError(original);
        checkError(sdk::parseDocument(sdk::VrmlWriter().writeDocument(original), sdk::Encoding::ClassicVRML));
        checkError(sdk::parseDocument(sdk::JsonWriter().writeDocument(original), sdk::Encoding::JSON));
        sdk::ValidateOptions options;
        options.profile = false;
        CHECK(std::ranges::none_of(sdk::validate(original, options).diagnostics,
                                   [](const auto &issue) { return issue.category == Category::ProfileLimit; }));
      }
    };
    check("Script", 25, [](const std::string &interface) {
      return "<Script DEF='OfInterest'>" + interface + "</Script>";
    });
    const auto exactScript = document("<Script DEF='FullInterface'>" + fields(25, modes.size()) + "</Script>");
    const auto script = exactScript.scene.resolve("FullInterface");
    REQUIRE(script);
    const auto declarations = exactScript.scene.authorFields->authorFields(*script);
    REQUIRE(declarations.size() == 100);
    for (const auto mode : {x3d::core::AccessType::InitializeOnly, x3d::core::AccessType::InputOnly,
                            x3d::core::AccessType::OutputOnly, x3d::core::AccessType::InputOutput}) {
      CHECK(std::ranges::count(declarations, mode, &x3d::core::FieldInfo::access) == 25);
    }
    check("ProtoDeclare", 30, [](const std::string &interface) {
      return "<ProtoDeclare name='P'><ProtoInterface>" + interface +
          "</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>";
    });
    check("ExternProtoDeclare", 30, [](const std::string &interface) {
      return "<ExternProtoDeclare name='E' url='&quot;lib.x3d&quot;'>" + interface + "</ExternProtoDeclare>";
    });
    check("Script", 25, [](const std::string &interface) {
      return "<ProtoDeclare name='P'><ProtoBody><Script DEF='Nested'>" + interface +
          "</Script></ProtoBody></ProtoDeclare>";
    });
  }
}

TEST_CASE("validate checks the ten-URL file limit at authored and initialized fields") {
  const auto urls = [](int count) {
    std::string result;
    for (int i = 0; i < count; ++i) result += "&quot;candidate" + std::to_string(i) + "&quot; ";
    return result;
  };
  const auto document = [](std::string_view profile, const std::string &body,
                           std::string_view version = "4.0") {
    return "<X3D version='" + std::string(version) + "' profile='" + std::string(profile) +
        "'><head><component name='Core' level='2'/></head><Scene>" + body + "</Scene></X3D>";
  };
  const auto nodes = [&](int count) {
    const auto values = urls(count);
    return "<Shape><Appearance><ImageTexture url='" + values + "'/></Appearance><Box/></Shape>"
        "<Background frontUrl='" + values + "' backUrl='" + values +
        "'/><GeoLOD child4Url='" + values + "'/><ExternProtoDeclare name='Library' url='" +
        values + "'/>";
  };
  const auto limitIssues = [](const auto &doc) {
    auto issues = only(doc, Category::ProfileLimit);
    std::erase_if(issues, [](const auto &d) { return !bare(d.message).ends_with("10 URL candidates"); });
    return issues;
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                    "Immersive", "CADInterchange", "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    CHECK(limitIssues(sdk::parseDocument(document(profile, nodes(10)))).empty());
    const auto invalid = sdk::parseDocument(document(profile, nodes(11)));
    const auto issues = limitIssues(invalid);
    REQUIRE(issues.size() == 5);
    for (const auto *field : {"ImageTexture.url", "Background.frontUrl", "Background.backUrl",
                              "GeoLOD.child4Url", "ExternProtoDeclare.url"})
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return bare(issue.message) == profile + " " + field + " allows at most 10 URL candidates";
      }));
    if (profile == "Full")
      for (const auto &wire : {sdk::XmlWriter().writeDocument(invalid),
                               sdk::VrmlWriter().writeDocument(invalid),
                               sdk::JsonWriter().writeDocument(invalid)})
        CHECK(limitIssues(sdk::parseDocument(wire)).size() == 5);
  }
  CHECK(limitIssues(sdk::parseDocument(document("Core", nodes(11)))).empty());
  CHECK(limitIssues(sdk::parseDocument(document("Full", nodes(11), "4.1"))).empty());

  const auto proto = [&](const std::string &initial, const std::string &body) {
    return "<ProtoDeclare name='Tex'><ProtoInterface>"
        "<field name='images' type='MFString' accessType='initializeOnly' value='" + initial +
        "'/></ProtoInterface><ProtoBody><ImageTexture>"
        "<IS><connect nodeField='url' protoField='images'/></IS>"
        "</ImageTexture></ProtoBody></ProtoDeclare>" + body;
  };
  CHECK(limitIssues(sdk::parseDocument(document("MPEG4Interactive", proto(urls(11), "")))).size() == 1);
  const auto override = "<Shape><Appearance><ProtoInstance name='Tex' containerField='texture'>"
      "<fieldValue name='images' value='" + urls(11) +
      "'/></ProtoInstance></Appearance><Box/></Shape>";
  CHECK(limitIssues(sdk::parseDocument(document("MPEG4Interactive", proto(urls(10), override)))).size() == 1);

  const auto inlined = sdk::parseDocument(
      document("Full", "<Inline url='&quot;child.x3d&quot;'/>"), sdk::Encoding::XML, "", {},
      [&](const auto &, const auto &) {
        auto child = sdk::parseDocument(document("MPEG4Interactive", nodes(11)));
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(inlined.scene.expandedInlineScenes.size() == 1);
  const auto issues = limitIssues(inlined);
  REQUIRE(issues.size() == 5);
  CHECK(std::ranges::all_of(issues, [](const auto &issue) {
    return issue.message.starts_with("MPEG4Interactive ");
  }));
}

namespace {

std::string annexRepeated(std::string_view value, std::size_t count) {
  std::string result;
  result.reserve(value.size() * count);
  for (std::size_t i = 0; i < count; ++i) result += value;
  return result;
}

sdk::X3DDocument annexArrayDocument(std::string_view profile, const std::string &body) {
  return sdk::parseDocument("<X3D version='4.0' profile='" + std::string(profile) +
      "'><Scene>" + body + "</Scene></X3D>");
}

} // namespace

TEST_CASE("Annex profiles enforce numeric and node array capacities on listed nodes") {
  struct FieldCase {
    const char *node;
    const char *tuple;
    std::size_t limit;
    const char *displayedLimit;
  };
  const FieldCase cases[] = {
      {"MetadataDouble", "1.25 ", 1'000, "1,000"},
      {"MetadataFloat", "1.25 ", 1'000, "1,000"},
      {"MetadataInteger", "1 ", 20'000, "20,000"},
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                    "CADInterchange", "Immersive", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const auto &c : cases) {
      CAPTURE(c.node);
      const auto make = [&](std::size_t count) {
        return annexArrayDocument(profile, "<" + std::string(c.node) +
            " name='array' value='" + annexRepeated(c.tuple, count) + "'/>");
      };
      REQUIRE(sdk::validate(make(c.limit)).diagnostics.empty());
      const auto issues = only(make(c.limit + 1), Category::ProfileLimit);
      REQUIRE(issues.size() == 1);
      CHECK(bare(issues[0].message) == std::string(c.node) + ".value allows at most " +
            c.displayedLimit + " values in " + profile);
    }
    const auto nodes = [](int count) {
      std::string children = "<MetadataFloat DEF='Entry' name='entry'/>";
      for (int i = 1; i < count; ++i) children += "<MetadataFloat USE='Entry'/>";
      return "<MetadataSet name='set'>" + children + "</MetadataSet>";
    };
    REQUIRE(sdk::validate(annexArrayDocument(profile, nodes(500))).diagnostics.empty());
    const auto excess = only(annexArrayDocument(profile, nodes(501)), Category::ProfileLimit);
    REQUIRE(excess.size() == 1);
    CHECK(bare(excess[0].message) == "MetadataSet.value allows at most 500 values in " + profile);
  }

  sdk::X3DDocument authored;
  authored.version = "4.0";
  authored.profile = x3d::runtime::Profile::Interactive;
  auto metadata = std::make_shared<x3d::nodes::MetadataFloat>();
  metadata->setName("array");
  authored.scene.rootNodes = {metadata};
  metadata->setValue(x3d::core::MFFloat(1'000, 1.0f));
  CHECK(sdk::validate(authored).diagnostics.empty());
  metadata->setValue(x3d::core::MFFloat(1'001, 1.0f));
  const auto authoredIssues = only(authored, Category::ProfileLimit);
  REQUIRE(authoredIssues.size() == 1);
  CHECK(bare(authoredIssues.front().message) == "MetadataFloat.value allows at most 1,000 values in Interactive");

  const auto proto = [](std::size_t count, std::string_view instance) {
    return annexArrayDocument("Immersive",
        "<ProtoDeclare name='Count'><ProtoInterface>"
        "<field name='numbers' type='MFFloat' accessType='initializeOnly' value='" +
        annexRepeated("1 ", count) +
        "'/></ProtoInterface><ProtoBody><MetadataFloat name='count'><IS>"
        "<connect nodeField='value' protoField='numbers'/></IS></MetadataFloat>"
        "</ProtoBody></ProtoDeclare>" + std::string(instance));
  };
  const auto defaultIssue = only(proto(1'001, ""), Category::ProfileLimit);
  REQUIRE(defaultIssue.size() == 1);
  CHECK(bare(defaultIssue[0].message) == "MetadataFloat.value allows at most 1,000 values in Immersive");
  const auto overrideIssue = only(proto(1'000, "<ProtoInstance name='Count'><fieldValue name='numbers' value='" +
      annexRepeated("1 ", 1'001) + "'/></ProtoInstance>"), Category::ProfileLimit);
  REQUIRE(overrideIssue.size() == 1);
  CHECK(bare(overrideIssue[0].message) == bare(defaultIssue[0].message));
}

TEST_CASE("Annex profile arrays count typed tuples and times across encodings") {
  struct FieldCase {
    const char *type;
    const char *tuple;
    std::size_t limit;
    const char *displayedLimit;
  };
  const FieldCase cases[] = {
      {"MFRotation", "0 1 0 1 ", 1'000, "1,000"},
      {"MFTime", "0.5 ", 1'000, "1,000"},
      {"MFColor", "0.125 0.5 1 ", 15'000, "15,000"},
      {"MFColorRGBA", "0.125 0.5 1 0.75 ", 15'000, "15,000"},
      {"MFVec2d", "1 2 ", 15'000, "15,000"},
      {"MFVec2f", "1 2 ", 15'000, "15,000"},
      {"MFVec3d", "1 2 3 ", 15'000, "15,000"},
      {"MFVec3f", "1 2 3 ", 15'000, "15,000"},
  };
  for (const auto &c : cases) {
    CAPTURE(c.type);
    const auto make = [&](std::size_t count) {
      return annexArrayDocument("Immersive", "<Script DEF='Handler'><field name='payload' "
          "accessType='inputOutput' type='" + std::string(c.type) + "' value='" +
          annexRepeated(c.tuple, count) + "'/></Script>");
    };
    REQUIRE(sdk::validate(make(c.limit)).diagnostics.empty());
    const auto over = make(c.limit + 1);
    const auto check = [&](const auto &doc) {
      const auto issues = only(doc, Category::ProfileLimit);
      REQUIRE(issues.size() == 1);
      CHECK(bare(issues[0].message) == std::string("Script.payload allows at most ") +
            c.displayedLimit + " values in Immersive");
    };
    check(over);
    check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(over)));
    check(sdk::parseDocument(sdk::JsonWriter().writeDocument(over)));
  }
}

TEST_CASE("Annex array capacities preserve larger geometry and texture overrides") {
  const auto color = annexRepeated("0 0 1 1 ", 15'001);
  CHECK(only(annexArrayDocument("CADInterchange", "<ColorRGBA color='" + color + "'/>"),
             Category::ProfileLimit).empty());
  REQUIRE(only(annexArrayDocument("Interchange", "<ColorRGBA color='" + color + "'/>"),
               Category::ProfileLimit).size() == 1);
  const auto height = [](std::size_t width) {
    return "<Shape><ElevationGrid xDimension='" + std::to_string(width) +
        "' zDimension='1' height='" + annexRepeated("0 ", width) + "'/></Shape>";
  };
  CHECK(only(annexArrayDocument("Immersive", height(16'000)), Category::ProfileLimit).empty());
  const auto eGrid = only(annexArrayDocument("Immersive", height(16'001)), Category::ProfileLimit);
  REQUIRE(eGrid.size() == 1);
  CHECK(bare(eGrid[0].message) == "ElevationGrid.height allows at most 16,000 values in Immersive");
  REQUIRE(only(annexArrayDocument("Interactive", height(1'001)), Category::ProfileLimit).size() == 1);

  const auto polyPoint = [](std::size_t count) {
    return "<Shape><Polypoint2D point='" + annexRepeated("0 0 ", count) + "'/></Shape>";
  };
  for (const std::string profile : {"Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    CHECK(only(annexArrayDocument(profile, polyPoint(5'000)), Category::ProfileLimit).empty());
    REQUIRE(only(annexArrayDocument(profile, polyPoint(5'001)), Category::ProfileLimit).size() == 1);
  }
  const auto coords4 = [](std::size_t count) {
    return "<TextureCoordinate4D point='" + annexRepeated("0 0 0 1 ", count) + "'/>";
  };
  CHECK(only(annexArrayDocument("MedicalInterchange", coords4(65'535)), Category::ProfileLimit).empty());
  const auto textureCoords = only(annexArrayDocument("MedicalInterchange", coords4(65'536)),
                                  Category::ProfileLimit);
  REQUIRE(textureCoords.size() == 1);
  CHECK(bare(textureCoords[0].message).ends_with("65,535 coordinates in MedicalInterchange"));

  const auto voxels = annexRepeated("0 ", 32 * 32 * 32);
  CHECK(only(annexArrayDocument("MedicalInterchange",
      "<VolumeData><PixelTexture3D containerField='voxels' image='1 32 32 32 " +
      voxels + "'/></VolumeData>"), Category::ProfileLimit).empty());

  const auto textures = annexRepeated("<PixelTexture/>", 512);
  CHECK(only(annexArrayDocument("MedicalInterchange", "<ComposedTexture3D>" + textures +
                               "</ComposedTexture3D>"), Category::ProfileLimit).empty());
}

TEST_SUITE_END();
