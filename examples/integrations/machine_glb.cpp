// Send a milling vise to a glTF viewer. Check the jaw opening on the
// reloaded model before handing the GLB to the operator.
#include "x3d/import.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <cstdint>
#include <exception>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

namespace {
constexpr auto vise = R"(<X3D profile="Full" version="4.0">
  <head><unit category="length" name="millimetre" conversionFactor="0.001"/></head>
  <Scene>
    <Transform translation="0 -10 0">
      <Shape DEF="Base">
        <Appearance><PhysicalMaterial baseColor="0.03 0.12 0.5" metallic="0"/></Appearance>
        <Box size="160 20 100"/>
      </Shape>
    </Transform>
    <Transform translation="-42 15 0">
      <Shape DEF="Jaw">
        <Appearance><PhysicalMaterial baseColor="0.6 0.6 0.6" metallic="1" roughness="0.25"/></Appearance>
        <Box size="20 30 100"/>
      </Shape>
    </Transform>
    <Transform translation="42 15 0"><Shape USE="Jaw"/></Transform>
  </Scene>
</X3D>)";

bool near(float a, float b) { return std::abs(a - b) < 1e-5f; }

// glTF stores metres. Identify each part by placement, independent of the
// node names and order chosen by the importer.
float openingMm(sdk::RuntimeSession &session) {
  auto &ex = session.extractor();
  const auto frame = session.fullSnapshot();
  sdk::Aabb base, left, right;
  for (const auto id : frame.added) {
    const auto &part = ex.item(id);
    const auto box = ex.localBounds(id).transformed(part.worldTransform);
    if (box.empty || part.material.model != sdk::MaterialModel::Physical)
      throw std::runtime_error("missing part geometry or physical material");
    const auto &finish = part.material.physical;
    if (box.center().y < 0) {
      if (!near(box.size().x, 0.160f) || !near(finish.baseColor.b, 0.5f) ||
          !near(finish.metallic, 0))
        throw std::runtime_error("incorrect base width or paint");
      base = box;
    } else {
      if (!near(box.size().x, 0.020f) || !near(finish.metallic, 1) ||
          !near(finish.roughness, 0.25f))
        throw std::runtime_error("incorrect jaw thickness or steel finish");
      (box.center().x < 0 ? left : right) = box;
    }
  }
  if (frame.added.size() != 3 || base.empty || left.empty || right.empty ||
      !near(left.min.y, base.max.y) || !near(right.min.y, base.max.y))
    throw std::runtime_error("expected two jaws seated on the base");
  return (right.min.x - left.max.x) * 1000;
}
} // namespace

int main(int argc, char **argv) try {
  if (argc > 2)
    throw std::runtime_error("usage: x3d_integration_machine_glb [output.glb]");

  auto source =
      sdk::RuntimeSession::create(sdk::parseDocument(vise, sdk::Encoding::XML));
  sdk::GltfWriteReport report;
  const auto snapshot = source->fullSnapshot();
  const auto glb =
      sdk::writeGlb(source->extractor(), snapshot.added, {}, &report);
  if (report.nodes != 3 || report.meshes != 2 || report.materials != 2)
    throw std::runtime_error(
        "expected two instances of one jaw mesh and one base");

  const auto *data = reinterpret_cast<const std::uint8_t *>(glb.data());
  auto imported = sdk::importGltf({data, glb.size()}, "vise.glb", "", {});
  auto restored = sdk::RuntimeSession::create(std::move(imported.document));
  const float gap = openingMm(*restored);
  constexpr float stockMm = 62;
  std::cout << report.nodes << " parts, " << report.meshes << " meshes, "
            << glb.size() << " GLB bytes\nJaw opening " << gap
            << " mm, clearance for " << stockMm << " mm stock " << gap - stockMm
            << " mm\n";
  if (!(std::abs(gap - 64) < 0.01f))
    throw std::runtime_error("jaw opening outside 64 +/- 0.01 mm");

  if (argc == 2) {
    std::ofstream output(argv[1], std::ios::binary);
    output.write(glb.data(), static_cast<std::streamsize>(glb.size()));
    output.close();
    if (!output)
      throw std::runtime_error(std::string("could not write ") + argv[1]);
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Vise export failed: " << e.what() << '\n';
  return 1;
}
