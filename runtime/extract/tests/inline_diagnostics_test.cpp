#include "AssetDocumentResolvers.hpp"
#include "RuntimeSession.hpp"
#include "x3d/nodes/Group.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <string>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
namespace codec = x3d::codec;

namespace {
std::string document(const std::string &body) {
  return "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
}

AssetResolver memory(std::map<std::string, std::string> files) {
  return [files = std::move(files)](const std::string &url, AssetKind) {
    auto found = files.find(url);
    if (found == files.end()) return AssetResult::makeFailed();
    return AssetResult::makeReady({found->second.begin(), found->second.end()});
  };
}

template <class Warnings>
bool contains(const Warnings &warnings, const std::string &source,
              const std::string &reason) {
  return std::any_of(warnings.begin(), warnings.end(), [&](const auto &warning) {
    return warning.detail.find(source) != std::string::npos &&
           warning.detail.find(reason) != std::string::npos;
  });
}
} // namespace

TEST_CASE("Inline diagnostics: fetched warnings reach the parent document") {
  const auto loaders = codec::assetResolversFrom(memory({
      {"memory://cave/child.x3d", document(
          "<UnknownChild/><Shape><Appearance><Material specularColor='1.5 0 0'/>"
          "</Appearance></Shape><ProtoInstance name='MissingChildProto'/>"
          "<Inline url='&quot;grand.x3d&quot;'/><Inline url='&quot;missing.x3d&quot;'/>")},
      {"memory://cave/grand.x3d", document("<UnknownGrand/>")},
      {"memory://cave/proto.x3d", document(
          "<UnknownExtern/><ProtoDeclare name='P'><ProtoBody>"
          "<Shape><Box/></Shape></ProtoBody></ProtoDeclare>")},
      {"memory://cave/cycle.x3d", document("<Inline url='&quot;cycle.x3d&quot;'/>")}}));
  auto doc = codec::parseDocument(document(
      "<Inline url='&quot;child.x3d&quot;'/><ExternProtoDeclare name='P' "
      "url='&quot;proto.x3d#P&quot;'/><ProtoInstance name='P'/>"
      "<Inline url='&quot;cycle.x3d&quot;'/>"),
      codec::Encoding::XML, "memory://cave", loaders.proto, loaders.inlineScene);
  CHECK(contains(doc.inlineWarnings, "memory://cave/child.x3d", "UnknownChild"));
  CHECK(contains(doc.inlineWarnings, "memory://cave/grand.x3d", "UnknownGrand"));
  CHECK(contains(doc.inlineWarnings, "memory://cave/child.x3d", "specularColor"));
  CHECK(contains(doc.inlineWarnings, "memory://cave/child.x3d", "MissingChildProto"));
  CHECK(contains(doc.inlineWarnings, "memory://cave/child.x3d", "missing.x3d"));
  CHECK(contains(doc.inlineWarnings, "memory://cave/cycle.x3d", "Inline cycle rejected"));
  CHECK(contains(doc.protoWarnings, "memory://cave/proto.x3d", "UnknownExtern"));
}

