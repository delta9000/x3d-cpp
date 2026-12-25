#include "AssetInlineResolver.hpp"
#include "AssetProtoResolver.hpp"
#include "PathConfine.hpp"
#include "Validate.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#if defined(__linux__)
#include <cerrno>
#include <sys/inotify.h>
#include <unistd.h>
#include "InlineExpand.hpp"
#endif

namespace {
using namespace x3d::codec;
using x3d::runtime::extract::AssetKind;
using x3d::runtime::extract::AssetResolver;
using x3d::runtime::extract::AssetResult;
using Calls = std::vector<std::pair<std::string, AssetKind>>;

std::string scene(const std::string &body) {
  return "<X3D version='4.0'><Scene>" + body + "</Scene></X3D>";
}
std::string proto(const std::string &name, const std::string &body) {
  return "<ProtoDeclare name='" + name + "'><ProtoBody>" + body +
         "</ProtoBody></ProtoDeclare>";
}
std::string external(const std::string &name, const std::string &url) {
  return "<ExternProtoDeclare name='" + name + "' url='&quot;" + url +
         "&quot;'/><ProtoInstance name='" + name + "'/>";
}
AssetResolver memory(const std::map<std::string, std::string> &docs, Calls &calls) {
  return [docs, &calls](const std::string &url, AssetKind kind) {
    calls.emplace_back(url, kind);
    const auto found = docs.find(url);
    if (found == docs.end()) return AssetResult::makeFailed();
    return AssetResult::makeReady({found->second.begin(), found->second.end()});
  };
}
// Linux proof observes the generated decoy itself, without tracing processes
// or requiring privileged filesystem/network access. Other platforms retain
// the instrumented-resolver assertions below.
struct ReadWatch {
#if defined(__linux__)
  int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  explicit ReadWatch(const std::string &file) {
    REQUIRE(fd >= 0);
    REQUIRE(inotify_add_watch(fd, file.c_str(), IN_OPEN | IN_ACCESS) >= 0);
  }
  ~ReadWatch() { if (fd >= 0) close(fd); }
  void expectRead() const {
    alignas(inotify_event) char events[4096];
    CHECK(read(fd, events, sizeof(events)) > 0);
  }
  void expectUnread() const {
    alignas(inotify_event) char events[4096];
    errno = 0;
    const auto count = read(fd, events, sizeof(events));
    CHECK(count == -1);
    CHECK(errno == EAGAIN);
  }
#else
  explicit ReadWatch(const std::string &) {}
  void expectUnread() const {}
  void expectRead() const {}
#endif
};

struct Fixtures {
  std::filesystem::path root;
  Fixtures() {
    root = std::filesystem::current_path() /
        ("asset-loader-policy-" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root / "nested");
  }
  ~Fixtures() { std::error_code ec; std::filesystem::remove_all(root, ec); }
  void write(const std::string &name, const std::string &body) const {
    std::ofstream file(root / name); file << body;
    REQUIRE(file.good());
  }
  std::string path(const std::string &name = "") const {
    return name.empty() ? root.generic_string() : (root / name).generic_string();
  }
};
}

TEST_CASE("asset document loading preserves duplicate DEF diagnostics and source scopes") {
  using namespace x3d::runtime;
  const std::string root = scene("<Group DEF='Shared'/>"
      "<Inline url='&quot;child.x3d&quot;'/>" + external("P", "library.x3d#P"));
  const std::string child = scene("<Group DEF='Shared'/><Group DEF='InlineDuplicate'/>"
                                 "<Transform DEF='InlineDuplicate'/>"
                                 "<IMPORT inlineDEF='Later' importedDEF='Node'/>"
                                 "<Inline DEF='Later' load='false'/>"
                                 "<meta name='title' content='misplaced'/>");
  const std::string library = scene(proto("P", "<Group DEF='Shared'><Group DEF='ProtoDuplicate'/>"
                                                "<Transform DEF='ProtoDuplicate'/>"
                                                "<Script DEF='LibraryScript'>"
                                                "<field name='url' type='SFString' accessType='inputOnly'/>"
                                                "</Script><EXPORT localDEF='Shared'/>"
                                                "<ROUTE fromNode='ProtoDuplicate' fromField='translation_changed'"
                                                " toNode='RouteSink' toField='set_translation'/>"
                                                "<Transform DEF='RouteSink'/></Group>"));

  Fixtures files;
  files.write("root.x3d", root);
  files.write("child.x3d", child);
  files.write("library.x3d", library);
  const std::string base = "memory://fixtures";
  Calls calls;
  const auto loaders = assetResolversFrom(memory({
      {base + "/child.x3d", child}, {base + "/library.x3d", library}}, calls));
  for (bool useFiles : {false, true}) {
    CAPTURE(useFiles);
    const auto doc = useFiles ? parseFile(files.path("root.x3d"))
        : parseDocument(root, Encoding::XML, base, loaders.proto, loaders.inlineScene);
    const auto report = validate(doc);
    std::vector<Diagnostic> errors;
    std::ranges::copy_if(report.diagnostics, std::back_inserter(errors), [](const auto &entry) {
      return entry.category == DiagnosticCategory::DefName && entry.severity == DiagnosticSeverity::Error;
    });
    REQUIRE(errors.size() == 2);
    const auto checkSource = [&](const std::string &name, const std::string &file) {
      const auto diagnostic = std::ranges::find_if(errors, [&](const auto &entry) {
        return entry.resource && entry.resource->nodeDEF == name;
      });
      REQUIRE(diagnostic != errors.end());
      CHECK(diagnostic->resource->url == (useFiles ? files.path(file) : base + "/" + file));
    };
    checkSource("InlineDuplicate", "child.x3d");
    checkSource("ProtoDuplicate", "library.x3d");
    const auto checkPlacement = [&](const std::string &type, const std::string &file) {
      const auto diagnostic = std::ranges::find_if(report.diagnostics, [&](const auto &entry) {
        return entry.category == DiagnosticCategory::Syntax && entry.severity == DiagnosticSeverity::Error &&
               entry.resource && entry.resource->nodeType == type;
      });
      REQUIRE(diagnostic != report.diagnostics.end());
      CHECK(diagnostic->resource->url == (useFiles ? files.path(file) : base + "/" + file));
    };
    checkPlacement("IMPORT", "child.x3d");
    checkPlacement("EXPORT", "library.x3d");
    checkPlacement("Script", "library.x3d");
    checkPlacement("X3D", "child.x3d");
    const auto routeOrder = std::ranges::find_if(report.diagnostics, [](const auto &entry) {
      return entry.category == DiagnosticCategory::Route && entry.severity == DiagnosticSeverity::Error &&
             entry.resource && entry.resource->isAuthoredRouteOrderError();
    });
    REQUIRE(routeOrder != report.diagnostics.end());
    CHECK(routeOrder->resource->nodeDEF == "RouteSink");
    CHECK(routeOrder->resource->url == (useFiles ? files.path("library.x3d") : base + "/library.x3d"));
    REQUIRE(doc.scene.resolve("Shared"));
    CHECK(doc.scene.resolve("Shared")->nodeTypeName() == "Group");
  }
}

