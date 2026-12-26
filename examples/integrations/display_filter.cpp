// Proof a neutral-density overlay for a backlit sign in a glTF mock-up.
// Check the X3D preview's alpha approximation at two different thicknesses.
#include "x3d/sdk.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

int main() {
  // The embedded buffer holds a single triangle with unit legs.
  std::string model = R"({
    "asset":{"version":"2.0"},
    "extensionsUsed":["KHR_materials_volume","KHR_materials_transmission"],
    "buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA"}],
    "bufferViews":[{"buffer":0,"byteLength":36}],
    "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}],
    "materials":[{"pbrMetallicRoughness":{"metallicFactor":0},"extensions":{
      "KHR_materials_transmission":{"transmissionFactor":1},
      "KHR_materials_volume":{"thicknessFactor":0.002,"attenuationDistance":0.002,
                             "attenuationColor":[0.5,0.5,0.5]}}}],
    "meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],
    "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0
  })";
  auto loaded = sdk::importGltf(
      {reinterpret_cast<const std::uint8_t *>(model.data()), model.size()},
      "filter.gltf", "", {});
  auto &glass = loaded.scene.materials.at(0);
  if (loaded.report.warnings.empty() || loaded.report.emit.warnings.empty() ||
      glass.thickness != 0.002f || glass.transmission != 1)
    return 1;
  for (int mm : {2, 4, 0}) {
    glass.thickness = mm / 1000.f;
    auto preview =
        sdk::RuntimeSession::create(sdk::importer::emitDocument(loaded.scene));
    auto frame = preview->fullSnapshot();
    if (frame.added.size() != 1)
      return 1;
    const auto &m = preview->extractor().item(frame.added.front()).material;
    // At index 1.5 each interface reflects 4%. A zero-thickness film
    // keeps both interface losses but has no volume absorption.
    const double expected = mm == 2 ? 0.4608 : mm == 4 ? 0.2304 : 0.9216;
    std::cout << mm << " mm overlay, " << 100 * m.transparency
              << "% preview background\n";
    if (m.alphaMode != sdk::AlphaMode::Blend ||
        !(std::abs(m.transparency - expected) < 1e-5))
      return 1;
  }
  return 0;
}