TEST_CASE("Inline diagnostics: runtime cycles reach document warnings once") {
  for (bool fallback : {false, true}) {
    const std::string urls = fallback ? "&quot;a.x3d&quot; &quot;clean.x3d&quot;"
                                      : "&quot;sub/../a.x3d&quot;";
    const auto loaders = codec::assetResolversFrom(memory({
        {"memory://cave/a.x3d", document(
            "<UnknownRuntime/><Inline DEF='Again' load='false' url='" + urls + "'/>")},
        {"memory://cave/clean.x3d", document("<Shape><Box/></Shape>")}}));
    auto doc = codec::parseDocument(document(
        "<Inline DEF='Start' load='false' url='&quot;a.x3d&quot;'/>"),
        codec::Encoding::XML, "memory://cave", loaders.proto, loaders.inlineScene);
    SessionOptions options;
    options.inlineResolver = loaders.inlineScene;
    options.baseUrl = "memory://cave";
    auto session = RuntimeSession::create(std::move(doc), options);
    auto &ctx = session->context();
    REQUIRE(ctx.writeField(session->scene().resolve("Start").get(), "load", true) ==
            FieldWriteResult::Ok);
    session->tick(0);
    CHECK(contains(session->document().inlineWarnings, "memory://cave/a.x3d",
                   "UnknownRuntime"));
    x3d::runtime::detail::forEachNode(session->scene(), [&](x3d::nodes::X3DNode *node) {
      if (node->getDEF() == "Again")
        REQUIRE(ctx.writeField(node, "load", true) == FieldWriteResult::Ok);
    });
    session->tick(1);
    const auto &warnings = session->document().inlineWarnings;
    CHECK(contains(warnings, "memory://cave/a.x3d", "Inline cycle rejected") == !fallback);
    if (!fallback) {
      REQUIRE(warnings.size() == 2);
      CHECK(warnings.back().kind == InlineWarning::Kind::Cycle);
      CHECK(warnings.back().inlineDEF == "Again");
    } else {
      CHECK(session->fullSnapshot().added.size() == 1);
    }
    const auto count = warnings.size();
    session->tick(2);
    CHECK(session->document().inlineWarnings.size() == count);
  }
}

TEST_CASE("Inline diagnostics: every RuntimeSession::tick overload drains them") {
  // Hosts with retained ingress or phase timings must not have to call
  // context().tick(), which skips the drain (SAI do_turn, runtime_tick_profile).
  for (int overload = 0; overload < 3; ++overload) {
    SessionOptions options;
    options.inlineResolver = [](const std::vector<std::string> &,
                                const std::string &) {
      return std::shared_ptr<Scene>{};
    };
    auto session = RuntimeSession::create(
        codec::parseDocument(document(
            "<Inline DEF='Start' load='false' url='&quot;missing.x3d&quot;'/>")),
        options);
    REQUIRE(session->context().writeField(session->scene().resolve("Start").get(),
                                          "load", true) == FieldWriteResult::Ok);
    X3DExecutionContext::TickTimings timings;
    if (overload == 0)
      session->tick(0, std::vector<X3DExecutionContext::RetainedInput>{});
    else if (overload == 1)
      session->tick(0, &timings);
    else
      session->tick(0, nullptr, {});
    CHECK(session->scene().pendingInlineWarnings.empty());
    CHECK(contains(session->document().inlineWarnings, "missing.x3d", ""));
  }
}

TEST_CASE("EXTERNPROTO diagnostics: a fetched document's warnings are reported once") {
  const auto loaders = codec::assetResolversFrom(memory({
      {"memory://cave/proto.x3d", document(
          "<UnknownExtern/><ProtoDeclare name='P'><ProtoBody>"
          "<Shape><Box/></Shape></ProtoBody></ProtoDeclare>"
          "<ProtoDeclare name='Q'><ProtoBody><Group/></ProtoBody></ProtoDeclare>")}}));
  auto doc = codec::parseDocument(document(
      "<ExternProtoDeclare name='P' url='&quot;proto.x3d#P&quot;'/>"
      "<ProtoInstance name='P'/><ProtoInstance name='P'/><ProtoInstance name='P'/>"),
      codec::Encoding::XML, "memory://cave", loaders.proto, loaders.inlineScene);
  const auto count = std::count_if(doc.protoWarnings.begin(), doc.protoWarnings.end(),
      [](const ProtoWarning &w) {
        return w.kind == ProtoWarning::Kind::SourceWarning &&
               w.detail.find("UnknownExtern") != std::string::npos;
      });
  CHECK(count == 1);
  CHECK(contains(doc.protoWarnings, "memory://cave/proto.x3d", "UnknownExtern"));

  // The selected declaration carries the document's warning exactly once.
  const std::vector<std::string> urls{"proto.x3d#P"};
  auto p = loaders.proto(urls, "memory://cave");
  REQUIRE(p);
  CHECK(p->sourceWarnings.size() == 1);
}