TEST_CASE("external prototype field name diagnostics retain their source") {
  using namespace x3d::runtime;
  const std::string root = scene(external("P", "library.x3d#P") + "<ProtoInstance name='P'/>");
  const std::string library = scene(R"(<ProtoDeclare name='P'><ProtoInterface>
    <field name='bad name' type='SFFloat' accessType='inputOnly'/>
    <field name='duplicate' type='SFFloat' accessType='inputOnly'/>
    <field name='duplicate' type='SFFloat' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody><Group/>
      <ProtoDeclare name='Nested'><ProtoInterface>
        <field name='metadata_changed' type='SFNode' accessType='outputOnly'/>
      </ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
    </ProtoBody></ProtoDeclare>)");

  Fixtures files;
  files.write("root.x3d", root);
  files.write("library.x3d", library);
  const std::string base = "memory://fixtures";
  Calls calls;
  const auto loaders = assetResolversFrom(memory({{base + "/library.x3d", library}}, calls));
  for (bool useFiles : {false, true}) {
    CAPTURE(useFiles);
    const auto doc = useFiles ? parseFile(files.path("root.x3d"))
        : parseDocument(root, Encoding::XML, base, loaders.proto, loaders.inlineScene);
    const auto report = validate(doc);
    const auto url = useFiles ? files.path("library.x3d") : base + "/library.x3d";
    for (const auto &unboundPair : {std::pair{"P", "bad name"},
                                     std::pair{"P", "duplicate"},
                                     std::pair{"Nested", "metadata_changed"}}) {
      // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
      const auto &owner = unboundPair.first;
      const auto &field = unboundPair.second;
      CHECK(std::ranges::count_if(report.diagnostics, [&](const auto &d) {
        return d.category == DiagnosticCategory::Proto && d.severity == DiagnosticSeverity::Error &&
               d.resource && d.resource->isAuthoredProtoFieldNameError() &&
               d.resource->nodeDEF == owner && d.resource->url == url &&
               d.message.find("'" + std::string(field) + "'") != std::string::npos;
      }) == 1);
    }
  }
}

TEST_CASE("invalid IS references in an external declaration report the library URL once") {
  using namespace x3d::runtime;
  const std::string root = scene(external("P", "library.x3d#P") + "<ProtoInstance name='P'/>");
  const std::string library = scene(R"(<ProtoDeclare name='P'><ProtoInterface>
    <field name='scalar' type='SFFloat' accessType='inputOutput' value='1'/>
    </ProtoInterface><ProtoBody><Transform>
      <IS><connect nodeField='translation' protoField='scalar'/></IS>
    </Transform></ProtoBody></ProtoDeclare>)");
  Fixtures files;
  files.write("root.x3d", root);
  files.write("library.x3d", library);
  const std::string base = "memory://fixtures";
  Calls calls;
  const auto loaders = assetResolversFrom(memory({{base + "/library.x3d", library}}, calls));
  for (bool useFiles : {false, true}) {
    CAPTURE(useFiles);
    const auto doc = useFiles ? parseFile(files.path("root.x3d"))
        : parseDocument(root, Encoding::XML, base, loaders.proto, loaders.inlineScene);
    REQUIRE(doc.scene.expandedSources.size() == 2);
    const auto report = validate(doc);
    const auto url = useFiles ? files.path("library.x3d") : base + "/library.x3d";
    CHECK(std::ranges::count_if(report.diagnostics, [&](const auto &entry) {
      return entry.category == DiagnosticCategory::Proto && entry.severity == DiagnosticSeverity::Error &&
             entry.resource && entry.resource->nodeType == "IS" && entry.resource->nodeDEF == "P" &&
             entry.resource->url == url && entry.message.find("translation IS scalar") != std::string::npos;
    }) == 1);
  }
}

TEST_CASE("asset document loading reaches the tenth authored URL in order") {
  const std::string base = "http://fixtures.invalid/models";
  const std::string last = base + "/library.x3d";
  const auto library = scene("<WorldInfo DEF='InlineTail'/>" + proto("Prototype", "<WorldInfo/>"));
  for (const auto kind : {AssetKind::Inline, AssetKind::ExternProto}) {
    CAPTURE(static_cast<int>(kind));
    Calls calls, expected;
    std::string candidates;
    for (int i = 0; i < 9; ++i) {
      const auto filename = "missing-" + std::to_string(i) + ".x3d";
      candidates += "&quot;./" + filename + "&quot; ";
      expected.emplace_back(base + "/" + filename, kind);
    }
    candidates += "&quot;./library.x3d" +
        std::string(kind == AssetKind::ExternProto ? "#Prototype" : "") + "&quot;";
    expected.emplace_back(last, kind);
    const auto resolvers = assetResolversFrom(memory({{last, library}}, calls));
    const auto body = kind == AssetKind::Inline
        ? "<Inline DEF='Loaded' url='" + candidates + "'/>"
        : "<ExternProtoDeclare name='Remote' url='" + candidates + "'/>"
          "<ProtoInstance name='Remote' DEF='Loaded'/>";
    const auto doc = parseDocument(
        "<X3D version='4.0' profile='Full'><Scene>" + body + "</Scene></X3D>",
        Encoding::XML, base, resolvers.proto, resolvers.inlineScene);
    CHECK(calls == expected);
    CHECK(doc.protoWarnings.empty());
    CHECK(doc.inlineWarnings.empty());
    if (kind == AssetKind::Inline) {
      REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
      CHECK(doc.scene.expandedInlineScenes.begin()->second->resolve("InlineTail"));
    } else {
      REQUIRE(doc.scene.resolve("Loaded"));
      CHECK(doc.scene.resolve("Loaded")->nodeTypeName() == "WorldInfo");
    }
  }
}

