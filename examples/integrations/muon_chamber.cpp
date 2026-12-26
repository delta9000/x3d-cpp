// A cosmic-ray detector has 16 layers of 16 x 16 scintillator cells.
// All cells use one crystal geometry. Count readout channels in a proposed
// enclosure, including only a complete walk in the bill of materials.
#include "x3d/sdk.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <set>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;

namespace {
constexpr int side = 16;
constexpr int channels = side * side * side;

auto arrayDocument() {
  sdk::SceneBuilder design;
  auto cell = design.create("Shape").def("Crystal");
  cell.add("Box", "geometry").set("size", "0.009 0.009 0.009");
  auto row = design.create("Group");
  auto layer = design.create("Group");
  auto detector = design.add("Group");
  for (int i = 0; i < side; ++i) {
    float pitch = 0.01f * i;
    row.add("Transform", "children")
        .set("translation", x3d::core::SFVec3f{pitch, 0, 0})
        .add(cell);
    layer.add("Transform", "children")
        .set("translation", x3d::core::SFVec3f{0, pitch, 0})
        .add(row);
    detector.add("Transform", "children")
        .set("translation", x3d::core::SFVec3f{0, 0, pitch})
        .add(layer);
  }
  return design.take();
}

void commission(std::size_t visits) {
  sdk::SessionOptions opts;
  opts.meshOptions.maxWalkVisits = visits;
  auto session = sdk::RuntimeSession::create(arrayDocument(), std::move(opts));
  const auto snapshot = session->fullSnapshot();
  std::cout << visits << " visits allowed, " << snapshot.added.size()
            << " cells, partial=" << std::boolalpha << snapshot.truncated
            << '\n';
  if (visits < channels) {
    if (!snapshot.truncated || snapshot.added.size() >= channels)
      throw std::runtime_error("incomplete detector inventory was not flagged");
    return;
  }
  std::set<int> addresses;
  const auto index = [](float x) {
    const int k = static_cast<int>(std::lround(x * 100));
    if (k < 0 || k >= side || !(std::abs(x - 0.01 * k) < 1e-6))
      throw std::runtime_error("cell off the 10 mm lattice");
    return k;
  };
  for (auto id : snapshot.added) {
    const auto &item = session->extractor().item(id);
    const auto p = item.worldTransform.transformPoint({});
    addresses.insert(index(p.x) + side * (index(p.y) + side * index(p.z)));
  }
  if (snapshot.truncated || addresses.size() != channels ||
      snapshot.added.size() != channels)
    throw std::runtime_error("missing or duplicated readout addresses");
  std::cout << addresses.size() << " channels, " << addresses.size() / 64
            << " boards of 64 inputs\n";
}
} // namespace

int main() try {
  commission(512);
  commission(65536);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Detector commissioning: " << error.what() << '\n';
  return 1;
}