TEST_CASE("Resource diagnostics: Inline and EXTERNPROTO failures are typed") {
  using Reason = ResourceDiagnostic::Reason;
  const auto loaders = codec::assetResolversFrom(memory({
      {"memory://cave/child.x3d", document(
          "<UnknownChild/><Inline DEF='Deep' url='&quot;missing.x3d&quot;'/>")},
      {"memory://cave/cycle.x3d", document("<Inline url='&quot;cycle.x3d&quot;'/>")}}));
  auto doc = codec::parseDocument(document(
      "<Inline DEF='Kid' url='&quot;child.x3d&quot;'/>"
      "<Inline DEF='Gone' url='&quot;nowhere.x3d&quot;'/>"
      "<Inline DEF='Loop' url='&quot;cycle.x3d&quot;'/>"
      "<ExternProtoDeclare name='Lost' url='&quot;lost.x3d#Lost&quot;'/>"
      "<ProtoInstance name='Lost'/>"),
      codec::Encoding::XML, "memory://cave", loaders.proto, loaders.inlineScene);

  const auto find = [&](auto pred) {
    return std::find_if(doc.inlineWarnings.begin(), doc.inlineWarnings.end(), pred);
  };
  // Every Inline warning is typed.
  for (const auto &w : doc.inlineWarnings) CHECK(w.resource.present());

  const auto gone = find([](const InlineWarning &w) { return w.inlineDEF == "Gone"; });
  REQUIRE(gone != doc.inlineWarnings.end());
  CHECK(gone->resource.reason == Reason::Unresolved);
  CHECK(gone->resource.nodeType == "Inline");
  CHECK(gone->resource.nodeDEF == "Gone");
  CHECK(gone->resource.field == "url");
  CHECK(gone->resource.sourceUrl == "memory://cave");

  // A child-document reader warning: reason Source, fetched URL, fetching Inline.
  const auto source = find([](const InlineWarning &w) {
    return w.detail.find("UnknownChild") != std::string::npos;
  });
  REQUIRE(source != doc.inlineWarnings.end());
  CHECK(source->resource.reason == Reason::Source);
  CHECK(source->resource.url == "memory://cave/child.x3d");
  CHECK(source->resource.nodeDEF == "Kid");

  // A nested Inline failure keeps its own typed reason through the prose chain.
  const auto deep = find([](const InlineWarning &w) {
    return w.detail.find("missing.x3d") != std::string::npos;
  });
  REQUIRE(deep != doc.inlineWarnings.end());
  CHECK(deep->kind == InlineWarning::Kind::SourceWarning);
  CHECK(deep->resource.reason == Reason::Unresolved);
  CHECK(deep->resource.nodeDEF == "Deep");
  CHECK(deep->resource.sourceUrl == "memory://cave");

  const auto cycle = find([](const InlineWarning &w) {
    return w.resource.reason == Reason::Cycle;
  });
  REQUIRE(cycle != doc.inlineWarnings.end());
  CHECK(cycle->resource.url == "memory://cave/cycle.x3d");

  const auto lost = std::find_if(doc.protoWarnings.begin(), doc.protoWarnings.end(),
      [](const ProtoWarning &w) { return w.kind == ProtoWarning::Kind::UnresolvedExtern; });
  REQUIRE(lost != doc.protoWarnings.end());
  CHECK(lost->resource.reason == Reason::Unresolved);
  CHECK(lost->resource.nodeType == "ExternProtoDeclare");
  CHECK(lost->resource.nodeDEF == "Lost");
  CHECK(lost->resource.sourceUrl == "memory://cave");
}

