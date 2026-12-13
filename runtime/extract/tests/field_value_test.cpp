// FieldValue: one typed value for every field type, the strict text codec,
// and the typed writeField/postEvent overloads.
#include "FieldValue.hpp"
#include "FieldValueIO.hpp"
#include "JsonWriter.hpp"
#include "ProtoNameMaps.hpp"
#include "RuntimeSessionDecl.hpp"
#include "Validate.hpp"
#include "VrmlWriter.hpp"
#include "X3DParse.hpp"

#include "doctest/doctest.h"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <map>
#include <set>
#include <string>
#include <string_view>

using namespace x3d::runtime;
using namespace x3d::core;
using x3d::codec::formatFieldValue;
using x3d::codec::parseFieldValue;
using x3d::nodes::X3DNode;

namespace {
constexpr X3DFieldType kAllTypes[] = {
    X3DFieldType::SFBool,     X3DFieldType::SFColor,    X3DFieldType::SFColorRGBA,
    X3DFieldType::SFDouble,   X3DFieldType::SFFloat,    X3DFieldType::SFImage,
    X3DFieldType::SFInt32,    X3DFieldType::SFMatrix3d, X3DFieldType::SFMatrix3f,
    X3DFieldType::SFMatrix4d, X3DFieldType::SFMatrix4f, X3DFieldType::SFNode,
    X3DFieldType::SFQuaternion, X3DFieldType::SFRotation, X3DFieldType::SFString,
    X3DFieldType::SFTime,     X3DFieldType::SFVec2d,    X3DFieldType::SFVec2f,
    X3DFieldType::SFVec3d,    X3DFieldType::SFVec3f,    X3DFieldType::SFVec4d,
    X3DFieldType::SFVec4f,    X3DFieldType::MFBool,     X3DFieldType::MFColor,
    X3DFieldType::MFColorRGBA, X3DFieldType::MFDouble,  X3DFieldType::MFFloat,
    X3DFieldType::MFImage,    X3DFieldType::MFInt32,    X3DFieldType::MFMatrix3d,
    X3DFieldType::MFMatrix3f, X3DFieldType::MFMatrix4d, X3DFieldType::MFMatrix4f,
    X3DFieldType::MFNode,     X3DFieldType::MFQuaternion, X3DFieldType::MFRotation,
    X3DFieldType::MFString,   X3DFieldType::MFTime,     X3DFieldType::MFVec2d,
    X3DFieldType::MFVec2f,    X3DFieldType::MFVec3d,    X3DFieldType::MFVec3f,
    X3DFieldType::MFVec4d,    X3DFieldType::MFVec4f,    X3DFieldType::SFEnum,
    X3DFieldType::MFEnum};

// Attribute text with a non-default value for each non-node type.
const std::map<X3DFieldType, std::string> kSamples = {
    {X3DFieldType::SFBool, "true"}, {X3DFieldType::SFColor, "0.25 0.5 1"},
    {X3DFieldType::SFColorRGBA, "0.25 0.5 1 0.75"}, {X3DFieldType::SFDouble, "1.0000000001"},
    {X3DFieldType::SFFloat, "0.1"}, {X3DFieldType::SFImage, "2 1 3 0xFF0000 0x00FF00"},
    {X3DFieldType::SFInt32, "-7"}, {X3DFieldType::SFMatrix3d, "1 2 3 4 5 6 7 8 9"},
    {X3DFieldType::SFMatrix3f, "1 2 3 4 5 6 7 8 9"},
    {X3DFieldType::SFMatrix4d, "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16"},
    {X3DFieldType::SFMatrix4f, "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16"},
    {X3DFieldType::SFQuaternion, "0 0 0.7071 0.7071"}, {X3DFieldType::SFRotation, "0 1 0 1.5"},
    {X3DFieldType::SFString, "a \"quoted\" word"}, {X3DFieldType::SFTime, "12.5"},
    {X3DFieldType::SFVec2d, "1.5 -2"}, {X3DFieldType::SFVec2f, "1.5 -2"},
    {X3DFieldType::SFVec3d, "1 2 3"}, {X3DFieldType::SFVec3f, "1 2 3"},
    {X3DFieldType::SFVec4d, "1 2 3 4"}, {X3DFieldType::SFVec4f, "1 2 3 4"},
    {X3DFieldType::MFBool, "true false true"}, {X3DFieldType::MFColor, "1 0 0 0 1 0"},
    {X3DFieldType::MFColorRGBA, "1 0 0 1 0 1 0 0.5"}, {X3DFieldType::MFDouble, "1 2.5"},
    {X3DFieldType::MFFloat, "1 2.5 -3"}, {X3DFieldType::MFImage, "1 1 1 0x80 1 1 2 0x0102"},
    {X3DFieldType::MFInt32, "1 -2 3"}, {X3DFieldType::MFMatrix3d, "1 0 0 0 1 0 0 0 1"},
    {X3DFieldType::MFMatrix3f, "1 0 0 0 1 0 0 0 1"},
    {X3DFieldType::MFMatrix4d, "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"},
    {X3DFieldType::MFMatrix4f, "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"},
    {X3DFieldType::MFQuaternion, "0 0 0 1"}, {X3DFieldType::MFRotation, "0 0 1 0 1 0 0 3.14"},
    {X3DFieldType::MFString, R"("a" "b \"c\"" "d\\e")"}, {X3DFieldType::MFTime, "0 1"},
    {X3DFieldType::MFVec2d, "1 2 3 4"}, {X3DFieldType::MFVec2f, "1 2 3 4"},
    {X3DFieldType::MFVec3d, "1 2 3"}, {X3DFieldType::MFVec3f, "1 2 3 4 5 6"},
    {X3DFieldType::MFVec4d, "1 2 3 4"}, {X3DFieldType::MFVec4f, "1 2 3 4"},
    {X3DFieldType::SFEnum, "LINEAR"}, {X3DFieldType::MFEnum, "\"A\""}};
} // namespace

