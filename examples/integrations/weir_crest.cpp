// A water-level dashboard loads a crest profile from a versioned survey.
// A model header alone cannot establish where the first overflow occurs.
#include "x3d/sdk.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

int main() {
  constexpr auto basin = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="0 3.5 0"><Inline url='"latest.gltf"'/></Transform>
  </Scene></X3D>)";
  const std::string profile = R"({
    "asset":{"version":"2.0"},"buffers":[{"byteLength":36,"uri":"crest.bin"}],
    "bufferViews":[{"buffer":0,"byteLength":36}],
    "accessors":[{"bufferView":0,"componentType":5126,"type":"VEC3","count":3,
                  "min":[0,0.75,0],"max":[4,1.25,0]}],
    "meshes":[{"primitives":[{"attributes":{"POSITION":0},"mode":3}]}],
    "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0})";
  std::vector<std::uint8_t> samples;
  for (float value : {0.f, 1.f, 0.f, 2.f, .75f, 0.f, 4.f, 1.25f, 0.f})
    for (int shift = 0; shift < 32; shift += 8)
      samples.push_back(static_cast<std::uint8_t>(
          std::bit_cast<std::uint32_t>(value) >> shift));

  bool ready = false;
  int headers = 0;
  auto loaders = sdk::assetResolversWithGltf(
      [&](const std::string &url, sdk::AssetKind kind) {
        if (kind != sdk::AssetKind::Inline)
          return sdk::AssetResult::makeFailed();
        if (url == "memory://basin/latest.gltf") {
          ++headers;
          return sdk::AssetResult::makeReady({profile.begin(), profile.end()},
                                             "memory://basin/v6/weir.gltf");
        }
        if (url == "memory://basin/v6/crest.bin")
          return ready ? sdk::AssetResult::makeReady(samples)
                       : sdk::AssetResult::makePending();
        return sdk::AssetResult::makeFailed();
      });
  sdk::SessionOptions opts;
  opts.baseUrl = "memory://basin";
  opts.inlineResolver = loaders.inlineScene;
  auto doc = sdk::parseDocument(basin, sdk::Encoding::XML, opts.baseUrl,
                                loaders.proto, loaders.inlineScene);
  auto session = sdk::RuntimeSession::create(std::move(doc), std::move(opts));
  if (!session->fullSnapshot().added.empty() ||
      session->scene().pendingInlines.size() != 1)
    return 1;
  ready = true;
  session->tick(1);
  auto frame = session->fullSnapshot();
  if (frame.added.size() != 1 || headers < 2)
    return 1;
  const auto &item = session->extractor().item(frame.added.front());
  if (!item.mesh || item.mesh->indices.size() != 4)
    return 1;
  x3d::core::SFVec3f low{0, 100, 0};
  for (auto p : item.mesh->positions) {
    auto station = item.worldTransform.transformPoint(p);
    if (station.y < low.y)
      low = station;
  }
  double head = 4.4 - low.y;
  std::cout << headers << " header reads, overflow at station " << low.x
            << " m, depth " << head * 1000 << " mm\n";
  return low.x == 2 && std::abs(head - .15) < 1e-6 ? 0 : 1;
}