TEST_CASE("local Inline rejects incompatible capabilities and imports the fallback") {
  Fixtures files;
  files.write("root.x3d", R"(<X3D version="4.0" profile="Interchange">
    <head><component name="Networking" level="3"/><component name="Sound" level="1"/></head><Scene>
      <Inline DEF="Remote" url='"subset.x3d" "level.x3d" "compatible.x3d"'/>
      <IMPORT inlineDEF="Remote" importedDEF="RemoteTransform" AS="Imported"/>
    </Scene></X3D>)");
  files.write("subset.x3d", R"(<X3D version="4.0" profile="Interchange">
    <head><component name="HAnim" level="1"/></head><Scene/></X3D>)");
  files.write("level.x3d", R"(<X3D version="4.0" profile="Interchange">
    <head><component name="Sound" level="2"/></head><Scene/></X3D>)");
  files.write("compatible.x3d", R"(<X3D version="4.0" profile="Interchange">
    <head><component name="Networking" level="3"/><component name="Sound" level="1"/></head><Scene>
      <Transform DEF="RemoteTransform"/><EXPORT localDEF="RemoteTransform"/>
    </Scene></X3D>)");

  const auto doc = parseFile(files.path("root.x3d"));
  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  const auto &child = *doc.scene.expandedInlineScenes.begin()->second;
  REQUIRE(child.resolve("RemoteTransform"));
  CHECK(doc.scene.resolve("Imported") == child.resolve("RemoteTransform"));
  REQUIRE(doc.inlineWarnings.size() == 2);
  using Reason = x3d::runtime::extract::ResourceDiagnostic::Reason;
  CHECK(doc.inlineWarnings[0].resource.reason == Reason::CapabilityMismatch);
  CHECK(doc.inlineWarnings[0].resource.url == "subset.x3d");
  CHECK(doc.inlineWarnings[0].detail.find("HAnim:1") != std::string::npos);
  CHECK(doc.inlineWarnings[1].resource.reason == Reason::CapabilityMismatch);
  CHECK(doc.inlineWarnings[1].resource.url == "level.x3d");
  CHECK(doc.inlineWarnings[1].detail.find("Sound:2") != std::string::npos);
}

TEST_CASE("local EXTERNPROTO skips a higher-profile library and selects the named fallback") {
  Fixtures files;
  files.write("root.x3d", R"(<X3D version='4.0' profile='Interchange'>
    <head><component name='Networking' level='3'/></head><Scene>
      <ExternProtoDeclare name='Remote' url='"high.x3d#Item" "fit.x3d#Item"'/>
      <ProtoInstance name='Remote' DEF='Selected'/>
    </Scene></X3D>)");
  files.write("high.x3d", "<X3D version='4.0' profile='Full'><Scene>" +
      proto("Item", "<Shape><Sphere/></Shape>") + "</Scene></X3D>");
  files.write("fit.x3d", "<X3D version='4.0' profile='Interchange'><Scene>" +
      proto("First", "<Shape><Cylinder/></Shape>") + proto("Item", "<Transform/>") +
      "</Scene></X3D>");
  const auto doc = parseFile(files.path("root.x3d"));
  REQUIRE(doc.scene.resolve("Selected"));
  CHECK(doc.scene.resolve("Selected")->nodeTypeName() == "Transform");
  REQUIRE_FALSE(doc.protoWarnings.empty());
  CHECK(std::ranges::all_of(doc.protoWarnings, [](const auto &warning) {
    return warning.resource.reason == x3d::runtime::extract::ResourceDiagnostic::Reason::CapabilityMismatch &&
           warning.resource.url == "high.x3d#Item";
  }));
  files.write("outer.x3d", R"(<X3D version='4.0' profile='Full'>
    <Scene><Inline url='"root.x3d"'/></Scene></X3D>)");
  const auto outer = parseFile(files.path("outer.x3d"));
  REQUIRE(outer.inlineWarnings.size() == doc.protoWarnings.size());
  CHECK(std::ranges::all_of(outer.inlineWarnings, [](const auto &warning) {
    return warning.resource.nodeType == "ExternProtoDeclare" &&
           warning.resource.reason == x3d::runtime::extract::ResourceDiagnostic::Reason::CapabilityMismatch &&
           warning.resource.url == "high.x3d#Item";
  }));
}

TEST_CASE("local EXTERNPROTO applies the Immersive document's effective component level") {
  Fixtures files;
  const std::string immersive = "<X3D profile='Immersive' version='4.0'>";
  const std::string extra = "<head><component name='Grouping' level='3'/></head>";
  files.write("extended.x3d", immersive + extra + "<Scene>" +
      proto("Item", "<StaticGroup/>") + "</Scene></X3D>");
  files.write("fit.x3d", immersive + "<Scene>" + proto("Item", "<Transform/>") +
      "</Scene></X3D>");
  const std::string instances = R"(<Scene>
    <ExternProtoDeclare name='Remote' url='"extended.x3d#Item" "fit.x3d#Item"'/>
    <ProtoInstance name='Remote' DEF='Selected'/>
  </Scene></X3D>)";
  files.write("standard.x3d", immersive + instances);
  files.write("enhanced.x3d", immersive + extra + instances);

  const auto standard = parseFile(files.path("standard.x3d"));
  const auto fallback = standard.scene.resolve("Selected");
  REQUIRE(fallback);
  CHECK(fallback->nodeTypeName() == "Transform");
  REQUIRE(standard.protoWarnings.size() == 1);
  CHECK(standard.protoWarnings.front().resource.reason ==
        x3d::runtime::extract::ResourceDiagnostic::Reason::CapabilityMismatch);
  CHECK(standard.protoWarnings.front().resource.url == "extended.x3d#Item");
  CHECK(standard.protoWarnings.front().detail.find("Grouping:3") != std::string::npos);

  const auto enhanced = parseFile(files.path("enhanced.x3d"));
  const auto accepted = enhanced.scene.resolve("Selected");
  REQUIRE(accepted);
  CHECK(accepted->nodeTypeName() == "StaticGroup");
  CHECK(enhanced.protoWarnings.empty());
}

