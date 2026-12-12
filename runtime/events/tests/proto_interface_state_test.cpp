#include "doctest/doctest.h"
// Unconnected PROTO fields retain storage and routable endpoints (§4.4.2.2, §4.4.4.2).

#include "DynamicField.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include <stdexcept>
#include <memory>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {
// Relay: inputOutput SFVec3f value (no is) over a Group body. Source drives it;
// Dest receives the relayed value_changed.
const char *kRelayXml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Relay'><ProtoInterface>
<field name='value' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>
</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<Transform DEF='Source'/>
<ProtoInstance name='Relay' DEF='RelayNode'/>
<Transform DEF='Dest'/>
<ROUTE fromNode='Source' fromField='translation_changed' toNode='RelayNode' toField='set_value'/>
<ROUTE fromNode='RelayNode' fromField='value_changed' toNode='Dest' toField='set_translation'/>
</Scene></X3D>)";

TEST_CASE("proto interface state: unmapped inputoutput relays") {
  auto doc = x3d::codec::parseDocument(kRelayXml, x3d::codec::Encoding::XML);
  Scene &scene = doc.scene;

  auto source = std::dynamic_pointer_cast<Transform>(scene.resolve("Source"));
  auto relay = scene.resolve("RelayNode");
  auto dest = std::dynamic_pointer_cast<Transform>(scene.resolve("Dest"));
  CHECK_MESSAGE((source && relay && dest), ("Relay scene expanded its three nodes"));
  if (!(source && relay && dest)) return;

  X3DExecutionContext ctx(doc.scene.authorFields);
  BridgeResult res = buildRoutes(scene, ctx);
  CHECK_MESSAGE((res.rejected.empty()), ("no route rejected (both interfaces resolve)"));
  CHECK_MESSAGE((res.routesAdded == 2), ("two routes wired through the interface field"));

  ctx.buildSceneGraph(scene);
  ctx.postEvent(source.get(), "translation", std::any(SFVec3f{1, 2, 3}));
  ctx.tick(0.0);

  auto stored = doc.scene.authorFields->getValue(*relay, "value");
  const SFVec3f v = stored.has_value() ? std::any_cast<SFVec3f>(stored)
                                       : SFVec3f{-1, -1, -1};
  CHECK_MESSAGE((v.x == 1.f && v.y == 2.f && v.z == 3.f), ("route in set the unconnected interface field"));
  const SFVec3f out = dest->getTranslation();
  CHECK_MESSAGE((out.x == 1.f && out.y == 2.f && out.z == 3.f), ("route out relayed the changed event to Dest"));
}

TEST_CASE("proto interface state: unconnected keeps default") {
  auto doc = x3d::codec::parseDocument(kRelayXml, x3d::codec::Encoding::XML);
  Scene &scene = doc.scene;
  auto relay = scene.resolve("RelayNode");
  CHECK_MESSAGE((relay != nullptr), ("Relay primary expanded"));
  if (!relay) return;

  // A fieldValue override replaces the interface default.
  auto stored = doc.scene.authorFields->getValue(*relay, "value");
  const SFVec3f v = stored.has_value() ? std::any_cast<SFVec3f>(stored)
                                       : SFVec3f{-1, -1, -1};
  CHECK_MESSAGE((v.x == 0.f && v.y == 0.f && v.z == 0.f), ("unconnected field keeps its interface default 0 0 0"));

  // A matched fieldValue override is the field's initial value.
  const std::string xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Relay'><ProtoInterface>
<field name='value' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>
</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<ProtoInstance name='Relay' DEF='R'><fieldValue name='value' value='4 5 6'/></ProtoInstance>
</Scene></X3D>)";
  auto doc2 = x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML);
  auto r2 = doc2.scene.resolve("R");
  CHECK_MESSAGE((r2 != nullptr), ("override Relay primary expanded"));
  if (!r2) return;
  auto s2 = doc2.scene.authorFields->getValue(*r2, "value");
  const SFVec3f v2 = s2.has_value() ? std::any_cast<SFVec3f>(s2)
                                    : SFVec3f{-1, -1, -1};
  CHECK_MESSAGE((v2.x == 4.f && v2.y == 5.f && v2.z == 6.f), ("fieldValue override seeds the unconnected field"));
}