TEST_CASE("Core Level 1 reads and routes every metadata and WorldInfo field") {
  using Type = X3DFieldType;
  using Encoding = x3d::codec::Encoding;
  const auto components = profileComponents(Profile::Core, X3DVersion{4, 0});
  REQUIRE(components.size() == 1);
  CHECK(components.front().name == "Core");
  CHECK(components.front().level == 1);
  const std::set<std::string_view> encodingAndStatementFields{"IS", "DEF", "USE", "class", "id", "style"};
  struct NodeCase {
    std::string type;
    std::string fields;
    std::map<std::string, FieldValue> initial;
    std::map<std::string, FieldValue> updates;
  };
  const std::string metadata = "<MetadataString USE='Member' containerField='metadata'/>";
  const auto value = [](Type type, auto data) { return FieldValue::of(type, std::move(data)); };
  const std::vector<NodeCase> cases{
      {"MetadataBoolean", "value='true false'", {{"value", value(Type::MFBool, MFBool{true, false})}},
       {{"value", value(Type::MFBool, MFBool{false})}}},
      {"MetadataDouble", "value='1.0000000001'", {{"value", value(Type::MFDouble, MFDouble{1.0000000001})}},
       {{"value", value(Type::MFDouble, MFDouble{2.0000000001})}}},
      {"MetadataFloat", "value='1.25'", {{"value", value(Type::MFFloat, MFFloat{1.25f})}},
       {{"value", value(Type::MFFloat, MFFloat{2.5f})}}},
      {"MetadataInteger", "value='-7'", {{"value", value(Type::MFInt32, MFInt32{-7})}},
       {{"value", value(Type::MFInt32, MFInt32{8})}}},
      {"MetadataSet", "", {{"value", FieldValue(Type::MFNode)}}, {{"value", FieldValue(Type::MFNode)}}},
      {"MetadataString", "value='&quot;start&quot;'", {{"value", value(Type::MFString, MFString{"start"})}},
       {{"value", value(Type::MFString, MFString{"updated", ""})}}},
      {"WorldInfo", "title='Start' info='&quot;initial&quot;'",
       {{"title", value(Type::SFString, std::string{"Start"})}, {"info", value(Type::MFString, MFString{"initial"})}},
       {{"title", value(Type::SFString, std::string{"Updated"})}, {"info", value(Type::MFString, MFString{"new"})}}},
  };
  for (const auto &entry : cases) {
    CAPTURE(entry.type);
    auto initial = entry.initial;
    auto updates = entry.updates;
    initial.emplace("metadata", FieldValue(Type::SFNode));
    updates.emplace("metadata", FieldValue(Type::SFNode));
    const bool isMetadata = entry.type != "WorldInfo";
    if (isMetadata) {
      initial.emplace("name", value(Type::SFString, std::string{"entry"}));
      initial.emplace("reference", value(Type::SFString, std::string{"urn:initial"}));
      updates.emplace("name", value(Type::SFString, std::string{"updated"}));
      updates.emplace("reference", value(Type::SFString, std::string{"urn:updated"}));
    }
    const std::string attributes = isMetadata ? " name='entry' reference='urn:initial' " : " ";
    const std::string members = entry.type == "MetadataSet"
        ? "<MetadataString USE='Member' containerField='value'/>" : "";
    std::string xml = "<X3D version='4.0' profile='Core'><head>"
                      "<component name='Core' level='1'/><unit category='length' name='centimetre' conversionFactor='0.01'/>"
                      "<meta name='title' content='Core metadata'/></head><Scene>"
                      "<MetadataString DEF='Member' name='member'/>"
                      "<MetadataString DEF='Replacement' name='replacement'/><" + entry.type + " DEF='Source'" +
                      attributes + entry.fields + ">" + metadata + members + "</" + entry.type + "><" +
                      entry.type + " DEF='Receiver'" + (isMetadata ? " name='receiver'" : "") + "/>";
    for (const auto &[field, _] : updates)
      xml += "<ROUTE fromNode='Source' fromField='" + field + "_changed' toNode='Receiver' toField='set_" + field + "'/>";
    xml += "</Scene></X3D>";
    const auto authored = x3d::codec::parseDocument(xml);
    for (auto doc : {authored,
                     x3d::codec::parseDocument(x3d::codec::VrmlWriter{}.writeDocument(authored), Encoding::ClassicVRML),
                     x3d::codec::parseDocument(x3d::codec::JsonWriter{}.writeDocument(authored), Encoding::JSON)}) {
      REQUIRE(validate(doc).valid());
      CHECK(doc.version == "4.0");
      CHECK(doc.profileName() == "Core");
      REQUIRE(doc.head.components.size() == 1);
      CHECK(doc.head.components.front().name == "Core");
      CHECK(doc.head.components.front().level == 1);
      REQUIRE(doc.head.units.size() == 1);
      CHECK(doc.head.units.front().category == "length");
      CHECK(doc.head.units.front().name == "centimetre");
      CHECK(doc.head.units.front().conversionFactor == doctest::Approx(0.01));
      REQUIRE(doc.head.meta.size() == 1);
      CHECK(doc.head.meta.front().name == "title");
      CHECK(doc.head.meta.front().content == "Core metadata");
      SessionOptions options;
      options.hostCapabilities = HostCapabilities{{}, {Profile::Core}};
      auto session = RuntimeSession::create(std::move(doc), options);
      REQUIRE(session->routes().routesAdded == updates.size());
      const auto source = session->scene().resolve("Source");
      const auto receiver = session->scene().resolve("Receiver");
      const auto member = session->scene().resolve("Member");
      const auto replacement = session->scene().resolve("Replacement");
      REQUIRE(source);
      REQUIRE(receiver);
      REQUIRE(member);
      REQUIRE(replacement);
      for (const auto &field : source->fields()) {
        if (field.since <= X3DVersion{4, 0} && !encodingAndStatementFields.contains(field.x3dName))
          CHECK_MESSAGE(initial.contains(field.x3dName), field.x3dName);
      }
      initial.at("metadata") = value(Type::SFNode, member);
      updates.at("metadata") = value(Type::SFNode, replacement);
      if (entry.type == "MetadataSet") {
        initial.at("value") = value(Type::MFNode, MFNode{member});
        updates.at("value") = value(Type::MFNode, MFNode{replacement, member});
      }

      auto &ctx = session->context();
      std::map<std::string, std::vector<FieldValue>> events;
      for (const auto &unboundPair : updates) {
        // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
        const auto &name = std::get<0>(unboundPair);
        const auto &updated = std::get<1>(unboundPair);
        CAPTURE(name);
        const auto *field = findField(*source, name);
        REQUIRE(field);
        CHECK(field->access == AccessType::InputOutput);
        CHECK(field->type == updated.type());
        CHECK(readFieldValue(*source, *field) == initial.at(name));
        ctx.observe(receiver.get(), name + "_changed", [&](const auto &event) {
          const auto received = FieldValue::fromAny(event.type(), event.value);
          REQUIRE(received);
          events[std::string(event.field)].push_back(*received);
        });
        CHECK(ctx.postEvent(source.get(), "set_" + name, updated) == FieldWriteResult::Ok);
      }
      session->tick(1.0);
      for (const auto &unboundPair : updates) {
        // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
        const auto &name = unboundPair.first;
        const auto &updated = unboundPair.second;
        CAPTURE(name);
        const auto *sourceField = findField(*source, name);
        const auto *receiverField = findField(*receiver, name);
        REQUIRE(sourceField);
        REQUIRE(receiverField);
        CHECK(readFieldValue(*source, *sourceField) == updated);
        CHECK(readFieldValue(*receiver, *receiverField) == updated);
        CHECK(events[name] == std::vector<FieldValue>{updated});
      }
    }
  }
}