TEST_CASE("asset policy: legacy proto helper never reads a nested local Inline") {
  Fixtures files;
  files.write("forbidden-inline.x3d", scene("<Box/>"));
  ReadWatch watch(files.path("forbidden-inline.x3d"));
  Calls calls;
  const auto r = protoResolverFrom(memory({{files.path("library.x3d"),
      scene(proto("Widget", "<Group/>") +
            "<Inline url='&quot;forbidden-inline.x3d&quot;'/>")}}, calls));
  REQUIRE(r({"library.x3d#Widget"}, files.path()) != nullptr);
  CHECK(calls == Calls{{files.path("library.x3d"), AssetKind::ExternProto},
                      {files.path("forbidden-inline.x3d"), AssetKind::Inline}});
  watch.expectUnread(); // existing on-disk decoy was neither opened nor read
}

TEST_CASE("asset policy: explicit rejecting Inline resolver survives nested EXTERNPROTO") {
  Fixtures files;
  files.write("forbidden-inline.x3d", scene("<Box/>"));
  files.write("nested/forbidden-inline.x3d", scene("<Sphere/>"));
  ReadWatch outer(files.path("forbidden-inline.x3d"));
  ReadWatch inner(files.path("nested/forbidden-inline.x3d"));
  Calls calls;
  std::vector<std::string> bases;
  x3d::runtime::InlineResolver reject = [&](const auto &urls, const auto &base) {
    CHECK(urls == std::vector<std::string>{"forbidden-inline.x3d"});
    bases.push_back(base);
    return std::shared_ptr<x3d::runtime::Scene>{};
  };
  const auto r = protoResolverFrom(memory({
      {files.path("library.x3d"), scene(proto("Widget", "<Inline url='&quot;forbidden-inline.x3d&quot;'/>") +
          external("Nested", "nested/other.x3d#Nested") +
          "<Inline url='&quot;forbidden-inline.x3d&quot;'/>")},
      {files.path("nested/other.x3d"), scene(proto("Nested", "<Group/>") +
          "<Inline url='&quot;forbidden-inline.x3d&quot;'/>")}}, calls),
      Encoding::Unknown, reject);
  auto doc = parseDocument(scene(external("Widget", "library.x3d#Widget")),
      Encoding::XML, files.path(), r, reject);
  // Each rejected fetched Inline now reaches the parent's PROTO channel.
  // The instantiated Widget's own rejection remains an Inline warning below.
  REQUIRE(doc.protoWarnings.size() == 2);
  for (const auto &warning : doc.protoWarnings) {
    CHECK(warning.kind == x3d::runtime::ProtoWarning::Kind::SourceWarning);
    CHECK(warning.detail.find(files.path("library.x3d")) != std::string::npos);
    CHECK(warning.detail.find("forbidden-inline.x3d") != std::string::npos);
  }
  CHECK(std::any_of(doc.protoWarnings.begin(), doc.protoWarnings.end(),
      [&](const auto &warning) {
        return warning.detail.find(files.path("nested/other.x3d")) != std::string::npos;
      }));
  CHECK(doc.inlineWarnings.size() == 1);
  CHECK(bases == std::vector<std::string>{files.path("nested"), files.path(), files.path()});
  CHECK(calls == Calls{{files.path("library.x3d"), AssetKind::ExternProto},
                      {files.path("nested/other.x3d"), AssetKind::ExternProto}});
  outer.expectUnread();
  inner.expectUnread();
}

TEST_CASE("asset policy: paired loaders preserve fetched body and nested source bases") {
  Calls calls;
  const auto pair = assetResolversFrom(memory({
      {"memory://project/scenes/child.x3d", scene(external("Panel", "../protos/outer.x3d#Panel"))},
      {"memory://project/protos/outer.x3d", scene(proto("First", "<Box/>") +
          proto("Panel", "<Group><Inline url='&quot;tiles/panel.x3d&quot;'/>" +
                external("Inner", "parts/inner.x3d#Inner") + "</Group>"))},
      {"memory://project/protos/parts/inner.x3d", scene(proto("Inner",
          "<Inline url='&quot;../tiles/inner.x3d&quot;'/>") )},
      {"memory://project/protos/tiles/panel.x3d", scene("<Box/>")},
      {"memory://project/protos/tiles/inner.x3d", scene("<Sphere/>")}}, calls));
  auto doc = parseDocument(scene("<Inline url='&quot;scenes/child.x3d&quot;'/>") ,
      Encoding::XML, "memory://project", pair.proto, pair.inlineScene);
  CHECK(doc.protoWarnings.empty());
  CHECK(doc.inlineWarnings.empty());
  CHECK(calls == Calls{
      {"memory://project/scenes/child.x3d", AssetKind::Inline},
      {"memory://project/protos/outer.x3d", AssetKind::ExternProto},
      {"memory://project/protos/parts/inner.x3d", AssetKind::ExternProto},
      {"memory://project/protos/tiles/panel.x3d", AssetKind::Inline},
      {"memory://project/protos/tiles/inner.x3d", AssetKind::Inline}});
  // The selected declaration can also be instantiated independently.
  auto inner = parseDocument(scene(external("Inner", "parts/inner.x3d#Inner")),
      Encoding::XML, "memory://project/protos", pair.proto, pair.inlineScene);
  CHECK(inner.inlineWarnings.empty());
  CHECK(calls.back() == std::pair{std::string("memory://project/protos/tiles/inner.x3d"), AssetKind::Inline});
  REQUIRE(inner.scene.expandedInlineScenes.size() == 1);
  CHECK(x3d::runtime::inline_detail::readUrl(*inner.scene.expandedInlineScenes.begin()->first)
        == std::vector<std::string>{"../tiles/inner.x3d"});
}

