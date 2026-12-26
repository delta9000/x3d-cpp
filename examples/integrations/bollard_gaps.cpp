// Prepare bollard centres for a legacy VRML97 cycle planner. A cargo trike
// needs a 1.05 m clear opening between 125 mm diameter posts.
#include "x3d/nodes/CoordinateDouble.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  auto survey = sdk::parseDocument(R"(<X3D profile="Full" version="4.0">
    <Scene><Shape><PointSet>
      <CoordinateDouble DEF="Posts" point="0 0 4500000, 0 0 4500001.125,
                                           0 0 4500002.375, 0 0 4500003.5"/>
    </PointSet></Shape></Scene></X3D>)",
                                   sdk::Encoding::XML);
  sdk::Vrml97Writer exporter;
  auto direct =
      sdk::parseDocument(exporter.writeDocument(survey), sdk::Encoding::VRML97);
  const bool dropped =
      std::ranges::any_of(exporter.warnings(), [](const auto &w) {
        return w.kind == sdk::Vrml97WriteWarning::Kind::UnsupportedNode &&
               w.defName == "Posts";
      });
  if (!dropped || direct.scene.resolve("Posts"))
    throw std::runtime_error("expected precision loss warning");

  // Keep the survey datum outside the local planner. Subtract it before
  // narrowing coordinates so eighths of a metre remain exactly representable.
  auto &posts = dynamic_cast<x3d::nodes::CoordinateDouble &>(
      *survey.scene.defs.at("Posts"));
  auto points = posts.getPoint();
  const auto datum = points.at(0).z;
  for (auto &p : points)
    p.z -= datum;
  posts.setPoint(points);
  auto local =
      sdk::parseDocument(exporter.writeDocument(survey), sdk::Encoding::VRML97);
  const auto plan =
      sdk::readField<x3d::core::MFVec3f>(*local.scene.defs.at("Posts"), "point")
          .value();
  double widest = 0;
  int usable = 0;
  for (std::size_t i = 1; i < plan.size(); ++i) {
    const double gap = plan[i].z - plan[i - 1].z - .125;
    widest = std::max(widest, gap);
    usable += gap >= 1.05;
  }
  std::cout << "Direct export lost posts, local plan has " << usable
            << " usable opening, " << (widest - 1.05) * 1000 << " mm spare\n";
  if (!exporter.warnings().empty() || plan.size() != 4 || usable != 1 ||
      widest != 1.125 || datum + plan.back().z != 4500003.5)
    throw std::runtime_error("incorrect local clearance");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