TEST_CASE("FieldValue: every field type round-trips read -> write -> read through reflection") {
  std::set<X3DFieldType> covered;
  for (const auto &entry : x3d::nodes::X3DNodeFactory::registry()) {
    const auto &name = entry.first; // not a binding: clang 14 cannot capture bindings
    auto node = entry.second();
    for (const auto &f : node->fields()) {
      if (!f.get || !f.set || covered.count(f.type)) continue;
      auto before = readFieldValue(*node, f);
      REQUIRE_MESSAGE(before, name << "." << f.x3dName);
      CHECK(before->type() == f.type);
      if (f.isEnum()) f.setEnumString(*node, std::any_cast<std::string>(before->toAny()));
      else f.set(*node, before->toAny());
      CHECK(readFieldValue(*node, f) == before);
      covered.insert(f.type);
    }
  }
  // Some types appear only in author fields (Script, shaders): declare one
  // field of every type on a Script and round-trip those too.
  std::string fields;
  for (const auto &[type, text] : kSamples) {
    if (type == X3DFieldType::SFEnum || type == X3DFieldType::MFEnum) continue;
    const std::string name = std::string(x3d::codec::fieldTypeName(type));
    std::string escaped;
    for (char c : text) escaped += c == '"' ? std::string("&quot;") : std::string(1, c);
    fields += "<field name='f" + name + "' type='" + name + "' accessType='inputOutput' value=\"" +
              escaped + "\"/>";
  }
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Script DEF='S'>" + fields +
          "<field name='bare' type='SFRotation' accessType='inputOutput'/></Script></Scene></X3D>",
      x3d::codec::Encoding::XML));
  const X3DNode &script = *s->scene().defs.at("S");
  for (const auto &f : s->context().authorFields().authorFields(script)) {
    auto before = readFieldValue(script, f);
    REQUIRE_MESSAGE(before, f.x3dName);
    CHECK(before->type() == f.type);
    f.set(const_cast<X3DNode &>(script), before->toAny());
    CHECK(readFieldValue(script, f) == before);
    covered.insert(f.type);
  }
  for (const auto &f : s->context().authorFields().authorFields(script))
    if (f.x3dName == "bare")
      CHECK(*readFieldValue(script, f)->get<SFRotation>() == SFRotation{0, 0, 1, 0});
  for (auto t : kAllTypes) CHECK_MESSAGE(covered.count(t), int(t));
}