TEST_CASE("Inline diagnostics: newInlineWarnings hands each entry over once") {
  const auto loaders = codec::assetResolversFrom(memory({}));
  auto doc = codec::parseDocument(document(
      "<Inline DEF='Now' url='&quot;a.x3d&quot;'/>"
      "<Inline DEF='Later' load='false' url='&quot;b.x3d&quot;'/>"),
      codec::Encoding::XML, "memory://cave", loaders.proto, loaders.inlineScene);
  SessionOptions options;
  options.inlineResolver = loaders.inlineScene;
  options.baseUrl = "memory://cave";
  auto session = RuntimeSession::create(std::move(doc), options);
  std::size_t cursor = 0;
  auto first = session->newInlineWarnings(cursor);
  REQUIRE(first.size() == 1);
  CHECK(first[0].inlineDEF == "Now");
  CHECK(session->newInlineWarnings(cursor).empty());
  REQUIRE(session->context().writeField(session->scene().resolve("Later").get(), "load",
                                        true) == FieldWriteResult::Ok);
  session->tick(0);
  // The deferred pass reports Later (and retries the still-unexpanded Now).
  auto later = session->newInlineWarnings(cursor);
  const auto it = std::find_if(later.begin(), later.end(),
                               [](const InlineWarning &w) { return w.inlineDEF == "Later"; });
  REQUIRE(it != later.end());
  CHECK(it->resource.reason == ResourceDiagnostic::Reason::Unresolved);
  CHECK(it->resource.url == "b.x3d");
  session->tick(1);
  CHECK(session->newInlineWarnings(cursor).empty());
}

TEST_CASE("ResourceRequest: candidates are asked in authored order with provenance") {
  std::vector<ResourceRequest> seen;
  ResourceResolver resolver = [&](const ResourceRequest &q) {
    seen.push_back(q);
    return q.url == "b.png" ? AssetResult::makeReady({1}) : AssetResult::makeFailed();
  };
  ResourceRequest base;
  base.baseUrl = "memory://cave/textures";
  base.kind = AssetKind::Texture;
  base.field = "url";
  std::size_t chosen = 99;
  const AssetResult r = resolveCandidates(resolver, {"a.png", "", "b.png", "c.png"}, base,
                                          &chosen);
  CHECK(r.ready());
  CHECK(chosen == 2);
  REQUIRE(seen.size() == 2);
  CHECK(seen[0].url == "a.png");
  CHECK(seen[0].candidate == 0);
  CHECK(seen[1].candidate == 2);
  CHECK(seen[1].candidates == 4);
  CHECK(seen[1].baseUrl == "memory://cave/textures");
  CHECK(seen[1].field == "url");

  CHECK(resolveCandidates({}, {"a.png"}, base).pending());
  CHECK(resolveCandidates(resolver, {"x.png"}, base, &chosen).failed());
  CHECK(chosen == 1);

  std::string gotBase;
  auto adapted = resourceResolverFrom(AssetResolverWithBase(
      [&](const std::string &, AssetKind, const std::string &b) {
        gotBase = b;
        return AssetResult::makeFailed();
      }));
  adapted(base);
  CHECK(gotBase == "memory://cave/textures");
  CHECK(!resourceResolverFrom(AssetResolver{}));
}

