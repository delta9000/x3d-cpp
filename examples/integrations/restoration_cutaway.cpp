// Inspect a marquetry panel from a historic door. The survey uses dm,
// with local +Z pointing out of the door along the gallery's +X axis.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() try {
  // Compare the same 25 mm section in two systems of local units.
  // Report the mm diagnostics without requiring future releases to emit one.
  constexpr auto millimetres = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform scale="0.001 0.001 0.001">
      <ClipPlane DEF="Section" plane="0 0 -1 25"/>
    </Transform>
  </Scene></X3D>)";
  const auto survey = sdk::parseDocument(millimetres, sdk::Encoding::XML);
  const auto check = sdk::validate(survey);
  std::cout << "Millimetre plane, diagnostics: " << check.diagnostics.size()
            << '\n';
  for (const auto &issue : check.diagnostics)
    std::cout << issue.message << '\n';

  constexpr auto panel = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="2 1 0" rotation="0 1 0 1.57079633" scale="0.1 0.1 0.1">
      <Transform translation="4 0 0">
        <Shape DEF="Ruler"><Box size="0.2 5 0.05"/></Shape>
      </Transform>
      <ClipPlane DEF="Section" plane="0 0 -1 0.25"/>
      <Transform translation="0 0 0.12">
        <Shape DEF="Oak"><Box size="7 5 0.24"/></Shape>
      </Transform>
      <Transform translation="0 0 0.255">
        <Shape DEF="Inlay"><Box size="7 5 0.03"/></Shape>
      </Transform>
    </Transform>
  </Scene></X3D>)";
  auto door = sdk::parseDocument(panel, sdk::Encoding::XML);
  if (!sdk::validate(door).diagnostics.empty())
    throw std::runtime_error("unexpected diagnostics in decimetre model");
  auto session = sdk::RuntimeSession::create(std::move(door));
  auto &ctx = session->context();
  const auto &feed = session->extractor();
  auto *section = session->scene().defs.at("Section").get();
  std::cout << std::fixed << std::setprecision(2);
  const auto inspect = [&](const sdk::RenderDelta &frame, float oak,
                           float inlay) {
    if (frame.added.size() != 3)
      throw std::runtime_error("expected ruler and two panel layers");
    for (const auto id : frame.added) {
      const auto &item = feed.item(id);
      const auto name = item.path.back()->getDEF();
      const auto &clips = item.clipPlanes;
      if (name == "Ruler") {
        if (!clips.empty())
          throw std::runtime_error("plane reached a preceding sibling");
        continue;
      }
      if (clips.size != 1 || clips.begin()->node != section)
        throw std::runtime_error("missing panel section plane");
      const auto p = clips.begin()->planeWorld;
      // Clip equations retain scale. Normalize before measuring in mm.
      const auto distance = [&](SFVec3f q) {
        return 1000 * (p.x * q.x + p.y * q.y + p.z * q.z + p.w) /
               std::hypot(p.x, p.y, p.z);
      };
      const auto half = feed.localBounds(id).size().z / 2;
      const auto back =
          distance(item.worldTransform.transformPoint({0, 0, -half}));
      const auto front =
          distance(item.worldTransform.transformPoint({0, 0, half}));
      const auto remaining = std::max(back, 0.f) - std::max(front, 0.f);
      std::cout << name << " retained " << remaining << " mm\n";
      if (!(std::abs(remaining - (name == "Oak" ? oak : inlay)) < 0.01f))
        throw std::runtime_error("section disagrees with surveyed thickness");
      if (name == "Inlay") {
        const auto hit = ctx.pick({{3, 1, 0}, {-1, 0, 0}});
        if (!hit.hit || hit.node != item.path.back() ||
            !(std::abs(distance(hit.point) + 27 - oak - inlay) < 0.01f))
          throw std::runtime_error("expected raw pick on the clipped inlay");
        std::cout << "Reject raw pick " << -distance(hit.point)
                  << " mm beyond cut\n";
      }
    }
  };
  inspect(session->fullSnapshot(), 24, 1);
  if (ctx.writeField(section, "plane", x3d::core::SFVec4f{0, 0, -1, 0.12f}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not move section through oak");
  session->tick(1);
  const auto delta = session->delta();
  if (delta.replacement != sdk::ReplacementReason::DescriptorSource ||
      delta.removed.size() != 3)
    throw std::runtime_error("expected replacement after moving the plane");
  std::cout << "Replaced " << delta.removed.size() << " placements\n";
  inspect(delta, 12, 0);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Door section failed: " << e.what() << '\n';
  return 1;
}
