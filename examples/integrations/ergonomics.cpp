// Place wrist rests for a synthetic two-link mannequin. The links swing
// freely in 3D. All centres and rest positions share the same bind frame.
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

namespace {
constexpr auto workstation = R"(<X3D profile="Full" version="4.0"><Scene>
  <HAnimHumanoid DEF="Model" name="model" version="2.0" loa="-1">
    <HAnimJoint DEF="Root" name="humanoid_root" containerField="skeleton">
      <HAnimJoint DEF="Spine" name="vl5">
        <HAnimJoint DEF="Shoulder" name="r_shoulder" center="0 1 0">
          <HAnimJoint DEF="Elbow" name="r_elbow" center="0.30 1 0">
            <HAnimSegment DEF="Forearm" name="r_forearm">
              <HAnimSite DEF="Wrist" name="r_radial_styloid_pt" translation="0.56 1 0"/>
            </HAnimSegment>
          </HAnimJoint>
        </HAnimJoint>
      </HAnimJoint>
    </HAnimJoint>
    <HAnimJoint USE="Root" containerField="joints"/>
    <HAnimJoint USE="Spine" containerField="joints"/>
    <HAnimJoint USE="Shoulder" containerField="joints"/>
    <HAnimJoint USE="Elbow" containerField="joints"/>
    <HAnimSegment USE="Forearm" containerField="segments"/>
    <HAnimSite USE="Wrist" containerField="sites"/>
  </HAnimHumanoid>
</Scene></X3D>)";

double distance(SFVec3f a, SFVec3f b) {
  return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

struct Rest {
  const char *name;
  SFVec3f position;
  int marginMm;
};

constexpr Rest rests[] = {
    {"inner rail", {0.02f, 1, 0}, -20},     {"folded stop", {0.04f, 1, 0}, 0},
    {"raised shelf", {0.30f, 1.4f, 0}, 60}, {"outer stop", {0.56f, 1, 0}, 0},
    {"side desk", {0.36f, 1, 0.48f}, -40},
};
} // namespace

int main() try {
  auto doc = sdk::parseDocument(workstation, sdk::Encoding::XML);
  const auto &defs = doc.scene.defs;
  const auto &model =
      dynamic_cast<const x3d::nodes::HAnimHumanoid &>(*defs.at("Model"));
  const auto &forearm =
      dynamic_cast<const x3d::nodes::HAnimSegment &>(*defs.at("Forearm"));
  auto &wrist =
      dynamic_cast<x3d::nodes::HAnimSite &>(*forearm.getChildren().at(0));
  const auto matchesSide = [&] {
    const std::string_view name = wrist.getName();
    if (!name.ends_with("_pt"))
      return false;
    const auto sites = sdk::standardSiteNames();
    const auto entry = std::ranges::find(sites, name.substr(0, name.size() - 3),
                                         &sdk::HAnimName::name);
    return entry != sites.end() && entry->parent == forearm.getName();
  };
  if (!sdk::validateHAnim(model).empty() || !matchesSide())
    throw std::runtime_error("invalid mannequin or wrist placement");

  // Simulate a left/right label swap. Both names are standard, so
  // compare the table's parent segment with the actual placement.
  const auto original = wrist.getName();
  wrist.setName("l_radial_styloid_pt");
  if (!sdk::validateHAnim(model).empty() || matchesSide())
    throw std::runtime_error("unexpected result for swapped marker");
  wrist.setName(original);

  const auto shoulder =
      sdk::readField<SFVec3f>(*defs.at("Shoulder"), "center").value();
  const auto elbow =
      sdk::readField<SFVec3f>(*defs.at("Elbow"), "center").value();
  const double upper = distance(shoulder, elbow);
  const double lower = distance(elbow, wrist.getTranslation());
  // Triangle inequality gives both the inner and outer reach limits.
  for (const auto &rest : rests) {
    const double radius = distance(shoulder, rest.position);
    const double margin = 1000 * std::min(radius - std::abs(upper - lower),
                                          upper + lower - radius);
    const bool reachable = margin >= -0.001;
    std::cout << rest.name << "  " << (reachable ? "reachable" : "out of reach")
              << ", margin " << std::lround(margin) << " mm\n";
    if (reachable != (rest.marginMm >= 0) ||
        !(std::abs(margin - rest.marginMm) < 0.001))
      throw std::runtime_error("unexpected wrist clearance");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Workstation check failed: " << error.what() << '\n';
  return 1;
}
