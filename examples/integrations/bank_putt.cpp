// A miniature golf replay drops redundant samples to fit a handheld
// reader's coordinate budget while retaining the bounce off the rail.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto round = R"(<X3D profile="Full" version="4.0"><Scene>
    <Inline DEF="Putt" load="false" url='"dense.x3d" "turns.x3d"'/>
  </Scene></X3D>)";
  const std::string dense = "0 0 0  1.5 0 2  3 0 4  4.5 0 2  6 0 0";
  const std::string turns = "0 0 0  3 0 4  6 0 0";
  int reads = 0;
  auto shots = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        if (kind != sdk::AssetKind::Inline ||
            (url != "dense.x3d" && url != "turns.x3d"))
          return sdk::AssetResult::makeFailed();
        ++reads;
        const bool full = url == "dense.x3d";
        const auto xml = R"(<X3D profile="Full" version="4.0"><Scene>
        <Shape><LineSet vertexCount=")" +
                         std::to_string(full ? 5 : 3) +
                         R"("><Coordinate point=")" + (full ? dense : turns) +
                         R"("/></LineSet></Shape></Scene></X3D>)";
        return sdk::AssetResult::makeReady({xml.begin(), xml.end()});
      });
  sdk::SessionOptions options;
  options.parseLimits.maxFieldElements = 12;
  options.inlineResolver = shots.inlineScene;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(round, sdk::Encoding::XML, "", shots.proto,
                         shots.inlineScene),
      options);
  auto *putt = session->scene().defs.at("Putt").get();
  if (reads || session->context().writeField(putt, "load", true) !=
                   sdk::FieldWriteResult::Ok)
    return 1;
  session->tick(0);
  const auto &errors = session->document().inlineWarnings;
  if (reads != 1 || errors.size() != 1 ||
      errors.front().kind != sdk::InlineWarning::Kind::LoadError ||
      errors.front().detail.find("maxFieldElements") == std::string::npos ||
      !session->fullSnapshot().added.empty())
    return 1;
  if (session->context().writeField(putt, "url",
                                    x3d::core::MFString{"turns.x3d"}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  session->tick(.5);
  const auto frame = session->delta();
  if (frame.added.size() != 1 || reads != 2)
    return 1;
  const auto &mesh = session->extractor().item(frame.added[0]).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Lines ||
      mesh->indices.size() != 4)
    return 1;
  double distance = 0;
  for (std::size_t i = 0; i < 4; i += 2) {
    auto a = mesh->positions.at(mesh->indices[i]),
         b = mesh->positions.at(mesh->indices[i + 1]);
    distance += std::hypot(a.x - b.x, a.z - b.z);
  }
  std::cout << reads << " reads, " << distance << " m putt including bank, "
            << mesh->indices.size() / 2 << " segments\n";
  return std::abs(distance - 10) < 1e-5 ? 0 : 1;
}