TEST_CASE("FieldValue: the strict codec round-trips a sample of every text type") {
  for (auto t : kAllTypes) {
    if (t == X3DFieldType::SFNode || t == X3DFieldType::MFNode) {
      CHECK_FALSE(parseFieldValue(t, ""));
      continue;
    }
    const std::string &text = kSamples.at(t);
    auto parsed = parseFieldValue(t, text);
    REQUIRE_MESSAGE(parsed, int(t) << ": " << parsed.error);
    CHECK(parsed.value->type() == t);
    auto again = parseFieldValue(t, formatFieldValue(*parsed.value));
    REQUIRE_MESSAGE(again, int(t) << ": " << formatFieldValue(*parsed.value));
    CHECK(*again.value == *parsed.value);
  }
}

TEST_CASE("FieldValue: X3D 4.0 type defaults agree with omitted author fields") {
  using Type = X3DFieldType;
  const std::string identity3 = "1 0 0 0 1 0 0 0 1";
  const std::string identity4 = "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1";
  const std::map<Type, std::string> singleDefaults = {
      {Type::SFBool, "false"}, {Type::SFColor, "0 0 0"},
      {Type::SFColorRGBA, "0 0 0 0"}, {Type::SFDouble, "0"},
      {Type::SFFloat, "0"}, {Type::SFImage, "0 0 0"}, {Type::SFInt32, "0"},
      {Type::SFMatrix3d, identity3}, {Type::SFMatrix3f, identity3},
      {Type::SFMatrix4d, identity4}, {Type::SFMatrix4f, identity4},
      {Type::SFRotation, "0 0 1 0"}, {Type::SFString, ""}, {Type::SFTime, "-1"},
      {Type::SFVec2d, "0 0"}, {Type::SFVec2f, "0 0"},
      {Type::SFVec3d, "0 0 0"}, {Type::SFVec3f, "0 0 0"},
      {Type::SFVec4d, "0 0 0 1"}, {Type::SFVec4f, "0 0 0 1"},
  };
  std::string fields;
  std::map<std::string, FieldValue> expected;
  for (auto type : kAllTypes) {
    if (type == Type::SFEnum || type == Type::MFEnum ||
        type == Type::SFQuaternion || type == Type::MFQuaternion)
      continue;
    const std::string name(x3d::codec::fieldTypeName(type));
    FieldValue value(type);
    if (type == Type::SFNode) {
      REQUIRE(value.get<SFNode>());
      CHECK_FALSE(*value.get<SFNode>());
    } else if (type == Type::MFNode) {
      REQUIRE(value.get<MFNode>());
      CHECK(value.get<MFNode>()->empty());
    } else {
      const auto parsed = parseFieldValue(type, value.isMF() ? "" : singleDefaults.at(type));
      REQUIRE_MESSAGE(parsed, name << ": " << parsed.error);
      CHECK_MESSAGE(value == *parsed.value, name);
      value = *parsed.value;
    }
    const auto scriptDefault = FieldValue::fromAny(type, fieldTypeDefault(type));
    CHECK_MESSAGE(scriptDefault == value, name);
    expected.emplace("field" + name, value);
    fields += "<field name='field" + name + "' type='" + name + "' accessType='inputOutput'/>";
  }
  auto session = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Script DEF='S'>" + fields +
          "</Script></Scene></X3D>", x3d::codec::Encoding::XML));
  const X3DNode &script = *session->scene().defs.at("S");
  const auto actual = session->context().authorFields().authorFields(script);
  REQUIRE(actual.size() == expected.size());
  for (const auto &field : actual)
    CHECK_MESSAGE(readFieldValue(script, field) == expected.at(field.x3dName), field.x3dName);
}

