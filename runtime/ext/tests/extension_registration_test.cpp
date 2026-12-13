#include "x3d/ext.hpp"
#include "x3d/extract.hpp"
#include "AssetDocumentResolvers.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Material.hpp"

#include "doctest/doctest.h"

#include <any>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace x3d::core;
using namespace x3d::runtime;
using x3d::codec::Encoding;
using x3d::codec::noopProtoResolver;
using x3d::codec::parseDocument;
using x3d::nodes::Group;
using x3d::nodes::Material;
using x3d::nodes::X3DNode;
namespace extension = x3d::ext;

class HostMeter final : public X3DNode {
public:
  std::string nodeTypeName() const override { return "HostMeter"; }

  const FieldTable &fields() const override {
    static const FieldTable fields{
        field("label", X3DFieldType::SFString, AccessType::InitializeOnly, &HostMeter::label),
        field("level", X3DFieldType::SFFloat, AccessType::InputOutput, &HostMeter::level),
        field("reading", X3DFieldType::SFFloat, AccessType::OutputOnly, &HostMeter::reading),
        field("payload", X3DFieldType::SFNode, AccessType::InputOutput, &HostMeter::payload),
    };
    return fields;
  }

  SFString label = "default";
  SFFloat level = 0.2f;
  SFFloat reading = 0.1f;
  SFNode payload = std::make_shared<Group>();

private:
  template <class Value>
  static FieldInfo field(const char *name, X3DFieldType type, AccessType access,
                         Value HostMeter::*member) {
    return {name, type, access, "",
            [member](const X3DNode &node) -> std::any {
              return dynamic_cast<const HostMeter &>(node).*member;
            },
            [member](X3DNode &node, const std::any &value) {
              dynamic_cast<HostMeter &>(node).*member = std::any_cast<const Value &>(value);
            }, nullptr, nullptr};
  }
};

constexpr auto meterUrn = "urn:host:test:Meter:1";
constexpr auto nextMeterUrn = "urn:host:test:Meter:2";
constexpr auto meterDeclaration = R"(
  <ExternProtoDeclare name='Meter' url='"urn:host:test:Meter:1"'>
    <field name='level' type='SFFloat' accessType='inputOutput'/>
    <field name='payload' type='SFNode' accessType='inputOutput'/>
    <field name='label' type='SFString' accessType='initializeOnly'/>
    <field name='reading' type='SFFloat' accessType='outputOnly'/>
  </ExternProtoDeclare>)";

extension::ExtensionNodeSpec meterSpec() {
  return {meterUrn, "NativeMeter", [] { return std::make_shared<HostMeter>(); },
          std::vector<std::string>{"level", "payload", "label", "reading"}, std::nullopt};
}

std::string xml(const std::string &body) {
  return "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
}
} // namespace

TEST_CASE("extension registration mirrors selected reflection fields and their defaults") {
  const auto spec = meterSpec();
  auto decl = extension::makeExtensionProto(spec);
  REQUIRE(decl->body.nodes.size() == 1);
  auto body = std::dynamic_pointer_cast<HostMeter>(decl->body.nodes.front());
  REQUIRE(body);
  REQUIRE(body->payload);
  REQUIRE(decl->interface.size() == 4);
  CHECK(decl->interface[0].name == "level");
  CHECK(decl->interface[0].access == AccessType::InputOutput);
  CHECK(decl->interface[0].type == X3DFieldType::SFFloat);
  CHECK(std::any_cast<SFFloat>(decl->interface[0].value) == doctest::Approx(0.2f));
  CHECK(decl->interface[1].name == "payload");
  CHECK(decl->interface[1].type == X3DFieldType::SFNode);
  CHECK_FALSE(decl->interface[1].hasValue());
  CHECK(decl->interface[2].name == "label");
  CHECK(decl->interface[2].access == AccessType::InitializeOnly);
  CHECK(std::any_cast<SFString>(decl->interface[2].value) == "default");
  CHECK(decl->interface[3].name == "reading");
  CHECK(decl->interface[3].access == AccessType::OutputOnly);
  CHECK_FALSE(decl->interface[3].hasValue());

  REQUIRE(decl->body.isConnections.size() == decl->interface.size());
  for (std::size_t i = 0; i < decl->interface.size(); ++i) {
    const auto &connection = decl->body.isConnections[i];
    CHECK(connection.node == body);
    CHECK(connection.nodeField == decl->interface[i].name);
    CHECK(connection.protoField == decl->interface[i].name);
  }

  auto filteredSpec = spec;
  filteredSpec.fields.reset();
  filteredSpec.access = AccessType::InputOutput;
  auto filtered = extension::makeExtensionProto(filteredSpec);
  REQUIRE(filtered->interface.size() == 2);
  CHECK(filtered->interface[0].name == "level");
  CHECK(filtered->interface[1].name == "payload");
}

