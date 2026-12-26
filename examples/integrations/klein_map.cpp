// Sweep a figure eight around a circle of radius 3 m while turning it
// through half a turn. The Klein bottle closes with reversed parameter v.
#include "Vec3.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace vec = x3d::runtime::vec3;

namespace {
constexpr auto plot = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <Shape><LineSet vertexCount="65"><Coordinate DEF="Section"/></LineSet></Shape>
  <CoordinateInterpolator DEF="Sweep"/>
  <ROUTE fromNode="Sweep" fromField="value_changed" toNode="Section" toField="set_point"/>
</Scene></X3D>)";

void sweep(int intervals) {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(plot, sdk::Encoding::XML));
  auto *track = session->scene().defs.at("Sweep").get();
  x3d::core::MFFloat keys;
  x3d::core::MFVec3f sections;
  constexpr float turn = 2 * std::numbers::pi_v<float>;
  for (int i = 0; i <= intervals; ++i) {
    keys.push_back(float(i) / intervals);
    const float u = turn * keys.back();
    for (int j = 0; j <= 64; ++j) {
      const float v = turn * j / 64;
      const float a = std::sin(v), b = std::sin(2 * v) / 2;
      const float r = 3 + a * std::cos(u / 2) - b * std::sin(u / 2);
      const float z = a * std::sin(u / 2) + b * std::cos(u / 2);
      sections.push_back({r * std::cos(u), r * std::sin(u), z});
    }
  }
  auto &ctx = session->context();
  if (ctx.writeField(track, "key", keys) != sdk::FieldWriteResult::Ok ||
      ctx.writeField(track, "keyValue", sections) != sdk::FieldWriteResult::Ok)
    throw std::runtime_error("section keys rejected");

  float worst = 0;
  x3d::core::MFVec3f start;
  for (int step = 0; step <= 2 * intervals; ++step) {
    const float fraction = float(step) / (2 * intervals);
    if (ctx.postEvent(track, "set_fraction", fraction) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("sweep input rejected");
    session->tick(step);
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 1)
      throw std::runtime_error("missing section");
    const auto &mesh = session->extractor().item(frame.added.front()).mesh;
    if (!mesh || mesh->topology != sdk::Topology::Lines ||
        mesh->indices.size() != 128)
      throw std::runtime_error("expected a 64-segment curve");
    x3d::core::MFVec3f p{mesh->positions.at(mesh->indices.front())};
    for (int j = 1; j < 128; j += 2)
      p.push_back(mesh->positions.at(mesh->indices.at(j)));
    if (step == 0)
      start = p;
    if (step == 2 * intervals)
      for (int j = 0; j <= 64; ++j)
        if (!(vec::length(vec::sub(p.at(j), start.at(64 - j))) < 1e-5f))
          throw std::runtime_error("section failed to close in reverse");

    // v = 0 and pi are distinct branches of the same crossing.
    const float span = vec::length(vec::sub(p.at(16), p.at(48)));
    if (fraction == .5f)
      std::cout << keys.size() << " keys, halfway span " << span << " m\n";
    if (intervals == 1 && fraction == .5f) {
      if (!(span < 1e-5f))
        throw std::runtime_error("expected endpoint interpolation to collapse");
      continue;
    }
    const auto a = vec::normalize(vec::sub(p.at(1), p.at(63)));
    const auto b = vec::normalize(vec::sub(p.at(33), p.at(31)));
    const auto c = p.at(0);
    const float error = std::abs(std::hypot(c.x, c.y) - 3);
    if (!(vec::length(vec::sub(c, p.at(32))) < 1e-5f && std::abs(c.z) < 1e-5f &&
          error < .015f && std::abs(vec::dot(a, b)) < .012f &&
          std::abs(span - 2) < .013f))
      throw std::runtime_error("distorted crossing or lobe spacing");
    worst = std::max(worst, error);
  }
  if (intervals > 1) {
    // The crossing follows chords. The largest radial error is the sagitta.
    if (!(std::abs(worst - 3 * (1 - std::cos(std::numbers::pi / intervals))) <
          1e-6))
      throw std::runtime_error("incorrect crossing radius between keys");
    std::cout << "Reversed seam, maximum crossing radius error " << 1000 * worst
              << " mm\n";
  }
}
} // namespace

int main() try {
  sweep(1);
  sweep(32);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Klein bottle failed: " << e.what() << '\n';
  return 1;
}