// An is-connected field must still route through its body clone, not the new
// independent-storage fallback.
const char *kMappedXml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Mapped'><ProtoInterface>
<field name='value' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>
</ProtoInterface><ProtoBody><Transform><IS>
<connect nodeField='translation' protoField='value'/>
</IS></Transform></ProtoBody></ProtoDeclare>
<Transform DEF='Source'/>
<ProtoInstance name='Mapped' DEF='M'/>
<Transform DEF='Dest'/>
<ROUTE fromNode='Source' fromField='translation_changed' toNode='M' toField='set_value'/>
<ROUTE fromNode='M' fromField='value_changed' toNode='Dest' toField='set_translation'/>
</Scene></X3D>)";

TEST_CASE("proto interface state: is connected unchanged") {
  auto doc = x3d::codec::parseDocument(kMappedXml, x3d::codec::Encoding::XML);
  Scene &scene = doc.scene;
  auto source = std::dynamic_pointer_cast<Transform>(scene.resolve("Source"));
  auto mapped = std::dynamic_pointer_cast<Transform>(scene.resolve("M"));
  auto dest = std::dynamic_pointer_cast<Transform>(scene.resolve("Dest"));
  CHECK_MESSAGE((source && mapped && dest), ("Mapped scene expanded"));
  if (!(source && mapped && dest)) return;

  X3DExecutionContext ctx(doc.scene.authorFields);
  BridgeResult res = buildRoutes(scene, ctx);
  CHECK_MESSAGE((res.rejected.empty()), ("mapped: routes resolve through the IS redirect"));
  CHECK_MESSAGE((res.routesAdded == 2), ("mapped: two routes wired"));

  ctx.postEvent(source.get(), "translation", std::any(SFVec3f{7, 8, 9}));
  ctx.tick(0.0);
  const SFVec3f out = dest->getTranslation();
  CHECK_MESSAGE((out.x == 7.f && out.y == 8.f && out.z == 9.f), ("IS-connected field still relays through its body clone"));
  // The is-mapped field forwards onto the primary Transform.translation, not an
  // independent store entry.
  const SFVec3f body = mapped->getTranslation();
  CHECK_MESSAGE((body.x == 7.f && body.y == 8.f && body.z == 9.f), ("IS-connected value lands on the body field"));
}
// Risk: independent-storage registration must not overwrite or duplicate an
// unrelated instance's entry. Two sibling nested instances of the same
// prototype (distinct primaries), plus the enclosing Outer's own unconnected
// field, must each keep independent storage; a second Outer must be isolated.
const char *kNestedXml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Inner'><ProtoInterface>
<field name='shift' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>
</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='top' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>
</ProtoInterface><ProtoBody><Group>
<ProtoInstance name='Inner' DEF='A'/><Transform DEF='Ord'/>
<ProtoInstance name='Inner' DEF='B'/>
<ROUTE fromNode='A' fromField='shift_changed' toNode='Ord' toField='set_translation'/>
<ROUTE fromNode='Ord' fromField='translation_changed' toNode='B' toField='set_shift'/>
</Group></ProtoBody></ProtoDeclare>
<Transform DEF='Driver'/><Transform DEF='External'/>
<ProtoInstance name='Outer' DEF='O1'/><ProtoInstance name='Outer' DEF='O2'/>
<ROUTE fromNode='Driver' fromField='translation_changed' toNode='O1' toField='set_top'/>
<ROUTE fromNode='O1' fromField='top_changed' toNode='External' toField='set_translation'/>
</Scene></X3D>)";

SFVec3f storedVec3(const X3DNode &n, const std::string &name,
                   const DynamicFieldStore &store) {
  auto v = store.getValue(n, name);
  return v.has_value() ? std::any_cast<SFVec3f>(v) : SFVec3f{-1, -1, -1};
}