TEST_CASE("asset policy: a redirected document's urls resolve against its final url") {
  std::map<std::string, std::pair<std::string, std::string>> redirects{
      {"https://a.test/latest", {"https://b.test/v2/part.x3d", scene("<Inline url='&quot;leaf.x3d&quot;'/>")}},
      {"https://a.test/lib", {"https://b.test/v2/lib.x3d#ignored",
          scene(proto("P", "<Group><Inline url='&quot;leaf.x3d&quot;'/></Group>"))}},
      {"https://a.test/loop", {"https://b.test/loop.x3d", scene("<Inline url='&quot;loop.x3d&quot;'/>")}}};
  Calls calls;
  const auto direct = memory({{"https://b.test/v2/leaf.x3d", scene("<Transform/>")},
                              {"https://b.test/loop.x3d", redirects.at("https://a.test/loop").second}}, calls);
  const AssetResolver assets = [&](const std::string &url, AssetKind kind) {
    const auto hit = redirects.find(url);
    if (hit == redirects.end()) return direct(url, kind);
    calls.emplace_back(url, kind);
    const auto &[final, body] = hit->second;
    return AssetResult::makeReady({body.begin(), body.end()}, final);
  };
  const auto loaders = assetResolversFrom(assets);
  const auto count = [&](const std::string &url) {
    return std::ranges::count_if(calls, [&](const auto &call) { return call.first == url; });
  };
  // Two Inlines of one url: the second comes from the parse's source cache.
  const auto twice = parseDocument(scene("<Inline url='&quot;latest&quot;'/><Inline url='&quot;latest&quot;'/>"),
                                   Encoding::XML, "https://a.test", loaders.proto, loaders.inlineScene);
  CHECK(twice.inlineWarnings.empty());
  CHECK(count("https://a.test/latest") == 1);
  CHECK(count("https://b.test/v2/leaf.x3d") == 1);
  CHECK(count("https://a.test/leaf.x3d") == 0);

  calls.clear();
  const auto library = parseDocument(scene(external("P", "lib#P")), Encoding::XML, "https://a.test",
                                     loaders.proto, loaders.inlineScene);
  CHECK(library.protoWarnings.empty());
  CHECK(count("https://b.test/v2/leaf.x3d") == 1);

  // The document at the final url includes itself by that url.
  calls.clear();
  const auto loop = parseDocument(scene("<Inline url='&quot;loop&quot;'/>"), Encoding::XML, "https://a.test",
                                  loaders.proto, loaders.inlineScene);
  CHECK(count("https://a.test/loop") == 1);
  CHECK(count("https://b.test/loop.x3d") == 0);
}

TEST_CASE("asset policy: cached selected declarations retain origin across importers") {
  Calls calls;
  const auto pair = assetResolversFrom(memory({
      {"memory://library/protos.x3d", scene(proto("First", "<Box/>") +
          proto("Selected", "<Inline url='&quot;child.x3d&quot;'/>") )},
      {"memory://library/child.x3d", scene("<Sphere/>")}}, calls));
  auto cached = pair.proto({"memory://library/protos.x3d#Selected"}, "memory://unused");
  REQUIRE(cached != nullptr);
  REQUIRE(cached->sourceBaseUrl.has_value());
  CHECK(*cached->sourceBaseUrl == "memory://library");
  ProtoDeclarationResolver cache = [cached](const auto &, const auto &) { return cached; };
  for (const auto &base : {"memory://importer/one", "memory://importer/two"}) {
    auto doc = parseDocument(scene(external("Selected", "cached#Selected")),
        Encoding::XML, base, cache, pair.inlineScene);
    CHECK(doc.inlineWarnings.empty());
    REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
    CHECK(x3d::runtime::inline_detail::readUrl(*doc.scene.expandedInlineScenes.begin()->first)
          == std::vector<std::string>{"child.x3d"});
  }
  CHECK(calls == Calls{{"memory://library/protos.x3d", AssetKind::ExternProto},
                      {"memory://library/child.x3d", AssetKind::Inline},
                      {"memory://library/child.x3d", AssetKind::Inline}});
}

TEST_CASE("asset policy: caller URL override keeps caller origin through IS") {
  Calls calls;
  const auto pair = assetResolversFrom(memory({
      {"memory://library/widget.x3d", scene(
          "<ProtoDeclare name='Widget'><ProtoInterface><field name='source' type='MFString' "
          "accessType='inputOutput' value='&quot;default.x3d&quot;'/></ProtoInterface>"
          "<ProtoBody><Inline><IS><connect nodeField='url' protoField='source'/></IS>"
          "</Inline></ProtoBody></ProtoDeclare>")},
      {"memory://caller/chosen.x3d", scene("<Box/>")}}, calls));
  const auto doc = parseDocument(scene(
      "<ExternProtoDeclare name='Widget' url='&quot;memory://library/widget.x3d#Widget&quot;'>"
      "<field name='source' type='MFString' accessType='inputOutput'/></ExternProtoDeclare>"
      "<ProtoInstance name='Widget'><fieldValue name='source' value='&quot;chosen.x3d&quot;'/></ProtoInstance>"),
      Encoding::XML, "memory://caller", pair.proto, pair.inlineScene);
  CHECK(doc.inlineWarnings.empty());
  CHECK(calls == Calls{{"memory://library/widget.x3d", AssetKind::ExternProto},
                      {"memory://caller/chosen.x3d", AssetKind::Inline}});
}

TEST_CASE("asset policy: Inline helper retains an explicit rejecting EXTERNPROTO policy") {
  Calls calls;
  std::vector<std::string> bases;
  ProtoDeclarationResolver reject = [&](const auto &, const auto &base) {
    bases.push_back(base);
    return std::shared_ptr<x3d::runtime::ProtoDeclaration>{};
  };
  const auto r = inlineResolverFrom(memory({
      {"memory://tree/root.x3d", scene("<Inline url='&quot;nested/child.x3d&quot;'/>")},
      {"memory://tree/nested/child.x3d", scene(external("Forbidden", "secret.x3d#Forbidden"))}}, calls),
      Encoding::Unknown, reject);
  REQUIRE(r({"root.x3d"}, "memory://tree") != nullptr);
  CHECK(bases == std::vector<std::string>{"memory://tree/nested"});
  CHECK(calls == Calls{{"memory://tree/root.x3d", AssetKind::Inline},
                      {"memory://tree/nested/child.x3d", AssetKind::Inline}});
}

TEST_CASE("asset policy: mixed-kind and lexical-alias cycles are bounded") {
  Calls calls;
  const auto pair = assetResolversFrom(memory({
      {"memory://tree/a.x3d", scene(proto("A", "<Box/>") +
          "<Inline url='&quot;sub/../b.x3d&quot;'/>")},
      {"memory://tree/b.x3d", scene(external("A", "./a.x3d#A"))}}, calls));
  REQUIRE(pair.proto({"a.x3d#A"}, "memory://tree") != nullptr);
  CHECK(calls == Calls{{"memory://tree/a.x3d", AssetKind::ExternProto},
                      {"memory://tree/b.x3d", AssetKind::Inline}});
  calls.clear();
  REQUIRE(pair.proto({"a.x3d#A"}, "memory://tree") != nullptr);
  CHECK(calls.size() == 2); // cycle state belongs to one call, not the factory
}

