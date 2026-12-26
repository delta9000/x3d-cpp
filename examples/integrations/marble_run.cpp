// Screen supplier fragments for a marble run with a 20 mm bore.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
int main() {
  auto track = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
        <Shape><Disk2D DEF="Gate" innerRadius=".01" outerRadius=".02"/></Shape>
        <Transform DEF="Sample" translation="0 0 .04"/>
      </Scene></X3D>)",
      sdk::Encoding::XML));
  std::vector<sdk::SceneTextProblem> problems;
  const auto inspect = [&](const std::string &text) {
    return track->readNodes(text, {}, 1, &problems, false);
  };
  const std::string proposal = "<Shape>\n<Sphere radius='.009'/>\n</Shape>";
  try {
    inspect(proposal + proposal);
    return 1;
  } catch (const sdk::SceneEditError &e) {
    if (e.kind != sdk::SceneEditError::Kind::TooManyRoots)
      return 1;
  }
  auto flawed = inspect("<Shape>\n<Sphere raduis='.009'/>\n</Shape>");
  if (problems.size() != 1 || problems.front().line != 2 ||
      problems.front().isRoute)
    return 1;
  const auto diameter = [](const sdk::X3DDocument &part) {
    auto ball = sdk::readField<x3d::core::SFNode>(*part.scene.rootNodes.at(0),
                                                  "geometry")
                    .value();
    return 2000 * sdk::readField<float>(*ball, "radius").value();
  };
  const float fallback = diameter(flawed);
  auto valid = inspect(proposal);
  if (!problems.empty() || valid.scene.rootNodes.size() != 1)
    return 1;
  const float width = diameter(valid);
  const auto &defs = track->scene().defs;
  const float bore =
      2000 * sdk::readField<float>(*defs.at("Gate"), "innerRadius").value();
  if (width >= bore)
    return 1;
  auto sample = track->createNodes(std::move(valid)).at(0);
  track->insertNode(defs.at("Sample").get(), "children", 0, sample);
  track->tick(0);
  const float margin = (bore - width) / 2;
  std::cout << "Fallback diameter " << fallback << " mm, approved " << width
            << " mm, radial clearance " << margin << " mm\n";
  return !(track->fullSnapshot().added.size() == 2 && fallback == 2000 &&
           std::abs(width - 18) < .001 && std::abs(margin - 1) < .001);
}