TEST_CASE("extension registration uses exact URNs and delegates the complete fallback request") {
  extension::ExtensionRegistry registry;
  registry.add(meterSpec());
  CHECK_THROWS_AS(registry.add(meterSpec()), std::invalid_argument);

  auto nextVersion = meterSpec();
  nextVersion.urn = nextMeterUrn;
  nextVersion.name = "NativeMeterV2";
  registry.add(nextVersion);

  const std::vector<std::string> unknownUrls{
      "urn:host:test:Meter", "urn:host:test:Meter:10", "urn:host:test:Meter:1#NativeMeter",
      "meter.x3d#Fallback"};
  const std::string sourceDir = "memory://host/scenes";
  auto fallback = std::make_shared<ProtoDeclaration>();
  int baseCalls = 0;
  auto resolver = extension::install(registry, [&](const auto &urls, const auto &base) {
    ++baseCalls;
    CHECK(urls == unknownUrls);
    CHECK(base == sourceDir);
    return fallback;
  });
  auto first = resolver({meterUrn}, sourceDir);
  REQUIRE(first);
  CHECK(first->name == "NativeMeter");
  auto second = resolver({"local.x3d", nextMeterUrn, meterUrn}, sourceDir);
  REQUIRE(second);
  CHECK(second->name == "NativeMeterV2");
  CHECK(resolver({meterUrn}, sourceDir) == first);
  CHECK(baseCalls == 0);
  CHECK(resolver(unknownUrls, sourceDir) == fallback);
  CHECK(baseCalls == 1);

  auto separate = extension::install(registry, noopProtoResolver)({meterUrn}, sourceDir);
  REQUIRE(separate);
  CHECK(separate != first);
  CHECK(separate->body.nodes.front() != first->body.nodes.front());
}