TEST_CASE("asset policy: a nested pending Inline stops its candidate fallback, not its parent") {
  Calls calls;
  AssetResolver assets = [&](const std::string &url, AssetKind kind) {
    calls.emplace_back(url, kind);
    if (url == "memory://tree/slow.x3d") return AssetResult::makePending();
    const auto text = scene(proto("A", "<Box/>") +
        "<Inline url='&quot;slow.x3d&quot; &quot;forbidden-fallback.x3d&quot;'/>");
    return AssetResult::makeReady({text.begin(), text.end()});
  };
  const auto pair = assetResolversFrom(assets);
  // The declaration's document loads; its Inline waits (ADR-0101).
  CHECK(pair.proto({"root.x3d#A", "forbidden-parent-fallback.x3d#A"}, "memory://tree") != nullptr);
  CHECK(calls == Calls{{"memory://tree/root.x3d", AssetKind::ExternProto},
                      {"memory://tree/slow.x3d", AssetKind::Inline}});
  const auto doc = parseDocument(scene(external("A", "root.x3d#A")),
      Encoding::XML, "memory://tree", pair.proto, pair.inlineScene);
  CHECK(doc.protoWarnings.empty());
}

TEST_CASE("asset policy: failed malformed and throwing candidates fall back without I/O") {
  Calls calls;
  AssetResolver assets = [&](const std::string &url, AssetKind kind) {
    calls.emplace_back(url, kind);
    if (url == "memory://tree/throws.x3d") throw std::runtime_error("backend rejected");
    if (url == "memory://tree/failed.x3d") return AssetResult::makeFailed();
    const auto text = url == "memory://tree/malformed.x3d" ? std::string("<not-valid")
        : scene(proto("Good", "<Box/>"));
    return AssetResult::makeReady({text.begin(), text.end()});
  };
  const auto r = protoResolverFrom(assets);
  REQUIRE(r({"throws.x3d", "failed.x3d", "malformed.x3d", "good.x3d#Good"}, "memory://tree") != nullptr);
  CHECK(calls.size() == 4);
  CHECK(protoResolverFrom(AssetResolver{})({"any.x3d"}, "memory://tree") == nullptr);
  CHECK(inlineResolverFrom(AssetResolver{})({"any.x3d"}, "memory://tree") == nullptr);
}

TEST_CASE("Inline loaders pass over a file that is not X3D (9.3.2)") {
  const std::string page = "<!DOCTYPE html>\n<html><head><title>404</title></head><body><h1>Not Found</h1></body></html>";
  const std::string styled = "<html>\n<style>\nbody { margin 0 }\n</style>\n<p>Not Found</p></html>";
  struct File { const char *name; std::string body; bool x3d; };
  const std::vector<File> files = {
      {"page.x3d", page, false},
      {"error.x3d", "<error code='404'/>", false},
      {"empty.x3d", "", false},
      {"page.x3dv", page, false},
      {"styled.x3dv", styled, false},
      {"text.x3dv", "Not Found\n", false},
      {"empty.x3dv", "", false},
      {"page.wrl", page, false},
      {"text.wrl", "Not Found\n", false},
      {"error.json", R"({"error": 404})", false},
      {"list.json", "[1, 2]", false},
      // An X3D file without content is loaded, and so is one whose header alone
      // is missing or incomplete.
      {"bare.x3d", "<X3D profile='Core' version='4.0'><Scene/></X3D>", true},
      {"noversion.x3d", "<X3D><Scene/></X3D>", true},
      {"scene.x3d", "<Scene/>", true},
      {"bare.x3dv", "#X3D V4.0 utf8\n", true},
      {"headerless.x3dv", "Group { }\n", true},
      {"headerless-proto.x3dv", "PROTO P [ ] { Group { } }\n", true},
      {"bare.wrl", "#VRML V2.0 utf8\n", true},
      {"headerless.wrl", "Group { }\n", true},
      {"bare.json", R"({"X3D": {"@version": "4.0", "Scene": {}}})", true},
      {"scene.json", R"({"Scene": {}})", true},
  };
  Fixtures fixture;
  fixture.write("backup.x3d", scene("<Transform DEF='Backup'/>"));
  AssetResolver assets = [&](const std::string &url, AssetKind) {
    for (const File &file : files)
      if (url == std::string("memory://tree/") + file.name)
        return AssetResult::makeReady({file.body.begin(), file.body.end()});
    const auto backup = scene("<Transform DEF='Backup'/>");
    return AssetResult::makeReady({backup.begin(), backup.end()});
  };
  const auto fetched = inlineResolverFrom(assets);
  const auto local = makeLocalFileInlineResolver(fixture.path());
  for (const File &file : files) {
    CAPTURE(file.name);
    fixture.write(file.name, file.body);
    for (const bool disk : {false, true}) {
      CAPTURE(disk);
      const auto &load = disk ? local : fetched;
      const std::string base = disk ? fixture.path() : "memory://tree";
      CHECK((load({file.name}, base) != nullptr) == file.x3d);
      const auto found = load({file.name, "backup.x3d"}, base);
      REQUIRE(found);
      CHECK((found->resolve("Backup") != nullptr) != file.x3d);
    }
  }
}

TEST_CASE("asset policy: local Inline confinement rejects escape and preserves allowed local fixtures") {
  Fixtures files;
  files.write("allowed.x3d", scene("<Box/>"));
  ReadWatch positiveControl(files.path("allowed.x3d"));
  const auto denied = parseDocument(scene("<Inline url='&quot;../allowed.x3d&quot;'/>") ,
      Encoding::XML, files.path("nested"));
  CHECK(denied.inlineWarnings.size() == 1);
  const auto absolute = parseDocument(scene("<Inline url='&quot;" + files.path("allowed.x3d") + "&quot;'/>") ,
      Encoding::XML, files.path());
  CHECK(absolute.inlineWarnings.size() == 1);
  positiveControl.expectUnread();
  const auto allowed = parseDocument(scene("<Inline url='&quot;allowed.x3d&quot;'/>") ,
      Encoding::XML, files.path());
  CHECK(allowed.inlineWarnings.empty());
  CHECK(allowed.scene.expandedInlineScenes.size() == 1);
  positiveControl.expectRead(); // the file-event audit detects a permitted read
}