TEST_CASE("proto interface state: nested siblings do not overwrite") {
  auto doc = x3d::codec::parseDocument(kNestedXml, x3d::codec::Encoding::XML);
  Scene &scene = doc.scene;
  auto o1 = std::dynamic_pointer_cast<Group>(scene.resolve("O1"));
  auto o2 = std::dynamic_pointer_cast<Group>(scene.resolve("O2"));
  auto driver = std::dynamic_pointer_cast<Transform>(scene.resolve("Driver"));
  auto external = std::dynamic_pointer_cast<Transform>(scene.resolve("External"));
  CHECK_MESSAGE((o1 && o2 && driver && external), ("nested: nodes expanded"));
  if (!(o1 && o2 && driver && external) || o1->getChildren().size() != 3 ||
      o2->getChildren().size() != 3) {
    CHECK_MESSAGE((false), ("nested: each Outer has three ordered children"));
    return;
  }
  auto a1 = std::dynamic_pointer_cast<Group>(o1->getChildren()[0]);
  auto b1 = std::dynamic_pointer_cast<Group>(o1->getChildren()[2]);
  auto a2 = std::dynamic_pointer_cast<Group>(o2->getChildren()[0]);
  auto b2 = std::dynamic_pointer_cast<Group>(o2->getChildren()[2]);
  CHECK_MESSAGE((a1 && b1 && a2 && b2 && a1 != b1 && a1 != a2 && a2 != b2), ("nested: four distinct Inner primaries"));
  if (!(a1 && b1 && a2 && b2)) return;

  // Every unconnected interface field exists on its own instance.
  CHECK_MESSAGE((storedVec3(*a1, "shift", *doc.scene.authorFields).x == 0.f &&
            storedVec3(*b1, "shift", *doc.scene.authorFields).x == 0.f), ("nested: sibling Inner primaries each own an independent 'shift'"));
  CHECK_MESSAGE((storedVec3(*a2, "shift", *doc.scene.authorFields).x == 0.f &&
            storedVec3(*b2, "shift", *doc.scene.authorFields).x == 0.f),
        "nested: second Outer's Inner primaries own independent 'shift'");
  CHECK_MESSAGE((storedVec3(*o1, "top", *doc.scene.authorFields).x == 0.f &&
            storedVec3(*o2, "top", *doc.scene.authorFields).x == 0.f), ("nested: each Outer primary owns its own 'top' (no clobber)"));

  X3DExecutionContext ctx(doc.scene.authorFields);
  BridgeResult res = buildRoutes(scene, ctx);
  CHECK_MESSAGE((res.rejected.empty()), ("nested: all routes resolve"));
  CHECK(res.routesAdded == 6); // Two scene routes and two body routes per Outer clone.

  ctx.buildSceneGraph(scene);
  ctx.postEvent(driver.get(), "translation", std::any(SFVec3f{9, 0, 0}));
  ctx.tick(0.0);
  CHECK_MESSAGE((storedVec3(*o1, "top", *doc.scene.authorFields).x == 9.f), ("nested: O1.top received the route"));
  CHECK_MESSAGE((storedVec3(*o2, "top", *doc.scene.authorFields).x == 0.f),
        "nested: O2.top untouched (isolated)");
  CHECK_MESSAGE((external->getTranslation().x == 9.f), ("nested: O1.top_changed relayed the changed event out"));

  REQUIRE(ctx.postEvent(a1.get(), "set_shift", SFVec3f{3, 0, 0}) == FieldWriteResult::Ok);
  ctx.tick(1.0);
  CHECK(storedVec3(*b1, "shift", *doc.scene.authorFields).x == 3.0f);
  CHECK(storedVec3(*a2, "shift", *doc.scene.authorFields).x == 0.0f);
  CHECK(storedVec3(*b2, "shift", *doc.scene.authorFields).x == 0.0f);
}
// Risk: an Outer whose primary is a nested instance's primary (shared pointer)
// must have both interfaces' independent fields present on the single node —
// the outer registration must not drop the inner's entry.
const char *kSharedPrimaryXml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Inner'><ProtoInterface>
<field name='inner' type='SFVec3f' accessType='inputOutput' value='1 1 1'/>
</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='outer' type='SFVec3f' accessType='inputOutput' value='2 2 2'/>
</ProtoInterface><ProtoBody><ProtoInstance name='Inner' DEF='A'/></ProtoBody></ProtoDeclare>
<ProtoInstance name='Outer' DEF='O'/>
</Scene></X3D>)";

