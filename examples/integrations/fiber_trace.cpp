// A metre-spaced optical time-domain reflectometer trace has one more
// sample than cable intervals. Preserve both ends through a GLB handoff.
#include "x3d/import.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;

namespace {
constexpr std::size_t length = 65536, splice = 49200;
constexpr auto plot = R"(<X3D profile="Interchange" version="4.0"><Scene>
  <Shape><PointSet><Coordinate DEF="Samples"/></PointSet></Shape>
</Scene></X3D>)";

auto acquire(std::size_t cap) {
  sdk::SessionOptions options;
  options.meshOptions.maxMeshVertices = cap;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(plot, sdk::Encoding::XML), std::move(options));
  x3d::core::MFVec3f samples;
  samples.reserve(length + 1);
  for (std::size_t metre = 0; metre <= length; ++metre) {
    const auto x = static_cast<float>(metre);
    samples.push_back({x, -0.0002f * x - (metre >= splice ? 0.75f : 0.f), 0});
  }
  if (session->context().writeField(session->scene().defs.at("Samples").get(),
                                    "point",
                                    samples) != sdk::FieldWriteResult::Ok)
    throw std::runtime_error("sample update failed");
  session->tick(0);
  return session;
}

void inspect(sdk::RuntimeSession &session, const sdk::RenderDelta &frame) {
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing trace");
  const auto &mesh = session.extractor().item(frame.added.front()).mesh;
  if (!mesh || mesh->topology != sdk::Topology::Points ||
      mesh->indices.size() != length + 1)
    throw std::runtime_error("trace sample count changed");
  // Follow the index stream. A 16-bit downcast aliases the endpoint to zero.
  float previous = 0, peak = 0;
  std::size_t fault = 0, distance = 0;
  for (auto i : mesh->indices) {
    const auto p = mesh->positions.at(i);
    if (p.x != static_cast<float>(distance))
      throw std::runtime_error("a distance bin was lost");
    if (previous - p.y > peak) {
      peak = previous - p.y;
      fault = distance;
    }
    previous = p.y;
    ++distance;
  }
  const auto excess = -previous - 0.2 * length / 1000;
  std::cout << distance << " samples, splice at " << fault << " m, excess loss "
            << excess << " dB\n";
  if (fault != splice ||
      !(std::abs(excess - 0.75) < 0.0001 && std::abs(peak - 0.7502) < 0.0001))
    throw std::runtime_error("splice measurement changed");
}
} // namespace

int main() try {
  const auto partial = acquire(length)->fullSnapshot();
  std::cout << "Limit " << length << ", items " << partial.added.size()
            << ", truncated=" << std::boolalpha << partial.truncated << '\n';
  if (!partial.truncated)
    throw std::runtime_error("undersized sample budget went unnoticed");
  auto session = acquire(length + 1);
  const auto frame = session->fullSnapshot();
  inspect(*session, frame);
  const auto glb = sdk::writeGlb(session->extractor(), frame.added, {});
  const auto *data = reinterpret_cast<const std::uint8_t *>(glb.data());
  auto restored = sdk::RuntimeSession::create(
      sdk::importGltf({data, glb.size()}, "fiber.glb", "", {}).document);
  inspect(*restored, restored->fullSnapshot());
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Optical trace: " << error.what() << '\n';
  return 1;
}