TEST_CASE("default document resolvers load confined file URIs") {
  Fixtures files;
  files.write("library.x3d", scene("<WorldInfo DEF='FromInline'/>" +
                                  proto("FromExtern", "<WorldInfo/>")));
  auto path = files.path("library.x3d");
  if (!path.starts_with('/')) path.insert(path.begin(), '/');
  const auto url = "file://" + path;
  const auto main = scene("<Inline DEF='Included' url='&quot;" + url + "&quot;'/>" +
                          external("Library", url + "#FromExtern"));
  const auto allowed = parseDocument(main, Encoding::XML, files.path());
  CHECK(allowed.inlineWarnings.empty());
  CHECK(allowed.protoWarnings.empty());
  REQUIRE(allowed.scene.expandedInlineScenes.size() == 1);
  CHECK(allowed.scene.expandedInlineScenes.begin()->second->resolve("FromInline"));

  const auto denied = parseDocument(main, Encoding::XML, files.path("nested"));
  CHECK(denied.inlineWarnings.size() == 1);
  CHECK(denied.protoWarnings.size() == 1);
}

TEST_CASE("asset policy: URL resolution retains authority query and significant path segments") {
  using asset_document_detail::resolveUrl;
  CHECK(resolveUrl("../p.x3d?rev=2", "memory://host/a/b") == "memory://host/a/p.x3d?rev=2");
  CHECK(resolveUrl("/p.x3d", "memory://host/a") == "memory://host/p.x3d");
  CHECK(resolveUrl("//other/p.x3d", "memory://host/a") == "memory://other/p.x3d");
  CHECK(resolveUrl("urn:example:Proto", "memory://host/a") == "urn:example:Proto");
  CHECK(resolveUrl("a//b.x3d", "memory://host") == "memory://host/a//b.x3d");
  CHECK(resolveUrl("p.x3d", "/") == "/p.x3d");
  CHECK(resolveUrl("/leaf.x3d", "//host/parent") == "//host/leaf.x3d");
  CHECK(resolveUrl("/leaf.x3d", "//host") == "//host/leaf.x3d");
  CHECK(resolveUrl("/leaf.x3d", "//host?query=/unrelated") == "//host/leaf.x3d");
  CHECK(resolveUrl("/leaf.x3d", "/local/tree") == "/leaf.x3d");
  // A Windows drive is a directory, not a one-letter URL scheme.
  CHECK(resolveUrl("tex.png", "D:\\models") == "D:\\models/tex.png");
  CHECK(resolveUrl("../tex.png", "C:/scenes/a") == "C:/scenes/tex.png");
}

TEST_CASE("asset policy: explicit empty opposite policies reject without default fallback") {
  Calls calls;
  const auto assets = memory({
      {"memory://tree/proto.x3d", scene(proto("P", "<Box/>") +
          "<Inline url='&quot;forbidden.x3d&quot;'/>")},
      {"memory://tree/inline.x3d", scene(external("P", "forbidden.x3d#P"))}}, calls);
  const auto p = protoResolverFrom(assets, Encoding::Unknown, x3d::runtime::InlineResolver{});
  REQUIRE(p({"proto.x3d#P"}, "memory://tree") != nullptr);
  const auto i = inlineResolverFrom(assets, Encoding::Unknown, ProtoDeclarationResolver{});
  REQUIRE(i({"inline.x3d"}, "memory://tree") != nullptr);
  CHECK(calls == Calls{{"memory://tree/proto.x3d", AssetKind::ExternProto},
                      {"memory://tree/inline.x3d", AssetKind::Inline}});
}

TEST_CASE("asset policy: a pending EXTERNPROTO makes its Inline parent pending") {
  Calls calls;
  AssetResolver assets = [&](const std::string &url, AssetKind kind) {
    calls.emplace_back(url, kind);
    if (kind == AssetKind::ExternProto) return AssetResult::makePending();
    const auto text = scene(external("Slow", "slow.x3d#Slow"));
    return AssetResult::makeReady({text.begin(), text.end()});
  };
  const auto pair = assetResolversFrom(assets);
  auto doc = parseDocument(scene(
      "<Inline url='&quot;parent.x3d&quot; &quot;forbidden-fallback.x3d&quot;'/>") ,
      Encoding::XML, "memory://tree", pair.proto, pair.inlineScene);
  CHECK(doc.inlineWarnings.empty());
  CHECK(doc.scene.pendingInlines.size() == 1);
  CHECK(calls == Calls{{"memory://tree/parent.x3d", AssetKind::Inline},
                      {"memory://tree/slow.x3d", AssetKind::ExternProto}});
}

TEST_CASE("asset policy: a pending top-level EXTERNPROTO makes the load pending") {
  Calls calls;
  bool arrived = false;
  AssetResolver assets = [&](const std::string &url, AssetKind kind) {
    calls.emplace_back(url, kind);
    if (!arrived) return AssetResult::makePending();
    const auto text = scene(proto("Slow", "<Transform><Shape><Box/></Shape></Transform>"));
    return AssetResult::makeReady({text.begin(), text.end()});
  };
  const auto pair = assetResolversFrom(assets);
  CHECK_THROWS_AS(pair.proto({"slow.x3d#Slow", "forbidden-fallback.x3d#Slow"},
                             "memory://tree"), ProtoPendingError);
  calls.clear();
  const auto text = scene(
      "<ExternProtoDeclare name='Slow' url='&quot;slow.x3d#Slow&quot;'/>"
      "<ProtoInstance DEF='A' name='Slow'/><ProtoInstance name='Slow'/>");
  auto first = loadDocument(text, Encoding::XML, "memory://tree", pair.proto, pair.inlineScene);
  CHECK(first.status == LoadResult::Status::Pending);
  CHECK(std::string(loadStatusName(first.status)) == "pending");
  CHECK(first.message.find("memory://tree/slow.x3d") != std::string::npos);
  CHECK(first.document.protoWarnings.empty());
  CHECK(first.document.scene.pendingExternProtos ==
        std::vector<std::string>{"memory://tree/slow.x3d"});
  CHECK(first.document.scene.expandedSources.empty());
  // Each instance asks; no fallback candidate is tried while one is pending.
  CHECK(calls == Calls{{"memory://tree/slow.x3d", AssetKind::ExternProto},
                      {"memory://tree/slow.x3d", AssetKind::ExternProto}});
  arrived = true;
  auto second = loadDocument(text, Encoding::XML, "memory://tree", pair.proto, pair.inlineScene);
  CHECK(second.ok());
  CHECK(second.document.protoWarnings.empty());
  CHECK(second.document.scene.pendingExternProtos.empty());
  CHECK(second.document.scene.expandedSources.size() == 2);
  CHECK(second.document.scene.defs.count("A") == 1);
}