TEST_CASE("proto interface state: shared primary keeps both") {
  auto doc = x3d::codec::parseDocument(kSharedPrimaryXml,
                                       x3d::codec::Encoding::XML);
  auto primary = doc.scene.resolve("O");
  CHECK_MESSAGE((primary != nullptr), ("shared: Outer primary expanded"));
  if (!primary) return;
  CHECK_MESSAGE((storedVec3(*primary, "inner", *doc.scene.authorFields).x == 1.f &&
            storedVec3(*primary, "inner", *doc.scene.authorFields).y == 1.f), ("shared: nested Inner's independent field survives on the shared node"));
  CHECK_MESSAGE((storedVec3(*primary, "outer", *doc.scene.authorFields).x == 2.f &&
            storedVec3(*primary, "outer", *doc.scene.authorFields).y == 2.f),
        "shared: Outer's own independent field present on the same node");
}

TEST_CASE("same-named nested prototype interfaces keep independent ROUTE endpoints") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='InnerRelay'><ProtoInterface>
      <field name='value' type='SFVec3f' accessType='inputOutput' value='1 0 0'/>
    </ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
    <ProtoDeclare name='OuterRelay'><ProtoInterface>
      <field name='value' type='SFVec3f' accessType='inputOutput' value='2 0 0'/>
      <field name='innerInput' type='SFVec3f' accessType='inputOnly'/>
    </ProtoInterface><ProtoBody>
      <ProtoInstance name='InnerRelay' DEF='Inner'/>
      <Transform DEF='InternalSource'><IS>
        <connect nodeField='set_translation' protoField='innerInput'/>
      </IS></Transform>
      <Transform DEF='InternalSink'/>
      <ROUTE fromNode='InternalSource' fromField='translation_changed' toNode='Inner' toField='set_value'/>
      <ROUTE fromNode='Inner' fromField='value_changed' toNode='InternalSink' toField='set_translation'/>
    </ProtoBody></ProtoDeclare>
    <ProtoInstance name='OuterRelay' DEF='Outer'/>
    <Transform DEF='ExternalSink'/>
    <ROUTE fromNode='Outer' fromField='value_changed' toNode='ExternalSink' toField='set_translation'/>
  </Scene></X3D>)");
  REQUIRE(doc.protoWarnings.empty());
  auto outer = doc.scene.resolve("Outer");
  auto external = std::dynamic_pointer_cast<Transform>(doc.scene.resolve("ExternalSink"));
  REQUIRE(outer);
  REQUIRE(external);
  REQUIRE(doc.scene.protoPeerNodes.size() == 2);
  auto internal = std::dynamic_pointer_cast<Transform>(doc.scene.protoPeerNodes.back());
  REQUIRE(internal);

  X3DExecutionContext ctx(doc.scene.authorFields);
  ctx.buildSceneGraph(doc.scene);
  REQUIRE(ctx.buildFrom(doc.scene).routesAdded == 3);
  REQUIRE(ctx.postEvent(outer.get(), "set_value", SFVec3f{4, 0, 0}) == FieldWriteResult::Ok);
  ctx.tick(1.0);
  CHECK(external->getTranslation().x == 4.0f);
  CHECK(internal->getTranslation().x == 0.0f);

  REQUIRE(ctx.postEvent(outer.get(), "innerInput", SFVec3f{7, 0, 0}) == FieldWriteResult::Ok);
  ctx.tick(2.0);
  CHECK(internal->getTranslation().x == 7.0f);
  CHECK(external->getTranslation().x == 4.0f);
}

