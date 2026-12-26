// Register a printed emblem on a 120 mm woven label. The cloth repeats
// every 20 mm, the emblem once. Inspect baked UVs as the print head shifts.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;
namespace {
constexpr auto label = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape><Appearance>
    <MultiTexture mode='"MODULATE" "ADD"'>
      <PixelTexture image="2 1 1 0x63 0x91"/>
      <PixelTexture image="2 1 1 0x00 0xff"/>
    </MultiTexture>
    <MultiTextureTransform DEF="Layers">
      <TextureTransform DEF="Cloth" scale="6 1"/>
      <TextureTransform DEF="Print" translation="0.025 0"/>
    </MultiTextureTransform>
  </Appearance>
  <IndexedFaceSet coordIndex="0 1 2 3 -1">
    <Coordinate point="0 0 0  0.12 0 0  0.12 0.03 0  0 0.03 0"/>
    <TextureCoordinate point="0 0  1 0  1 1  0 1"/>
  </IndexedFaceSet>
  </Shape>
</Scene></X3D>)";
}

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(label, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 1)
    throw std::runtime_error("expected one label");
  const auto id = frame.added.front();
  const auto inspect = [&](double shiftMm, double repeats) {
    const auto &item = session->extractor().item(id);
    if (!item.mesh || item.material.textures.size() != 2)
      throw std::runtime_error("missing textile stages");
    for (int stage : {0, 1}) {
      const auto channel = item.material.textures[stage].channel;
      const auto &uv = item.mesh->texcoordSets.at(channel);
      if (uv.empty())
        throw std::runtime_error("missing texture coordinates");
      const auto [left, right] = std::minmax_element(
          uv.begin(), uv.end(), [](auto a, auto b) { return a.x < b.x; });
      const double count = right->x - left->x;
      const double phaseMm = 120.0 * left->x / count;
      if (!(std::abs(count - (stage ? repeats : 6.0)) < 1e-5 &&
            std::abs(phaseMm - (stage ? shiftMm : 0.0)) < 1e-4))
        throw std::runtime_error("unexpected fabric or ink registration");
      if (stage)
        std::cout << "Ink repeats " << count << ", UV phase " << phaseMm
                  << " mm\n";
    }
  };
  inspect(3, 1);
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  if (ctx.writeField(defs.at("Print").get(), "translation",
                     x3d::core::SFVec2f{0, 0}) != sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not realign print");
  session->tick(1);
  if (session->delta().updatedGeometry != std::vector{id})
    throw std::runtime_error("missing UV upload after registration");
  inspect(0, 1);

  // A single transform applies to every stage. Removing the identity
  // transform to save space accidentally tiles the emblem six times.
  if (ctx.writeField(defs.at("Layers").get(), "textureTransform",
                     x3d::core::MFNode{defs.at("Cloth")}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not simplify layers");
  session->tick(2);
  session->delta();
  inspect(0, 6);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Label inspection failed: " << e.what() << '\n';
  return 1;
}