TEST_CASE("a host EXTERNPROTO expands distinct native instances and routes inputOutput IS") {
  extension::ExtensionRegistry registry;
  registry.add(meterSpec());
  auto doc = parseDocument(xml(std::string(meterDeclaration) + R"(
    <ProtoInstance name='Meter' DEF='First'>
      <fieldValue name='label' value='custom'/>
      <fieldValue name='level' value='0.4'/>
      <fieldValue name='payload'><Group><Shape><Box/></Shape></Group></fieldValue>
    </ProtoInstance>
    <ProtoInstance name='Meter' DEF='Second'/>
    <ProtoDeclare name='Relay'>
      <ProtoInterface><field name='signal' type='SFFloat' accessType='inputOutput' value='0.3'/></ProtoInterface>
      <ProtoBody>
        <ProtoInstance name='Meter'>
          <IS><connect nodeField='level' protoField='signal'/></IS>
        </ProtoInstance>
      </ProtoBody>
    </ProtoDeclare>
    <ProtoInstance name='Relay' DEF='Routed'><fieldValue name='signal' value='0.6'/></ProtoInstance>
    <ScalarInterpolator DEF='Source'/>
    <Shape><Appearance><Material DEF='Destination'/></Appearance><Box/></Shape>
    <ROUTE fromNode='Source' fromField='value_changed' toNode='Routed' toField='set_signal'/>
    <ROUTE fromNode='Routed' fromField='signal_changed' toNode='Destination' toField='set_transparency'/>
  )"), Encoding::XML, "", extension::install(registry, noopProtoResolver));
  REQUIRE(doc.readerWarnings.empty());
  REQUIRE(doc.protoWarnings.empty());

  auto first = std::dynamic_pointer_cast<HostMeter>(doc.scene.resolve("First"));
  auto second = std::dynamic_pointer_cast<HostMeter>(doc.scene.resolve("Second"));
  auto routed = std::dynamic_pointer_cast<HostMeter>(doc.scene.resolve("Routed"));
  REQUIRE(first);
  REQUIRE(second);
  REQUIRE(routed);
  CHECK(first != second);
  CHECK(first->label == "custom");
  CHECK(first->level == doctest::Approx(0.4f));
  const auto payload = std::dynamic_pointer_cast<Group>(first->payload);
  REQUIRE(payload);
  CHECK(payload->getChildren().size() == 1);
  CHECK(second->label == "default");
  CHECK(second->level == doctest::Approx(0.2f));
  CHECK_FALSE(second->payload);
  CHECK(routed->level == doctest::Approx(0.6f));

  auto source = doc.scene.resolve("Source");
  auto destination = std::dynamic_pointer_cast<Material>(doc.scene.resolve("Destination"));
  REQUIRE(source);
  REQUIRE(destination);
  X3DExecutionContext ctx(doc.scene.authorFields);
  ctx.buildSceneGraph(doc.scene);
  const auto routes = buildRoutes(doc.scene, ctx);
  REQUIRE(routes.rejected.empty());
  REQUIRE(routes.routesAdded == 2);
  ctx.postOutputEvent(source.get(), "value_changed", SFFloat{0.75f});
  ctx.tick(1);
  CHECK(routed->level == doctest::Approx(0.75f));
  CHECK(destination->getTransparency() == doctest::Approx(0.75f));
  CHECK(first->level == doctest::Approx(0.4f));
  CHECK(second->level == doctest::Approx(0.2f));
}

TEST_CASE("the host registry decorates Inline and EXTERNPROTO asset boundaries") {
  using extract::AssetKind;
  using extract::AssetResult;
  const std::string child = xml(std::string(meterDeclaration) + R"(
    <ProtoInstance name='Meter' DEF='InlineMeter'>
      <fieldValue name='label' value='inline'/>
    </ProtoInstance>
    <ExternProtoDeclare name='Remote' url='"library.x3d#Remote'/>
    <ProtoInstance name='Remote' DEF='RemoteMeter'/>
  )");
  const std::string library = xml(std::string(meterDeclaration) + R"(
    <ProtoDeclare name='Remote'><ProtoBody>
      <ProtoInstance name='Meter'><fieldValue name='label' value='nested'/></ProtoInstance>
    </ProtoBody></ProtoDeclare>
  )");

  using Fetch = std::pair<std::string, AssetKind>;
  std::vector<Fetch> fetched;
  extract::AssetResolver assets = [&](const std::string &url, AssetKind kind) {
    fetched.emplace_back(url, kind);
    if (url == "memory://host/scenes/child.x3d")
      return AssetResult::makeReady({child.begin(), child.end()});
    if (url == "memory://host/scenes/library.x3d")
      return AssetResult::makeReady({library.begin(), library.end()});
    return AssetResult::makeFailed();
  };

  extension::ExtensionRegistry registry;
  registry.add(meterSpec());
  const auto resolvers = x3d::codec::assetResolversFrom(
      assets, Encoding::Unknown, extension::decorateProtoResolver(std::move(registry)));
  const auto doc = parseDocument(xml(R"(<Inline url='"child.x3d"'/>)"),
      Encoding::XML, "memory://host/scenes", resolvers.proto, resolvers.inlineScene);
  REQUIRE(doc.inlineWarnings.empty());
  REQUIRE(doc.protoWarnings.empty());
  std::map<std::string, SFString> meters;
  x3d::sdk::forEachNode(doc.scene, [&](X3DNode *node) {
    if (auto meter = dynamic_cast<const HostMeter *>(node))
      CHECK(meters.emplace(meter->getDEF(), meter->label).second);
  });
  const std::map<std::string, SFString> expectedMeters{
      {"InlineMeter", "inline"}, {"RemoteMeter", "nested"}};
  CHECK(meters == expectedMeters);
  const std::vector<Fetch> expected{
      {"memory://host/scenes/child.x3d", AssetKind::Inline},
      {"memory://host/scenes/library.x3d", AssetKind::ExternProto}};
  CHECK(fetched == expected);
}