// EXTERNPROTO: an instance whose declaration comes from the resolver still
// registers its unconnected interface fields and routes through them.
TEST_CASE("proto interface state: externproto unconnected field") {
  auto decl = std::make_shared<ProtoDeclaration>();
  decl->name = "ExtRelay";
  ProtoField pf;
  pf.name = "value";
  pf.type = X3DFieldType::SFVec3f;
  pf.access = AccessType::InputOutput;
  pf.value = std::any(SFVec3f{0, 0, 0});
  decl->interface.push_back(pf);
  auto body = createX3DNode("Group");
  decl->body.nodes.push_back(body);

  const char *xml = R"(<X3D version='4.0'><Scene>
<ExternProtoDeclare name='ExtRelay' url='relay.x3d'><field name='value' type='SFVec3f' accessType='inputOutput'/></ExternProtoDeclare>
<Transform DEF='Source'/><ProtoInstance name='ExtRelay' DEF='E'/><Transform DEF='Dest'/>
<ROUTE fromNode='Source' fromField='translation_changed' toNode='E' toField='set_value'/>
<ROUTE fromNode='E' fromField='value_changed' toNode='Dest' toField='set_translation'/>
</Scene></X3D>)";
  auto doc = x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML);
  Scene &scene = doc.scene;
  auto resolver = [&](const std::vector<std::string> &, const std::string &) {
    return decl;
  };
  std::vector<ProtoWarning> w;
  expandScene(scene, resolver, "", w);
  auto source = std::dynamic_pointer_cast<Transform>(scene.resolve("Source"));
  auto e = scene.resolve("E");
  auto dest = std::dynamic_pointer_cast<Transform>(scene.resolve("Dest"));
  CHECK_MESSAGE((source && e && dest), ("extern: nodes expanded"));
  if (!(source && e && dest)) return;
  CHECK_MESSAGE((storedVec3(*e, "value", *doc.scene.authorFields).x == 0.f), ("extern: unconnected interface field registered with its default"));

  X3DExecutionContext ctx(doc.scene.authorFields);
  BridgeResult res = buildRoutes(scene, ctx);
  CHECK_MESSAGE((res.rejected.empty()), ("extern: routes resolve through the EXTERN interface"));
  CHECK_MESSAGE((res.routesAdded == 2), ("extern: two routes wired"));
  ctx.postEvent(source.get(), "translation", std::any(SFVec3f{3, 6, 9}));
  ctx.tick(0.0);
  CHECK_MESSAGE((storedVec3(*e, "value", *doc.scene.authorFields).x == 3.f), ("extern: route in set the field"));
  CHECK_MESSAGE((dest->getTranslation().x == 3.f && dest->getTranslation().z == 9.f),
        "extern: changed event relayed out");
}

} // namespace


TEST_CASE("unconnected PROTO MFNode interface relays node identity and empty values") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Relay'><ProtoInterface>
<field name='value' type='MFNode' accessType='inputOutput'/>
</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<Group DEF='Source'/><ProtoInstance name='Relay' DEF='RelayNode'/><Group DEF='Dest'/>
<ROUTE fromNode='Source' fromField='children_changed' toNode='RelayNode' toField='set_value'/>
<ROUTE fromNode='RelayNode' fromField='value_changed' toNode='Dest' toField='set_children'/>
</Scene></X3D>)", x3d::codec::Encoding::XML);
  auto source = std::dynamic_pointer_cast<Group>(doc.scene.resolve("Source"));
  auto relay = doc.scene.resolve("RelayNode");
  auto dest = std::dynamic_pointer_cast<Group>(doc.scene.resolve("Dest"));
  REQUIRE(source); REQUIRE(relay); REQUIRE(dest);
  X3DExecutionContext ctx(doc.scene.authorFields);
  auto routes = buildRoutes(doc.scene, ctx);
  REQUIRE(routes.routesAdded == 2);
  REQUIRE(routes.rejected.empty());
  ctx.buildSceneGraph(doc.scene);
  const std::vector<std::shared_ptr<X3DNode>> nodes{std::make_shared<Transform>()};
  ctx.postEvent(source.get(), "children", std::any(nodes));
  ctx.tick(0.0);
  CHECK(dest->getChildren() == nodes);
  CHECK(std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(
      doc.scene.authorFields->getValue(*relay, "value")) == nodes);
  ctx.postEvent(source.get(), "children", std::any(std::vector<std::shared_ptr<X3DNode>>{}));
  ctx.tick(1.0);
  CHECK(dest->getChildren().empty());
}

