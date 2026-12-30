// ParseLimits work budgets, cancellation and the per-parse file cache
// (ADR-0099).
#include "AssetDocumentResolvers.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

using namespace x3d::codec;

namespace {

struct Files {
  std::filesystem::path dir = std::filesystem::temp_directory_path() /
      ("x3d-parse-budget-" +
       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  Files() { std::filesystem::create_directory(dir); }
  ~Files() {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
  }
  std::string put(const std::string &name, const std::string &bytes) {
    auto path = dir / name;
    std::ofstream(path, std::ios::binary) << bytes;
    return path.string();
  }
};

// P0 is a Group; each later PROTO instances the previous one four times, so
// one instance of P<levels> expands to 4^levels groups.
std::string protoBomb(int levels) {
  std::string text = "<X3D version='4.0'><Scene>"
                     "<ProtoDeclare name='P0'><ProtoBody><Group/></ProtoBody></ProtoDeclare>";
  for (int i = 1; i <= levels; ++i) {
    const auto prev = "<ProtoInstance name='P" + std::to_string(i - 1) + "'/>";
    text += "<ProtoDeclare name='P" + std::to_string(i) + "'><ProtoBody><Group>" + prev + prev +
            prev + prev + "</Group></ProtoBody></ProtoDeclare>";
  }
  return text + "<ProtoInstance name='P" + std::to_string(levels) + "'/></Scene></X3D>";
}

template <class F> std::string limitError(F &&parse) {
  try {
    parse();
  } catch (const x3d::OperationCancelled &) {
    return "cancelled";
  } catch (const x3d::ParseResourceLimitError &e) {
    return e.what();
  }
  return "";
}

} // namespace

TEST_CASE("parse budget: a PROTO bomb stops at maxNodes and maxProtoInstances") {
  // 262,144 leaf groups if unbounded. Each limit error names the counter that
  // fired, so the parse stopped at that count rather than finishing the bomb.
  const auto bomb = protoBomb(9);
  ParseLimits nodes;
  nodes.maxNodes = 10'000;
  CHECK(limitError([&] { (void)parseDocument(bomb, Encoding::XML, "", localFileProtoResolver,
                                              localFileInlineResolver, "", nodes); })
            .find("maxNodes") != std::string::npos);
  ParseLimits instances;
  instances.maxProtoInstances = 1'000;
  CHECK(limitError([&] { (void)parseDocument(bomb, Encoding::XML, "", localFileProtoResolver,
                                              localFileInlineResolver, "", instances); })
            .find("maxProtoInstances") != std::string::npos);

  auto small = parseDocument(protoBomb(2));
  CHECK(small.parseStats.protoInstances == 1 + 4 + 16);
  CHECK(small.parseStats.nodes >= 1 + 4 + 16);
}

TEST_CASE("parse budget: maxClonedFieldBytes bounds the data PROTO instances copy") {
  // 100 points are 1200 bytes; ten instances copy them ten times.
  std::string points;
  for (int i = 0; i < 100; ++i) points += "0 0 0 ";
  const auto scene = [&](const std::string &interface, const std::string &body,
                         const std::string &instance) {
    std::string text = "<X3D version='4.0'><Scene><ProtoDeclare name='P'>" + interface +
                       "<ProtoBody>" + body + "</ProtoBody></ProtoDeclare>";
    for (int i = 0; i < 10; ++i) text += instance;
    return text + "</Scene></X3D>";
  };
  const auto copies = [&](const std::string &text) {
    const auto doc = parseDocument(text, Encoding::XML);
    CHECK(doc.parseStats.clonedFieldBytes >= 10 * 1200);
    ParseLimits limits;
    limits.maxClonedFieldBytes = 5 * 1200;
    CHECK(limitError([&] {
            parseDocument(text, Encoding::XML, "", localFileProtoResolver, {}, "", limits);
          }).find("maxClonedFieldBytes") != std::string::npos);
  };
  // Body data, a value forwarded through IS, and an unconnected interface field.
  copies(scene("", "<PointSet><Coordinate point='" + points + "'/></PointSet>",
               "<ProtoInstance name='P'/>"));
  const std::string field =
      "<ProtoInterface><field name='p' type='MFVec3f' accessType='inputOutput' value='" + points +
      "'/></ProtoInterface>";
  copies(scene(field,
               "<PointSet><Coordinate><IS><connect nodeField='point' protoField='p'/></IS>"
               "</Coordinate></PointSet>",
               "<ProtoInstance name='P'/>"));
  copies(scene(field, "<Group/>", "<ProtoInstance name='P'/>"));
}

TEST_CASE("parse budget: an Inline fan-out reads its file once and counts each load") {
  Files files;
  files.put("leaf.x3d", "<X3D version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>");
  std::string body;
  for (int i = 0; i < 2'000; ++i) body += "<Inline url='\"leaf.x3d\"'/>";
  const auto top = files.put("top.x3d", "<X3D version='4.0'><Scene>" + body + "</Scene></X3D>");

  auto doc = parseFile(top);
  CHECK(doc.parseStats.inlineLoads == 2'000);
  CHECK(doc.parseStats.fileReads == 2); // top.x3d and one read of leaf.x3d
  REQUIRE(doc.scene.rootNodes.size() == 2'000);
  CHECK(doc.scene.rootNodes[0] != doc.scene.rootNodes[1]); // each load has its own nodes

  ParseLimits limits;
  limits.maxInlineLoads = 100;
  CHECK(limitError([&] { (void)parseFile(top, "", limits); }).find("maxInlineLoads") !=
        std::string::npos);
  const auto result = loadFile(top, "", limits);
  CHECK(result.status == LoadResult::Status::LimitExceeded);
}

TEST_CASE("parse budget: an asset-backed Inline fan-out calls the resolver once") {
  int calls = 0;
  const std::string leaf = "<X3D version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
  const auto loaders = assetResolversFrom(
      [&](const std::string &, x3d::runtime::extract::AssetKind) {
        ++calls;
        return x3d::runtime::extract::AssetResult::makeReady(
            std::vector<std::uint8_t>(leaf.begin(), leaf.end()));
      },
      Encoding::XML);
  std::string body;
  for (int i = 0; i < 2'000; ++i) body += "<Inline url='\"leaf.x3d\"'/>";
  const std::string top = "<X3D version='4.0'><Scene>" + body + "</Scene></X3D>";
  auto doc = parseDocument(top, Encoding::XML, "https://example.test/", loaders.proto,
                           loaders.inlineScene);
  CHECK(calls == 1);
  CHECK(doc.parseStats.inlineLoads == 2'000);
  CHECK(doc.scene.expandedInlineScenes.size() == 2'000);

  ParseLimits limits;
  limits.maxInlineLoads = 100;
  CHECK(limitError([&] { (void)parseDocument(top, Encoding::XML, "https://example.test/",
                                              loaders.proto, loaders.inlineScene, "", limits); })
            .find("maxInlineLoads") != std::string::npos);
}

TEST_CASE("parse budget: maxFieldElements bounds a field value") {
  const std::string text = "<X3D version='4.0'><Scene><Shape><PointSet><Coordinate "
                           "point='0 0 0 1 0 0 0 1 0 1 1 0'/></PointSet></Shape></Scene></X3D>";
  ParseLimits limits;
  limits.maxFieldElements = 6;
  CHECK(limitError([&] { (void)parseDocument(text, Encoding::XML, "", localFileProtoResolver,
                                              localFileInlineResolver, "", limits); })
            .find("maxFieldElements") != std::string::npos);
  // A single value that cannot be read counts too.
  CHECK(limitError([&] { (void)parseDocument("<X3D version='4.0'><Scene><Transform scale='x 1 1 1 1 1 1 1'/></Scene></X3D>",
                                              Encoding::XML, "", localFileProtoResolver,
                                              localFileInlineResolver, "", limits); })
            .find("maxFieldElements") != std::string::npos);
  limits.maxFieldElements = 12;
  CHECK_NOTHROW((void)parseDocument(text, Encoding::XML, "", localFileProtoResolver,
                                    localFileInlineResolver, "", limits));
}

TEST_CASE("parse budget: a set cancel flag or a passed deadline stops the parse") {
  const auto bomb = protoBomb(3);
  std::atomic<bool> cancel{true};
  ParseLimits cancelled;
  cancelled.budget.cancel = &cancel;
  CHECK(limitError([&] { (void)parseDocument(bomb, Encoding::XML, "", localFileProtoResolver,
                                              localFileInlineResolver, "", cancelled); }) ==
        "cancelled");
  const auto result = loadDocument(bomb, Encoding::XML, "", cancelled);
  CHECK(result.status == LoadResult::Status::Cancelled);
  CHECK(std::string(loadStatusName(result.status)) == "cancelled");

  ParseLimits late;
  late.budget.deadline = std::chrono::steady_clock::now() - std::chrono::seconds(1);
  CHECK(limitError([&] { (void)parseDocument(bomb, Encoding::XML, "", localFileProtoResolver,
                                              localFileInlineResolver, "", late); }) ==
        "cancelled");

  cancel = false;
  CHECK_NOTHROW((void)parseDocument(bomb, Encoding::XML, "", localFileProtoResolver,
                                    localFileInlineResolver, "", cancelled));
}
