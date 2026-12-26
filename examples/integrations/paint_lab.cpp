// Decide whether a GLB preview can distinguish two lacquer swatches.
// Same pigment and gloss exponent, different specular tint. A metallic
// reference swatch tests what survives the native metallic-roughness path.
#include "x3d/import.hpp"
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;
namespace {
constexpr auto samples = R"(<X3D profile="Full" version="4.0"><Scene>
  <Transform translation="-1 0 0"><Shape><Appearance>
    <Material diffuseColor="0.3 0.1 0.1" shininess="0.234375" specularColor="0.8 0.1 0.1"/>
  </Appearance><Box DEF="Chip" size="0.8 0.8 0.01"/></Shape></Transform>
  <Shape><Appearance>
    <Material diffuseColor="0.3 0.1 0.1" shininess="0.234375" specularColor="0.1 0.1 0.8"/>
  </Appearance><Box USE="Chip"/></Shape>
  <Transform translation="1 0 0"><Shape><Appearance>
    <PhysicalMaterial baseColor="0.3 0.1 0.1" roughness="0.2" metallic="0.85"/>
  </Appearance><Box USE="Chip"/></Shape></Transform>
</Scene></X3D>)";

std::array<sdk::MaterialDesc, 3> rack(sdk::RuntimeSession &session,
                                      const sdk::RenderDelta &frame) {
  if (frame.truncated || frame.added.size() != 3)
    throw std::runtime_error("incomplete sample rack");
  std::array<sdk::MaterialDesc, 3> finishes;
  std::array<bool, 3> seen{};
  for (auto id : frame.added) {
    const auto &item = session.extractor().item(id);
    const auto slot = std::lround(item.worldTransform.transformPoint({}).x) + 1;
    if (std::exchange(seen.at(slot), true))
      throw std::runtime_error("duplicate panel");
    finishes.at(slot) = item.material;
  }
  return finishes;
}
} // namespace

int main() try {
  auto source = sdk::RuntimeSession::create(
      sdk::parseDocument(samples, sdk::Encoding::XML));
  const auto frame = source->fullSnapshot();
  const auto original = rack(*source, frame);
  if (original[0].model != sdk::MaterialModel::Phong ||
      original[1].model != sdk::MaterialModel::Phong ||
      original[0].phong.specular == original[1].phong.specular)
    throw std::runtime_error("expected distinct lacquer tints");

  sdk::GltfWriteReport report;
  const auto glb = sdk::writeGlb(source->extractor(), frame.added, {}, &report);
  const auto *bytes = reinterpret_cast<const std::uint8_t *>(glb.data());
  auto imported = sdk::importGltf({bytes, glb.size()}, "finishes.glb", "", {});
  auto preview = sdk::RuntimeSession::create(std::move(imported.document));
  const auto copy = rack(*preview, preview->fullSnapshot());
  for (std::size_t i = 0; i < copy.size(); ++i) {
    const auto &p = copy[i].physical;
    // A Blinn exponent of 30 converts to (2 / (30 + 2))^(1/4) = 0.5.
    if (copy[i].model != sdk::MaterialModel::Physical ||
        p.baseColor != x3d::core::SFColor{0.3f, 0.1f, 0.1f} ||
        !(std::abs(p.roughness - (i == 2 ? 0.2 : 0.5)) < 1e-5 &&
          std::abs(p.metallic - (i == 2 ? 0.85 : 0.0)) < 1e-5))
      throw std::runtime_error("preview changed a mapped finish parameter");
  }
  std::cout << "3 samples, " << report.materials
            << " GLB materials. Lacquer roughness "
            << copy[0].physical.roughness << ", control metallic "
            << copy[2].physical.metallic << "\n"
            << (copy[0].physical == copy[1].physical
                    ? "Identical PBR factors. Retain the X3D tint references."
                    : "Distinct lacquer factors.")
            << '\n';
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Paint preview failed: " << error.what() << '\n';
  return 1;
}