TEST_CASE("unconnected PROTO SFNode interface relays node identity and NULL") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Relay'><ProtoInterface>
<field name='value' type='SFNode' accessType='inputOutput'/>
</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<Shape DEF='Source'/><ProtoInstance name='Relay' DEF='RelayNode'/><Shape DEF='Dest'/>
<ROUTE fromNode='Source' fromField='geometry_changed' toNode='RelayNode' toField='set_value'/>
<ROUTE fromNode='RelayNode' fromField='value_changed' toNode='Dest' toField='set_geometry'/>
</Scene></X3D>)", x3d::codec::Encoding::XML);
  auto source = doc.scene.resolve("Source");
  auto relay = doc.scene.resolve("RelayNode");
  auto dest = doc.scene.resolve("Dest");
  REQUIRE(source); REQUIRE(relay); REQUIRE(dest);
  X3DExecutionContext ctx(doc.scene.authorFields);
  auto routes = buildRoutes(doc.scene, ctx);
  REQUIRE(routes.routesAdded == 2);
  REQUIRE(routes.rejected.empty());
  const std::shared_ptr<X3DNode> geometry = x3d::nodes::X3DNodeFactory::create("Box");
  REQUIRE(geometry);
  ctx.postEvent(source.get(), "geometry", std::any(geometry));
  ctx.tick(0.0);
  CHECK(std::any_cast<std::shared_ptr<X3DNode>>(
      doc.scene.authorFields->getValue(*relay, "value")) == geometry);
  CHECK(std::any_cast<std::shared_ptr<X3DNode>>(
      findField(*dest, "geometry")->get(*dest)) == geometry);
  ctx.postEvent(source.get(), "geometry", std::any(std::shared_ptr<X3DNode>{}));
  ctx.tick(1.0);
  CHECK_FALSE(std::any_cast<std::shared_ptr<X3DNode>>(
      findField(*dest, "geometry")->get(*dest)));
}

TEST_CASE("unconnected PROTO node defaults are private but caller overrides retain sharing") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Holder'><ProtoInterface>
<field name='single' type='SFNode' accessType='initializeOnly'><Transform DEF='N' translation='1 2 3'/></field>
<field name='many' type='MFNode' accessType='inputOutput'><Transform USE='N'/></field>
</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<Transform DEF='Caller'/>
<ProtoInstance name='Holder' DEF='A'/><ProtoInstance name='Holder' DEF='B'/>
<ProtoInstance name='Holder' DEF='C'><fieldValue name='single'><Transform USE='Caller'/></fieldValue><fieldValue name='many'/></ProtoInstance>
<ProtoInstance name='Holder' DEF='D'><fieldValue name='single'/><fieldValue name='many'><Transform USE='Caller'/></fieldValue></ProtoInstance>
</Scene></X3D>)", x3d::codec::Encoding::XML);
  auto sf = [&](const char *def) {
    auto node = doc.scene.resolve(def);
    REQUIRE(node);
    auto value = doc.scene.authorFields->getValue(*node, "single");
    REQUIRE(value.type() == typeid(std::shared_ptr<X3DNode>));
    return std::any_cast<std::shared_ptr<X3DNode>>(value);
  };
  auto mf = [&](const char *def) {
    auto node = doc.scene.resolve(def);
    REQUIRE(node);
    auto value = doc.scene.authorFields->getValue(*node, "many");
    REQUIRE(value.type() == typeid(std::vector<std::shared_ptr<X3DNode>>));
    return std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(value);
  };
  auto a = sf("A"), b = sf("B");
  REQUIRE(a); REQUIRE(b);
  CHECK(a != b);
  CHECK(a != doc.scene.findProto("Holder")->interface[0].nodeDefault[0]);
  REQUIRE(mf("A").size() == 1);
  REQUIRE(mf("B").size() == 1);
  CHECK(mf("A")[0] == a);
  CHECK(mf("B")[0] == b);
  CHECK(sf("C") == doc.scene.resolve("Caller"));
  CHECK(mf("C").empty());
  CHECK_FALSE(sf("D"));
  REQUIRE(mf("D").size() == 1);
  CHECK(mf("D")[0] == doc.scene.resolve("Caller"));
}