TEST_CASE("asset policy: empty captured source base does not inherit a later importer") {
  Calls calls;
  const auto pair = assetResolversFrom(memory({
      {"protos.x3d", scene(proto("P", "<Inline url='&quot;child.x3d&quot;'/>") )},
      {"child.x3d", scene("<Box/>")}}, calls));
  const auto cached = pair.proto({"protos.x3d#P"}, "");
  REQUIRE(cached != nullptr);
  REQUIRE(cached->sourceBaseUrl.has_value());
  CHECK(cached->sourceBaseUrl->empty());
  const auto doc = parseDocument(scene(external("P", "cached")), Encoding::XML,
      "memory://unrelated/importer", [cached](const auto &, const auto &) { return cached; },
      pair.inlineScene);
  CHECK(doc.inlineWarnings.empty());
  CHECK(calls == Calls{{"protos.x3d", AssetKind::ExternProto}, {"child.x3d", AssetKind::Inline}});
}

TEST_CASE("asset policy: URL normalization preserves directory ends and query fragment bytes") {
  using asset_document_detail::normalizeUrl;
  using asset_document_detail::resolveUrl;
  const std::vector<std::pair<std::string, std::string>> cases = {
      {"memory://host/parent/child/.", "memory://host/parent/child/"},
      {"memory://host/parent/child/..", "memory://host/parent/"},
      {"memory://host/.", "memory://host/"},
      {"memory://host/..", "memory://host/"},
      {"memory://host/child/../..", "memory://host/"},
      {"/.", "/"}, {"/..", "/"}, {"/child/..", "/"},
      {"child/.", "child/"}, {"child/..", "./"},
      {".", "./"}, {"..", "../"}, {"../..", "../../"},
      {"//host/parent/child/.", "//host/parent/child/"},
      {"//host/parent/child/..", "//host/parent/"},
      {"//host/..", "//host/"},
      {"//host?query=/a/../b", "//host?query=/a/../b"},
      {"//host#fragment/a/../b", "//host#fragment/a/../b"},
      {"//host?query=/a/../b#fragment/./c", "//host?query=/a/../b#fragment/./c"},
      {"//host/child/.?query=/a/../b#fragment/./c", "//host/child/?query=/a/../b#fragment/./c"},
      {"memory://host/child/..?query=/a/../b#fragment/./c", "memory://host/?query=/a/../b#fragment/./c"},
      {"child/.#fragment/../?query=/a/../b", "child/#fragment/../?query=/a/../b"},
      {"urn:example:a/../b?query=/x/../y#fragment/./z", "urn:example:a/../b?query=/x/../y#fragment/./z"}};
  for (const auto &bound_ : cases) { const auto &source = std::get<0>(bound_); const auto &expected = std::get<1>(bound_); // named, not bound: clang 14 cannot capture structured bindings
    CAPTURE(source);
    CHECK(normalizeUrl(source) == expected);
  }
  CHECK(resolveUrl("child/.", "memory://host/parent") == "memory://host/parent/child/");
  CHECK(resolveUrl("child/..", "memory://host/parent") == "memory://host/parent/");
  CHECK(resolveUrl("//host?query=/a/../b", "") == "//host?query=/a/../b");
}

TEST_CASE("asset policy: fetched directory URLs give nested Inline its exact source directory") {
  struct Case { std::string raw, base, fetched, leaf; };
  const std::vector<Case> cases = {
      {"child/.", "memory://host/parent", "memory://host/parent/child/", "memory://host/parent/child/leaf.x3d"},
      {"child/..", "memory://host/parent", "memory://host/parent/", "memory://host/parent/leaf.x3d"},
      {".", "memory://host", "memory://host/", "memory://host/leaf.x3d"},
      {"/..", "memory://host/parent", "memory://host/", "memory://host/leaf.x3d"},
      {"child/..", "", "./", "leaf.x3d"},
      {"/child/..", "", "/", "/leaf.x3d"},
      {"//host?query=/a/../b", "", "//host?query=/a/../b", "//host/leaf.x3d"},
      {"//host/parent/child/..", "", "//host/parent/", "//host/parent/leaf.x3d"}};
  for (const auto &item : cases) {
    for (const bool throughProto : {false, true}) {
      CAPTURE(item.raw);
      CAPTURE(item.base);
      CAPTURE(throughProto);
      Calls calls;
      const std::string body = "<Inline url='&quot;leaf.x3d&quot;'/>";
      const auto pair = assetResolversFrom(memory({
          {item.fetched, scene(throughProto ? proto("P", body) : body)},
          {item.leaf, scene("<Box/>")}}, calls));
      if (throughProto) {
        const auto doc = parseDocument(scene(external("P", item.raw + "#P")),
            Encoding::XML, item.base, pair.proto, pair.inlineScene);
        CHECK(doc.protoWarnings.empty());
        CHECK(doc.inlineWarnings.empty());
        CHECK(doc.scene.expandedInlineScenes.size() == 1);
      } else {
        const auto loaded = pair.inlineScene({item.raw}, item.base);
        REQUIRE(loaded != nullptr);
        CHECK(loaded->expandedInlineScenes.size() == 1);
      }
      CHECK(calls == Calls{{item.fetched, throughProto ? AssetKind::ExternProto : AssetKind::Inline},
                          {item.leaf, AssetKind::Inline}});
    }
  }
}

TEST_CASE("asset policy: rooted Inline URLs keep scheme-relative source authority") {
  for (const auto &source : {"//host/parent/library.x3d", "//host"}) {
    Calls calls;
    const auto pair = assetResolversFrom(memory({
        {source, scene("<Inline url='&quot;/leaf.x3d&quot;'/>")},
        {"//host/leaf.x3d", scene("<Box/>")}}, calls));
    const auto loaded = pair.inlineScene({source}, "");
    REQUIRE(loaded != nullptr);
    CHECK(loaded->expandedInlineScenes.size() == 1);
    CHECK(calls == Calls{{source, AssetKind::Inline},
                        {"//host/leaf.x3d", AssetKind::Inline}});
  }
}