TEST_CASE("FieldValue: the strict codec names what is wrong; the lenient one still pads") {
  auto short3 = parseFieldValue(X3DFieldType::SFVec3f, "1 2");
  CHECK_FALSE(short3);
  CHECK(short3.error.find("component 3") != std::string::npos);
  CHECK(std::any_cast<SFVec3f>(x3d::codec::parseValue(X3DFieldType::SFVec3f, "1 2")) ==
        SFVec3f{1, 2, 0});

  CHECK(parseFieldValue(X3DFieldType::MFVec3f, "1 2 3 4").error.find("component 2 of value 2") !=
        std::string::npos);
  CHECK(parseFieldValue(X3DFieldType::SFFloat, "abc").error.find("'abc' is not a number") !=
        std::string::npos);
  CHECK_FALSE(parseFieldValue(X3DFieldType::SFFloat, "1e40"));
  CHECK(parseFieldValue(X3DFieldType::SFDouble, "1e40"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::SFInt32, "2147483648"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::SFBool, "yes"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::MFString, R"("a" b)"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::MFString, R"("a)"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::MFString, R"("a\n")"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::SFImage, "2 1 1 0x10"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::SFImage, "1 1 1 0x100"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::SFEnum, "A B"));
  // Enum tokens may be bare or double-quoted (the XML attribute form).
  auto quoted = parseFieldValue(X3DFieldType::MFEnum, R"("LEFT" "TOP")");
  REQUIRE_MESSAGE(quoted, quoted.error);
  CHECK(*quoted.value->get<std::vector<std::string>>() == std::vector<std::string>{"LEFT", "TOP"});
  CHECK(*parseFieldValue(X3DFieldType::SFEnum, R"("LINEAR")").value->get<std::string>() == "LINEAR");
  CHECK_FALSE(parseFieldValue(X3DFieldType::MFEnum, R"("LEFT)"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::MFEnum, R"("")"));
  CHECK_FALSE(parseFieldValue(X3DFieldType::MFEnum, "'LEFT'"));
  CHECK(parseFieldValue(X3DFieldType::MFString, "").value->get<std::vector<std::string>>()->empty());
  CHECK(parseFieldValue(X3DFieldType::MFString, R"([ "x", "y" ])"));
  // An empty MFImage is a valid empty list (it failed as a truncated image).
  auto noImages = parseFieldValue(X3DFieldType::MFImage, "");
  REQUIRE_MESSAGE(noImages, noImages.error);
  CHECK(noImages.value->get<MFImage>()->empty());
  CHECK_FALSE(parseFieldValue(X3DFieldType::SFImage, ""));
}

TEST_CASE("FieldValue: MF tuples view as flat scalars aliasing storage") {
  auto v = FieldValue::of(X3DFieldType::MFVec3f, MFVec3f{{1, 2, 3}, {4, 5, 6}});
  const auto floats = v.floats();
  REQUIRE(floats.size() == 6);
  CHECK(floats.data() == &v.get<MFVec3f>()->front().x);
  CHECK(floats[4] == 5);
  CHECK(v.doubles().empty());
  CHECK(FieldValue::of(X3DFieldType::SFTime, 2.0).doubles().size() == 1);
  CHECK(FieldValue(X3DFieldType::MFString).floats().empty());
  CHECK_THROWS_AS(FieldValue::of(X3DFieldType::SFFloat, 1.0), std::invalid_argument);
  CHECK_FALSE(FieldValue::fromAny(X3DFieldType::SFFloat, std::any(1.0)));
}

TEST_CASE("FieldValue: typed writes check the declared type, and events carry the value") {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene><TimeSensor DEF="T"/><Fog DEF="F"/>
         <Transform DEF="X"/></Scene></X3D>)",
      x3d::codec::Encoding::XML));
  auto &ctx = s->context();
  X3DNode *timer = s->scene().defs.at("T").get();
  X3DNode *fog = s->scene().defs.at("F").get();
  X3DNode *xf = s->scene().defs.at("X").get();
  CHECK(ctx.writeField(timer, "startTime", FieldValue::of(X3DFieldType::SFDouble, 5.0)) ==
        FieldWriteResult::TypeMismatch);
  CHECK(ctx.writeField(timer, "startTime", FieldValue::of(X3DFieldType::SFTime, 5.0)) ==
        FieldWriteResult::Ok);
  CHECK(ctx.postEvent(timer, "set_startTime", FieldValue::of(X3DFieldType::SFDouble, 6.0)) ==
        FieldWriteResult::TypeMismatch);

  std::optional<FieldValue> seen;
  ctx.observe(xf, "translation", [&](const X3DExecutionContext::FieldEvent &e) { seen = e.fieldValue(); });
  CHECK(ctx.writeField(xf, "translation", *parseFieldValue(X3DFieldType::SFVec3f, "1 2 3").value) ==
        FieldWriteResult::Ok);
  REQUIRE(seen);
  CHECK(*seen->get<SFVec3f>() == SFVec3f{1, 2, 3});

  CHECK(ctx.writeField(fog, "fogType", FieldValue::of(X3DFieldType::SFEnum, std::string("EXPONENTIAL"))) ==
        FieldWriteResult::Ok);
  CHECK(ctx.writeField(fog, "fogType", FieldValue::of(X3DFieldType::SFEnum, std::string("FOGGY"))) ==
        FieldWriteResult::TypeMismatch);
  s->tick(0);
  for (const auto &f : fog->fields())
    if (f.x3dName == "fogType") CHECK(*readFieldValue(*fog, f)->get<std::string>() == "EXPONENTIAL");
}