namespace {
const char *kLinkXml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Link'><ProtoInterface>
<field accessType='inputOutput' name='rot' type='SFRotation' value='0 0 1 0'/>
<field accessType='inputOutput' name='len' type='SFFloat' value='1'/>
</ProtoInterface><ProtoBody>
<Group><Transform DEF='LinkXf'><IS><connect nodeField='rotation' protoField='rot'/></IS></Transform></Group>
</ProtoBody></ProtoDeclare>
<ProtoInstance name='Link' DEF='J1'/>
</Scene></X3D>)";
} // namespace

// A host reaches an IS-connected interface field as a ROUTE does: at its body field.
TEST_CASE("proto interface state: host access to an IS-connected interface field") {
  auto doc = x3d::codec::parseDocument(kLinkXml, x3d::codec::Encoding::XML);
  Scene &scene = doc.scene;
  X3DExecutionContext ctx(doc.scene.authorFields);
  REQUIRE(ctx.buildFrom(scene).rejected.empty());
  ctx.buildSceneGraph(scene);
  X3DNode *j1 = scene.resolve("J1").get();
  REQUIRE(j1);
  const auto iface = ctx.protoInterfaceField(j1, "rot");
  REQUIRE(iface);
  REQUIRE(iface->targets.size() == 1);
  auto *body = dynamic_cast<Transform *>(iface->targets.front().node);
  REQUIRE(body);
  CHECK(iface->targets.front().field == "rotation");
  CHECK(body != j1);

  CHECK(ctx.fieldType(j1, "rot") == X3DFieldType::SFRotation);
  CHECK(ctx.fieldType(j1, "set_rot") == X3DFieldType::SFRotation);
  CHECK(ctx.fieldType(j1, "rot_changed") == X3DFieldType::SFRotation);
  CHECK(ctx.fieldType(j1, "len") == X3DFieldType::SFFloat);

  int heard = 0;
  ctx.observe(j1, "rot_changed", [&](const auto &) { ++heard; });

  CHECK(ctx.writeField(j1, "rot", std::any(SFRotation{0, 0, 1, 0.5f})) == FieldWriteResult::Ok);
  CHECK(body->getRotation().angle == 0.5f);
  CHECK(heard == 1);
  CHECK(ctx.writeField(j1, "rot", std::any(1.0f)) == FieldWriteResult::TypeMismatch);
  CHECK(ctx.writeField(j1, "len", std::any(2.0f)) == FieldWriteResult::Ok);

  CHECK(ctx.postEvent(j1, "set_rot", std::any(SFRotation{0, 0, 1, 0.25f})) ==
        FieldWriteResult::Ok);
  CHECK(ctx.postEvent(j1, "rot", std::any(1.0f)) == FieldWriteResult::TypeMismatch);
  CHECK_NOTHROW(ctx.tick(1.0));
  CHECK(body->getRotation().angle == 0.25f);
  CHECK(heard == 2);

  std::vector<X3DExecutionContext::IngressOutcome> outcomes;
  ctx.tick(2.0, nullptr, {{{j1, "rot"}, std::any(SFRotation{0, 0, 1, 0.75f})}}, &outcomes);
  REQUIRE(outcomes.size() == 1);
  CHECK(outcomes.front() == X3DExecutionContext::IngressOutcome::Applied);
  CHECK(body->getRotation().angle == 0.75f);
  CHECK(heard == 3);
  CHECK_THROWS_AS(ctx.tick(3.0, nullptr, {{{j1, "rot"}, std::any(1.0f)}}, nullptr),
                  std::invalid_argument);
}
