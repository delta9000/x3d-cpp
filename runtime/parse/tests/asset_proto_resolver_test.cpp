// asset_proto_resolver_test.cpp — EXTERNPROTO resolution over the AssetResolver
// seam (protoResolverFrom). A fake in-memory AssetResolver serves an .x3d
// document with two ProtoDeclares; the adapter must fetch, parse, and return the
// matching declaration (by '#fragment' when present, else the first), honoring
// the Pending/Failed parse-time contract and the url-list order.
#include "AssetProtoResolver.hpp"
#include "SchemeRouter.hpp"
#include "Validate.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Transform.hpp"

#include "doctest/doctest.h"
#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::codec;
using x3d::runtime::extract::AssetKind;
using x3d::runtime::extract::AssetResolver;
using x3d::runtime::extract::AssetResult;

static const char *kDoc =
    "<X3D version='4.0'><Scene>"
    "<ProtoDeclare name='Alpha'><ProtoBody><Box/></ProtoBody></ProtoDeclare>"
    "<ProtoDeclare name='Beta'><ProtoBody><Sphere/></ProtoBody></ProtoDeclare>"
    "</Scene></X3D>";

// In-memory backend: `docs` maps url -> body; urls in `pending` answer Pending;
// everything else is Failed. Records the urls it was asked for, in order.
static AssetResolver inMemory(const std::map<std::string, std::string> &docs,
                              const std::vector<std::string> &pending,
                              std::vector<std::string> *calls) {
  return [docs, pending, calls](const std::string &url,
                                AssetKind) -> AssetResult {
    if (calls)
      calls->push_back(url);
    for (const auto &u : pending)
      if (u == url)
        return AssetResult::makePending();
    const auto it = docs.find(url);
    if (it == docs.end())
      return AssetResult::makeFailed();
    const std::string &b = it->second;
    return AssetResult::makeReady(
        std::vector<std::uint8_t>(b.begin(), b.end()));
  };
}