namespace {
// A gzip member holding `text` in one stored (uncompressed) DEFLATE block.
std::string storedGzip(const std::string &text) {
  std::uint32_t crc = 0xFFFFFFFFu;
  for (unsigned char c : text) {
    crc ^= c;
    for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  crc ^= 0xFFFFFFFFu;
  std::string out = {'\x1f', '\x8b', '\x08', '\0', '\0', '\0', '\0', '\0', '\0', '\xff'};
  const auto len = static_cast<std::uint16_t>(text.size());
  out += '\x01';
  out += static_cast<char>(len & 0xFF);
  out += static_cast<char>(len >> 8);
  out += static_cast<char>(~len & 0xFF);
  out += static_cast<char>((~len >> 8) & 0xFF);
  out += text;
  for (std::uint32_t v : {crc, static_cast<std::uint32_t>(text.size())})
    for (int b = 0; b < 4; ++b) out += static_cast<char>((v >> (8 * b)) & 0xFF);
  return out;
}
} // namespace

TEST_CASE("Inline: a gzip-compressed fetched document is inflated") {
  const auto loaders = codec::assetResolversFrom(memory({
      {"memory://gz/child.x3dz", storedGzip(document("<Shape><Box/></Shape>"))}}));
  auto doc = codec::parseDocument(document("<Inline url='&quot;child.x3dz&quot;'/>"),
                                  codec::Encoding::XML, "memory://gz", loaders.proto,
                                  loaders.inlineScene);
  CHECK_FALSE(contains(doc.inlineWarnings, "child.x3dz", ""));
  bool box = false;
  for (const auto &[node, base] : doc.scene.nodeBaseUrls)
    if (auto n = node.lock(); n && n->nodeTypeName() == "Box") box = true;
  CHECK(box);
}

TEST_CASE("Inline diagnostics: a run-time load over a parse limit fails only that Inline") {
  // A document that blows a parse limit when it is loaded after the session
  // starts is a warning on that Inline, not an exception out of tick().
  SessionOptions options;
  options.inlineResolver = [](const std::vector<std::string> &urls,
                              const std::string &) -> std::shared_ptr<Scene> {
    if (!urls.empty() && urls.front() == "bomb.x3d")
      throw x3d::ParseResourceLimitError("parse: maxInlineLoads limit exceeded (10000)");
    auto scene = std::make_shared<Scene>();
    scene->rootNodes.push_back(std::make_shared<x3d::nodes::Group>());
    return scene;
  };
  auto session = RuntimeSession::create(
      codec::parseDocument(document(
          "<Inline DEF='Bomb' load='false' url='&quot;bomb.x3d&quot;'/>"
          "<Inline DEF='Fine' load='false' url='&quot;fine.x3d&quot;'/>")),
      options);
  auto &ctx = session->context();
  for (const char *def : {"Bomb", "Fine"})
    REQUIRE(ctx.writeField(session->scene().resolve(def).get(), "load", true) ==
            FieldWriteResult::Ok);
  CHECK_NOTHROW(session->tick(0));
  const auto &warnings = session->document().inlineWarnings;
  REQUIRE(warnings.size() == 1);
  CHECK(warnings.front().kind == InlineWarning::Kind::LoadError);
  CHECK(warnings.front().inlineDEF == "Bomb");
  CHECK(warnings.front().detail.find("maxInlineLoads") != std::string::npos);
  CHECK(session->scene().expandedInlineScenes.size() == 1);
  CHECK_NOTHROW(session->tick(1));
  CHECK(session->document().inlineWarnings.size() == 1);
}

namespace {
const std::string kBroken = "<X3D><Scene><Group></Scene></X3D>";
const std::string kTag = "end tag </Scene> does not match <Group>";
} // namespace

TEST_CASE("Resource diagnostics: a file that does not parse is malformed, a missing one is not") {
  using Reason = ResourceDiagnostic::Reason;
  const auto loaders = codec::assetResolversFrom(memory({
      {"memory://cave/bad.x3d", kBroken},
      {"memory://cave/noise.bin", std::string("\x01\x02\x03", 3)},
      {"memory://cave/good.x3d", document("<Shape><Box/></Shape>")},
      {"memory://cave/nest.x3d", document("<Inline DEF='Deep' url='&quot;bad.x3d&quot;'/>")}}));
  const auto doc = codec::parseDocument(document(
      "<Inline DEF='Bad' url='&quot;bad.x3d&quot;'/>"
      "<Inline DEF='Noise' url='&quot;noise.bin&quot;'/>"
      "<Inline DEF='Gone' url='&quot;gone.x3d&quot;'/>"
      "<Inline DEF='Both' url='&quot;gone.x3d&quot; &quot;bad.x3d&quot;'/>"
      "<Inline DEF='Saved' url='&quot;bad.x3d&quot; &quot;good.x3d&quot;'/>"
      "<Inline DEF='Nest' url='&quot;nest.x3d&quot;'/>"
      "<ExternProtoDeclare name='P' url='&quot;bad.x3d#P&quot;'/><ProtoInstance name='P'/>"
      "<ExternProtoDeclare name='Q' url='&quot;gone.x3d#Q&quot;'/><ProtoInstance name='Q'/>"),
      codec::Encoding::XML, "memory://cave", loaders.proto, loaders.inlineScene);
  const auto of = [](const auto &warnings, const std::string &def) {
    const auto found = std::find_if(warnings.begin(), warnings.end(),
                                    [&](const auto &w) { return w.resource.nodeDEF == def; });
    REQUIRE_MESSAGE(found != warnings.end(), def);
    return *found;
  };
  const auto bad = of(doc.inlineWarnings, "Bad");
  CHECK(bad.kind == InlineWarning::Kind::LoadError);
  CHECK(bad.resource.reason == Reason::Malformed);
  CHECK(bad.resource.url == "bad.x3d");
  CHECK_MESSAGE(bad.detail.starts_with("could not load 'bad.x3d', which is malformed (XML: " + kTag), bad.detail);
  const auto noise = of(doc.inlineWarnings, "Noise");
  CHECK(noise.resource.reason == Reason::Malformed);
  CHECK_MESSAGE(noise.detail.find("known encoding") != std::string::npos, noise.detail);
  const auto gone = of(doc.inlineWarnings, "Gone");
  CHECK(gone.kind == InlineWarning::Kind::UnresolvedUrl);
  CHECK(gone.resource.reason == Reason::Unresolved);
  CHECK(gone.resource.url == "gone.x3d");
  CHECK(gone.detail.starts_with("could not load 'gone.x3d'"));
  CHECK(gone.detail.find("malformed") == std::string::npos);
  const auto both = of(doc.inlineWarnings, "Both");
  CHECK(both.resource.reason == Reason::Malformed);
  CHECK(both.resource.url == "bad.x3d");
  CHECK_MESSAGE(both.detail.starts_with(
      "could not load 'gone.x3d' or its 1 alternate url; 'bad.x3d' is malformed (XML: " + kTag), both.detail);
  CHECK(std::none_of(doc.inlineWarnings.begin(), doc.inlineWarnings.end(),
                     [](const InlineWarning &w) { return w.resource.nodeDEF == "Saved"; }));
  CHECK(of(doc.inlineWarnings, "Deep").resource.reason == Reason::Malformed);
  const auto p = of(doc.protoWarnings, "P"), q = of(doc.protoWarnings, "Q");
  CHECK(p.kind == ProtoWarning::Kind::UnresolvedExtern);
  CHECK(p.resource.reason == Reason::Malformed);
  CHECK(p.resource.url == "bad.x3d#P");
  CHECK_MESSAGE(p.detail.find(kTag) != std::string::npos, p.detail);
  CHECK(q.resource.reason == Reason::Unresolved);
}

TEST_CASE("Resource diagnostics: files on disk and Inlines loaded late say what is malformed") {
  using Reason = ResourceDiagnostic::Reason;
  const auto folder = std::filesystem::temp_directory_path() /
                      ("x3d_malformed_inline_" + std::to_string(std::random_device{}()));
  std::filesystem::create_directory(folder);
  const auto write = [&](const char *name, const std::string &text) {
    std::ofstream(folder / name, std::ios::binary) << text;
  };
  write("bad.x3d", kBroken);
  write("world.x3d", document("<Inline DEF='Bad' url='&quot;bad.x3d&quot;'/>"
                              "<Inline DEF='Gone' url='&quot;gone.x3d&quot;'/>"
                              "<ExternProtoDeclare name='P' url='&quot;bad.x3d#P&quot;'/>"
                              "<ProtoInstance name='P'/><ProtoInstance name='P'/>"));
  const auto onDisk = codec::parseFile((folder / "world.x3d").string());
  write("top.x3d", document("<Inline url='&quot;middle.x3d&quot;'/>"));
  write("middle.x3d", document("<Inline url='&quot;world.x3d&quot;'/>"));
  const auto nested = codec::parseFile((folder / "top.x3d").string());
  // The first tick asks again and gets the same answers.
  const auto afterTicks = [&] {
    SessionOptions options;
    options.baseUrl = folder.string();
    options.inlineResolver = codec::localFileInlineResolver;
    const auto session = RuntimeSession::create(codec::parseFile((folder / "top.x3d").string()), options);
    session->tick(0);
    session->tick(1);
    return session->document().inlineWarnings.size();
  }();
  std::filesystem::remove_all(folder);
  REQUIRE(onDisk.inlineWarnings.size() == 2);
  CHECK(onDisk.inlineWarnings[0].resource.reason == Reason::Malformed);
  CHECK(onDisk.inlineWarnings[0].detail.find(kTag) != std::string::npos);
  CHECK(onDisk.inlineWarnings[1].resource.reason == Reason::Unresolved);
  REQUIRE(onDisk.protoWarnings.size() == 2);
  CHECK(onDisk.protoWarnings[0].resource.reason == Reason::Malformed);

  // The same from two Inlines down, once each, with the file that names each url.
  CHECK(afterTicks == 3);
  REQUIRE(nested.inlineWarnings.size() == 3);
  for (const auto &[name, reason] : {std::pair{"Bad", Reason::Malformed}, {"Gone", Reason::Unresolved},
                                     {"P", Reason::Malformed}}) {
    const auto at = std::ranges::find(nested.inlineWarnings, name,
                                      [](const auto &w) { return w.resource.nodeDEF; });
    REQUIRE(at != nested.inlineWarnings.end());
    CHECK(at->kind == InlineWarning::Kind::SourceWarning);
    CHECK(at->resource.reason == reason);
    CHECK(at->detail.find("world.x3d: " + std::string(name) + ": ") != std::string::npos);
    CHECK((reason != Reason::Malformed || at->detail.find(kTag) != std::string::npos));
  }

  // A candidate that is still on its way keeps what an earlier one said.
  bool arrived = false;
  const auto loaders = codec::assetResolversFrom([&](const std::string &url, AssetKind) {
    if (url.ends_with("bad.x3d")) return AssetResult::makeReady({kBroken.begin(), kBroken.end()});
    return arrived ? AssetResult::makeFailed() : AssetResult::makePending();
  });
  SessionOptions options;
  options.inlineResolver = loaders.inlineScene;
  options.baseUrl = "memory://cave";
  auto session = RuntimeSession::create(codec::parseDocument(
      document("<Inline DEF='Late' url='&quot;bad.x3d&quot; &quot;slow.x3d&quot;'/>"),
      codec::Encoding::XML, "memory://cave", loaders.proto, loaders.inlineScene), options);
  session->tick(0);
  CHECK(session->document().inlineWarnings.empty());
  arrived = true;
  session->tick(1);
  const auto &late = session->document().inlineWarnings;
  REQUIRE(late.size() == 1);
  CHECK(late[0].resource.reason == Reason::Malformed);
  CHECK(late[0].resource.url == "bad.x3d");
  CHECK(late[0].detail.find(kTag) != std::string::npos);

  // So does an EXTERNPROTO.
  arrived = false;
  options.protoResolver = loaders.proto;
  session = RuntimeSession::create(codec::parseDocument(
      document("<ExternProtoDeclare name='P' url='&quot;bad.x3d#P&quot; &quot;slow.x3d#P&quot;'/>"
               "<ProtoInstance name='P'/>"),
      codec::Encoding::XML, "memory://cave", loaders.proto, loaders.inlineScene), options);
  session->tick(0);
  CHECK(session->document().protoWarnings.empty());
  arrived = true;
  session->tick(1);
  const auto &lost = session->document().protoWarnings;
  REQUIRE(lost.size() == 1);
  CHECK(lost[0].resource.reason == Reason::Malformed);
  CHECK(lost[0].resource.url == "bad.x3d#P");
  CHECK(lost[0].detail.find(kTag) != std::string::npos);
}