TEST_CASE("asset proto resolver: duplicate names in a loaded library reach validation") {
  const std::string base = "memory://project";
  const auto resolver = protoResolverFrom(inMemory({{base + "/library.x3d",
      R"(<X3D profile='Full' version='4.0'><Scene>
        <ProtoDeclare name='Candidate'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
        <ProtoDeclare name='Candidate'><ProtoBody><Transform/></ProtoBody></ProtoDeclare>
      </Scene></X3D>)"}}, {}, nullptr));
  const auto doc = parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='External' url='"library.x3d#Candidate"'/>
    <ProtoInstance DEF='Selected' name='External'/>
  </Scene></X3D>)", Encoding::XML, base, resolver);
  const auto selected = doc.scene.resolve("Selected");
  REQUIRE(selected);
  CHECK(selected->nodeTypeName() == "Transform");
  const auto report = x3d::runtime::validate(doc);
  CHECK(std::ranges::count_if(report.diagnostics, [&](const auto &diagnostic) {
    return diagnostic.category == x3d::runtime::DiagnosticCategory::Proto &&
           diagnostic.severity == x3d::runtime::DiagnosticSeverity::Error &&
           diagnostic.message.find(base + "/library.x3d") != std::string::npos &&
           diagnostic.message.find("duplicate prototype declaration") != std::string::npos;
  }) == 1);
}

TEST_CASE("asset proto resolver: nested EXTERNPROTO checks its own document capabilities") {
  const std::string base = "memory://project";
  const std::string library = base + "/library/";
  const std::string source = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='Wrapper' url='"library/wrapper.x3d#Outer"'/>
    <ProtoInstance name='Wrapper' DEF='Instance'/>
  </Scene></X3D>)";
  const std::map<std::string, std::string> documents{
      {library + "wrapper.x3d", R"(<X3D profile='Interchange' version='4.0'>
        <head><component name='Networking' level='3'/><component name='Navigation' level='2'/></head>
        <Scene><ProtoDeclare name='Outer'><ProtoBody>
          <ExternProtoDeclare name='Model' url='"extra.x3d#Item" "high.x3d#Item" "pending.x3d#Item" "fit.x3d#Item"'/>
          <Transform><ProtoInstance name='Model'/></Transform>
        </ProtoBody></ProtoDeclare></Scene></X3D>)"},
      {library + "extra.x3d", R"(<X3D profile='Interchange' version='4.0'>
        <head><component name='Scripting' level='1'/></head>
        <Scene><ProtoDeclare name='Item'><ProtoBody><Shape><Sphere/></Shape></ProtoBody></ProtoDeclare></Scene>
        </X3D>)"},
      {library + "high.x3d", R"(<X3D profile='Interchange' version='4.0'>
        <head><component name='Navigation' level='3'/></head>
        <Scene><ProtoDeclare name='Item'><ProtoBody><Shape><Cylinder/></Shape></ProtoBody></ProtoDeclare></Scene>
        </X3D>)"},
      {library + "fit.x3d", R"(<X3D profile='Interchange' version='4.0'>
        <head><component name='Navigation' level='2'/></head>
        <Scene><ProtoDeclare name='Item'><ProtoBody><Shape><Box/></Shape></ProtoBody></ProtoDeclare></Scene>
        </X3D>)"}};
  const std::vector<std::string> beforePending{
      library + "wrapper.x3d", library + "extra.x3d", library + "high.x3d", library + "pending.x3d"};
  std::vector<std::string> calls;
  auto loaders = assetResolversFrom(inMemory(documents, {library + "pending.x3d"}, &calls));
  auto result = loadDocument(source, Encoding::XML, base, loaders.proto, loaders.inlineScene);
  CHECK(result.status == LoadResult::Status::Pending);
  CHECK(calls == beforePending);
  CHECK(result.document.scene.pendingExternProtos ==
        std::vector<std::string>{library + "pending.x3d"});

  calls.clear();
  loaders = assetResolversFrom(inMemory(documents, {}, &calls));
  result = loadDocument(source, Encoding::XML, base, loaders.proto, loaders.inlineScene);
  REQUIRE(result.ok());
  auto expected = beforePending;
  expected.push_back(library + "fit.x3d");
  CHECK(calls == expected);
  const auto &warnings = result.document.protoWarnings;
  REQUIRE(warnings.size() == 2);
  for (const auto &warning : warnings) {
    CHECK(warning.resource.reason == x3d::runtime::extract::ResourceDiagnostic::Reason::CapabilityMismatch);
    CHECK(warning.resource.sourceUrl == base + "/library");
    CHECK(warning.resource.nodeType == "ExternProtoDeclare");
    CHECK(warning.resource.nodeDEF == "Model");
    CHECK(warning.resource.field == "url");
  }
  CHECK(warnings[0].resource.url == "extra.x3d#Item");
  CHECK(warnings[1].resource.url == "high.x3d#Item");
  const auto instance = result.document.scene.resolve("Instance");
  const auto *transform = dynamic_cast<const x3d::nodes::Transform *>(instance.get());
  REQUIRE(transform);
  REQUIRE(transform->getChildren().size() == 1);
  const auto *shape = dynamic_cast<const x3d::nodes::Shape *>(transform->getChildren().front().get());
  REQUIRE(shape);
  REQUIRE(shape->getGeometry());
  CHECK(shape->getGeometry()->nodeTypeName() == "Box");
  const auto report = x3d::runtime::validate(result.document);
  const auto errors = std::count_if(report.diagnostics.begin(), report.diagnostics.end(),
      [](const auto &diagnostic) {
        return diagnostic.category == x3d::runtime::DiagnosticCategory::ProfileExceeded &&
               diagnostic.severity == x3d::runtime::DiagnosticSeverity::Error &&
               diagnostic.resource &&
               diagnostic.resource->nodeDEF == "Model";
      });
  CHECK(errors == 2);
}

TEST_CASE("asset proto resolver: EXTERNPROTO reports missing fields and wrong field types") {
  const std::string base = "memory://project";
  const std::map<std::string, std::string> documents{{base + "/library.x3d", R"(
    <X3D profile='Interchange' version='4.0'><Scene>
      <ProtoDeclare name='Item'><ProtoInterface>
        <field name='offset' accessType='inputOutput' type='SFVec3f' value='1 2 3'/>
        <field name='extra' accessType='initializeOnly' type='SFBool' value='true'/>
      </ProtoInterface><ProtoBody>
        <Transform><IS><connect nodeField='translation' protoField='offset'/></IS></Transform>
      </ProtoBody></ProtoDeclare>
    </Scene></X3D>)"}};
  const auto loaders = assetResolversFrom(inMemory(documents, {}, nullptr));
  const std::string source = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Networking' level='3'/></head><Scene>
      <ExternProtoDeclare name='Valid' url='"library.x3d#Item"'>
        <field name='offset' accessType='inputOutput' type='SFVec3f'/>
      </ExternProtoDeclare>
      <ExternProtoDeclare name='Invalid' url='"library.x3d#Item"'>
        <field name='missing' accessType='inputOutput' type='SFFloat'/>
        <field name='offset' accessType='inputOutput' type='SFString'/>
      </ExternProtoDeclare>
      <ProtoInstance name='Valid' DEF='Good'><fieldValue name='offset' value='4 5 6'/></ProtoInstance>
      <ProtoInstance name='Invalid' DEF='Bad'/>
    </Scene></X3D>)";
  const auto doc = parseDocument(source, Encoding::XML, base, loaders.proto, loaders.inlineScene);
  const auto good = doc.scene.resolve("Good");
  const auto *transform = dynamic_cast<const x3d::nodes::Transform *>(good.get());
  REQUIRE(transform);
  CHECK(transform->getTranslation() == x3d::core::SFVec3f{4, 5, 6});
  REQUIRE(doc.protoWarnings.size() == 2);
  CHECK(doc.protoWarnings[0].instanceName == "Invalid");
  CHECK(doc.protoWarnings[0].detail.find("'missing'") != std::string::npos);
  CHECK(doc.protoWarnings[1].instanceName == "Invalid");
  CHECK(doc.protoWarnings[1].detail.find("'offset'") != std::string::npos);
  CHECK(doc.protoWarnings[1].detail.find("SFString") != std::string::npos);
  CHECK(doc.protoWarnings[1].detail.find("SFVec3f") != std::string::npos);
  const auto report = x3d::runtime::validate(doc);
  std::vector<std::string> messages;
  for (const auto &d : report.diagnostics)
    if (d.category == x3d::runtime::DiagnosticCategory::Proto &&
        d.severity == x3d::runtime::DiagnosticSeverity::Error)
      messages.push_back(d.message);
  CHECK(messages.size() == 2);
}

TEST_CASE("asset proto resolver: pending EXTERNPROTO exposes authored and typed initial values") {
  const std::string base = "memory://project";
  const auto loaders = assetResolversFrom(inMemory({}, {base + "/slow.x3d"}, nullptr));
  const std::string source = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Networking' level='3'/></head><Scene>
      <ExternProtoDeclare name='Slow' url='"slow.x3d#Item"'>
        <field name='size' accessType='inputOutput' type='SFFloat'/>
        <field name='enabled' accessType='inputOutput' type='SFBool'/>
        <field name='items' accessType='inputOutput' type='MFNode'/>
        <field name='fraction' accessType='outputOnly' type='SFFloat'/>
      </ExternProtoDeclare>
      <ProtoInstance name='Slow' DEF='Waiting'>
        <fieldValue name='size' value='3'/>
        <fieldValue name='items'><Shape><Box/></Shape></fieldValue>
      </ProtoInstance>
    </Scene></X3D>)";
  auto result = loadDocument(source, Encoding::XML, base, loaders.proto, loaders.inlineScene);
  REQUIRE(result.status == LoadResult::Status::Pending);
  const auto waiting = result.document.scene.resolve("Waiting");
  REQUIRE(waiting);
  auto &fields = *result.document.scene.authorFields;
  const auto size = fields.getValue(*waiting, "size");
  REQUIRE(size.type() == typeid(float));
  CHECK(std::any_cast<float>(size) == 3);
  const auto enabled = fields.getValue(*waiting, "enabled");
  REQUIRE(enabled.type() == typeid(bool));
  CHECK_FALSE(std::any_cast<bool>(enabled));
  const auto items = fields.getValue(*waiting, "items");
  REQUIRE(items.type() == typeid(x3d::core::MFNode));
  const auto &nodes = std::any_cast<const x3d::core::MFNode &>(items);
  REQUIRE(nodes.size() == 1);
  CHECK(nodes.front()->nodeTypeName() == "Shape");
  const auto fraction = fields.getValue(*waiting, "fraction");
  REQUIRE(fraction.type() == typeid(float));
  CHECK(std::any_cast<float>(fraction) == 0);
  unsigned outputEvents = 0;
  x3d::runtime::X3DExecutionContext context(result.document.scene.authorFields);
  context.buildSceneGraph(result.document.scene);
  context.observe(waiting.get(), "fraction", [&](const auto &) { ++outputEvents; });
  context.tick(0);
  CHECK(outputEvents == 0);
}

TEST_CASE("asset proto resolver: protoResolverFrom") {
  const std::map<std::string, std::string> docs = {
      {"http://mem/protos.x3d", kDoc}};

  SUBCASE("fragment selects the named ProtoDeclare") {
    std::vector<std::string> calls;
    ProtoDeclarationResolver r =
        protoResolverFrom(inMemory(docs, {}, &calls));
    auto d = r({"http://mem/protos.x3d#Beta"}, "");
    REQUIRE(d != nullptr);
    CHECK(d->name == "Beta");
    // The fragment is stripped before the fetch.
    CHECK(calls == std::vector<std::string>{"http://mem/protos.x3d"});
  }

  SUBCASE("selected declaration retains fetched source units") {
    const std::map<std::string, std::string> unitDocs = {
        {"http://mem/units.x3d",
         "<X3D version='4.0'><head><unit category='length' name='centimetre' "
         "conversionFactor='0.01'/></head><Scene>"
         "<ProtoDeclare name='First'><ProtoBody><Box/></ProtoBody></ProtoDeclare>"
         "<ProtoDeclare name='Second'><ProtoBody><Sphere/></ProtoBody></ProtoDeclare>"
         "</Scene></X3D>"},
        {"http://mem/plain.x3d", kDoc}};
    ProtoDeclarationResolver r = protoResolverFrom(inMemory(unitDocs, {}, nullptr));
    auto selected = r({"http://mem/units.x3d#Second"}, "");
    REQUIRE(selected != nullptr);
    REQUIRE(selected->sourceUnits.size() == 1);
    CHECK(selected->sourceUnits[0].name == "centimetre");
    CHECK(selected->sourceUnits[0].category == "length");
    CHECK(selected->sourceUnits[0].conversionFactor == doctest::Approx(0.01));
    auto plain = r({"http://mem/plain.x3d#Beta"}, "");
    REQUIRE(plain != nullptr);
    CHECK(plain->sourceUnits.empty());
  }

  SUBCASE("selected declaration retains field marks after fetched document dies") {
    const std::map<std::string, std::string> markedDocs = {
        {"http://mem/marked.x3d",
         "<X3D version='4.0'><Scene><ProtoDeclare name='Marked'>"
         "<ProtoInterface><field name='geo' type='SFNode' "
         "accessType='initializeOnly'><Box size='2 2 2'/></field>"
         "</ProtoInterface><ProtoBody><Transform translation='0 0 0'>"
         "<Shape><IS>"
         "<connect nodeField='geometry' protoField='geo'/>"
         "</IS></Shape></Transform></ProtoBody></ProtoDeclare></Scene></X3D>"}};
    auto r = protoResolverFrom(inMemory(markedDocs, {}, nullptr));
    auto selected = r({"http://mem/marked.x3d#Marked"}, "");
    REQUIRE(selected != nullptr);
    REQUIRE(selected->interface.size() == 1);
    REQUIRE(selected->interface[0].nodeDefault.size() == 1);
    CHECK(selected->authoredScalarFields.contains(
        selected->interface[0].nodeDefault[0], "size"));
    REQUIRE(selected->body.nodes.size() == 1);
    CHECK(selected->authoredScalarFields.contains(selected->body.nodes[0],
                                                 "translation"));
  }

  SUBCASE("no fragment -> first ProtoDeclare in the document") {
    ProtoDeclarationResolver r = protoResolverFrom(inMemory(docs, {}, nullptr));
    auto d = r({"http://mem/protos.x3d"}, "");
    REQUIRE(d != nullptr);
    CHECK(d->name == "Alpha");
  }

  SUBCASE("failed candidate is skipped; url-list order is honored") {
    std::vector<std::string> calls;
    ProtoDeclarationResolver r =
        protoResolverFrom(inMemory(docs, {}, &calls));
    auto d = r({"http://mem/missing.x3d", "http://mem/protos.x3d#Beta"}, "");
    REQUIRE(d != nullptr);
    CHECK(d->name == "Beta");
    CHECK(calls ==
          std::vector<std::string>{"http://mem/missing.x3d",
                                   "http://mem/protos.x3d"});
  }

  SUBCASE("all candidates failed -> null (lenient, no throw)") {
    ProtoDeclarationResolver r = protoResolverFrom(inMemory(docs, {}, nullptr));
    CHECK(r({"ftp://mem/x.x3d", "http://mem/missing.x3d"}, "") == nullptr);
  }

  SUBCASE("Pending throws ProtoPendingError, later urls untouched") {
    std::vector<std::string> calls;
    ProtoDeclarationResolver r = protoResolverFrom(
        inMemory(docs, {"http://mem/slow.x3d"}, &calls));
    CHECK_THROWS_AS(r({"http://mem/slow.x3d", "http://mem/protos.x3d#Beta"}, ""),
                    ProtoPendingError);
    // Stopped at the Pending candidate; never reached the resolvable one.
    CHECK(calls == std::vector<std::string>{"http://mem/slow.x3d"});
  }

  SUBCASE("null resolver -> Failed -> null") {
    ProtoDeclarationResolver r = protoResolverFrom(AssetResolver{});
    CHECK(r({"http://mem/protos.x3d#Beta"}, "") == nullptr);
  }

  SUBCASE("self-referencing EXTERNPROTO terminates -> null") {
    // The document's own EXTERNPROTO names the document it lives in; without a
    // cycle guard the adapter re-fetches and re-parses it without bound.
    const std::map<std::string, std::string> cycle = {
        {"memA", "<X3D version='4.0'><Scene>"
                 "<ExternProtoDeclare name='PA' url='memA#PA'/>"
                 "<ProtoInstance name='PA'/></Scene></X3D>"}};
    ProtoDeclarationResolver r =
        protoResolverFrom(inMemory(cycle, {}, nullptr));
    CHECK(r({"memA#PA"}, "") == nullptr);
  }

  SUBCASE("mutually-referencing EXTERNPROTO (A->B->A) terminates -> null") {
    const std::map<std::string, std::string> cycle = {
        {"memA", "<X3D version='4.0'><Scene>"
                 "<ExternProtoDeclare name='PA' url='memB#PB'/>"
                 "<ProtoInstance name='PA'/></Scene></X3D>"},
        {"memB", "<X3D version='4.0'><Scene>"
                 "<ExternProtoDeclare name='PB' url='memA#PA'/>"
                 "<ProtoInstance name='PB'/></Scene></X3D>"}};
    ProtoDeclarationResolver r =
        protoResolverFrom(inMemory(cycle, {}, nullptr));
    CHECK(r({"memA#PA"}, "") == nullptr);
  }

  SUBCASE("a scheme router plugs the http backend; urn stays unresolved") {
    std::vector<std::string> calls;
    AssetResolver router = x3d::runtime::extract::makeSchemeRouter(
        {{"http", inMemory(docs, {}, &calls)}});
    ProtoDeclarationResolver r = protoResolverFrom(router);

    auto d = r({"http://mem/protos.x3d#Beta"}, "");
    REQUIRE(d != nullptr);
    CHECK(d->name == "Beta");

    // No "urn" entry in the router -> Failed without a backend call.
    calls.clear();
    CHECK(r({"urn:x3d:proto:Beta"}, "") == nullptr);
    CHECK(calls.empty());
  }
}
