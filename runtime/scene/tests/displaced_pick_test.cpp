// Picks, collisions and pick sensors meet the surface that H-Anim displacers
// draw (ISO/IEC 19775-1 §26.3.1), at each placement.
#include "AvatarSweep.hpp"
#include "PickSystem.hpp"
#include "TransformSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/LinePickSensor.hpp"
#include "x3d/sdk.hpp"

#include "doctest/doctest.h"
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::runtime;

namespace {

std::unique_ptr<sdk::RuntimeSession> load(const std::string &body) {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>"));
  session->tick(0);
  return session;
}

// A square of 2 m at z = 0, moved along z by weight * 3 m.
std::string plate(const std::string &name, const std::string &geometry, const std::string &attributes = "") {
  return "<HAnimSite DEF='" + name + "' name='" + name + "' " + attributes + "><Coordinate " +
         (name == "A" ? "DEF='Face' point='-1 -1 0, 1 -1 0, 1 1 0, -1 1 0'" : "USE='Face'") +
         " containerField='coord'/><HAnimDisplacer DEF='" + name + "Push' containerField='displacers' "
         "coordIndex='0 1 2 3' displacements='0 0 3, 0 0 3, 0 0 3, 0 0 3'/><Shape>" + geometry +
         "</Shape></HAnimSite>";
}
const std::string kFaces = "<IndexedFaceSet DEF='Plate' solid='false' coordIndex='0 1 2 -1 0 2 3 -1'>"
                           "<Coordinate USE='Face'/></IndexedFaceSet>";

void push(sdk::RuntimeSession &session, const std::string &name, float weight, double time) {
  REQUIRE(session.context().postEvent(session.scene().defs.at(name + "Push").get(), "set_weight", weight) ==
          sdk::FieldWriteResult::Ok);
  session.tick(time);
}

} // namespace

TEST_CASE("a pick follows the displacers of the placement it meets") {
  // Both sites use one geometry and one Coordinate.
  auto session = load(plate("A", kFaces) + plate("B", "<IndexedFaceSet USE='Plate'/>", "translation='10 0 0'"));
  auto &ctx = session->context();
  const auto depth = [&](float x) {
    const auto hit = ctx.pick({{x, 0, 20}, {0, 0, -1}});
    REQUIRE(hit.hit);
    CHECK(hit.triangleIndex != UINT32_MAX);
    return hit.point.z;
  };
  CHECK(depth(0.5f) == doctest::Approx(0));
  CHECK(depth(10.5f) == doctest::Approx(0));
  double time = 0;
  for (const float weight : {1.0f, 0.5f, 0.0f, 2.0f}) {
    push(*session, "A", weight, ++time);
    CHECK(depth(0.5f) == doctest::Approx(3 * weight));
    CHECK(depth(10.5f) == doctest::Approx(0));
  }
  push(*session, "B", 1, ++time);
  CHECK(depth(0.5f) == doctest::Approx(6));
  CHECK(depth(10.5f) == doctest::Approx(3));

  // The search boxes follow too: this ray passes only where the plate is now.
  const auto side = [&](float z) { return ctx.pick({{-20, 0, z}, {1, 0, 1e-4f}}).hit; };
  CHECK(side(5.998f));
  CHECK_FALSE(side(-0.002f));

  // The authored points are not changed, and an edit of them shows.
  REQUIRE(ctx.writeField(session->scene().defs.at("Face").get(), "point",
                         MFVec3f{{-1, -1, 1}, {1, -1, 1}, {1, 1, 1}, {-1, 1, 1}}) == sdk::FieldWriteResult::Ok);
  session->tick(++time);
  CHECK(depth(0.5f) == doctest::Approx(7));
  CHECK(depth(10.5f) == doctest::Approx(4));
}

TEST_CASE("a displaced placement picks under a moving parent and a Billboard") {
  auto session = load("<Transform DEF='Moved'>" + plate("A", kFaces) + "</Transform>"
                      "<Billboard axisOfRotation='0 0 0'>" + plate("B", "<IndexedFaceSet USE='Plate'/>") + "</Billboard>");
  auto &ctx = session->context();
  push(*session, "A", 1, 1);
  REQUIRE(ctx.writeField(session->scene().defs.at("Moved").get(), "translation", SFVec3f{0, 0, 4}) ==
          sdk::FieldWriteResult::Ok);
  session->tick(2);
  CHECK(ctx.pick({{0.5f, 0, 20}, {0, 0, -1}}).point.z == doctest::Approx(7));
  push(*session, "B", 3, 3);
  CHECK(ctx.pick({{0, 0, 20}, {0, 0, -1}}).point.z == doctest::Approx(9).epsilon(1e-3));
}

TEST_CASE("points under a displacer pick where they are drawn") {
  auto session = load(plate("A", "<PointSet><Coordinate USE='Face'/></PointSet>"));
  auto &ctx = session->context();
  push(*session, "A", 1, 1);
  const auto hit = ctx.pick({{1, 1, 20}, {0, 0, -1}});
  REQUIRE(hit.hit);
  CHECK(hit.point.z == doctest::Approx(3));
}

TEST_CASE("the avatar collides with the displaced surface") {
  const auto doc = sdk::parseDocument("<X3D profile='Full' version='4.1'><Scene>" +
      plate("A", kFaces) + plate("B", "<IndexedFaceSet USE='Plate'/>", "translation='10 0 0'") + "</Scene></X3D>");
  auto &displacer = dynamic_cast<nodes::HAnimDisplacer &>(*doc.scene.defs.at("APush"));
  TransformSystem transforms;
  transforms.buildIndex(doc.scene);
  PickSystem picks;
  picks.build(doc.scene);
  for (const float weight : {0.0f, 1.0f, 0.5f}) {
    CAPTURE(weight);
    displacer.setWeight(weight);
    picks.fieldWritten(&displacer);
    for (const TransformSystem *index : {static_cast<const TransformSystem *>(nullptr), &std::as_const(transforms)}) {
      CAPTURE(index != nullptr); // from the index, or by a walk
      const auto cast = [&](float x) {
        return picks.castCollidable({{x, 0, 5}, {0, 0, -1}}, 100, {}, nullptr, kMaxGraphWalkVisits,
                                    std::nullopt, nullptr, index);
      };
      CHECK(cast(0.5f).distance == doctest::Approx(5 - 3 * weight));
      CHECK(cast(10.5f).distance == doctest::Approx(5));
      // A sphere that falls short of the plate at rest.
      const AvatarSweep sweep{{{0.5f, 0, 5}, {0, 0, -1}}, 2.5f, 0.25f, std::nullopt};
      const auto touched = picks.castCollidable(sweep.centerPath, 100, {}, nullptr, kMaxGraphWalkVisits,
                                                std::nullopt, &sweep, index);
      CHECK(touched.hit == (weight == 1.0f));
    }
  }
}

TEST_CASE("a pick sensor meets the displaced target") {
  auto session = load(plate("A", kFaces) +
      "<LinePickSensor DEF='Probe' objectType='\"ALL\"' sortOrder='ALL' intersectionType='GEOMETRY'>"
      "<IndexedLineSet containerField='pickingGeometry' coordIndex='0 1 -1'>"
      "<Coordinate point='0.5 0 2, 0.5 0 4'/></IndexedLineSet>"
      "<HAnimSite USE='A' containerField='pickTarget'/></LinePickSensor>");
  const auto &probe = dynamic_cast<const nodes::LinePickSensor &>(*session->scene().defs.at("Probe"));
  session->tick(0.5);
  CHECK_FALSE(probe.getPickedPoint().size());
  push(*session, "A", 1, 1);
  session->tick(2);
  REQUIRE(probe.getPickedPoint().size() == 1);
  CHECK(probe.getPickedPoint()[0].z == doctest::Approx(3));
}

TEST_CASE("a pick reports a mesh left out for its size") {
  auto session = load("<Shape><TriangleSet solid='false'><Coordinate point='0 0 0, 4 0 0, 0 4 0'/>"
                      "</TriangleSet></Shape>");
  auto &ctx = session->context();
  const Ray ray{{1, 1, 5}, {0, 0, -1}};
  CHECK_FALSE(ctx.pick(ray).budgetExceeded);
  ctx.setPickMeshLimit(1);
  CHECK(ctx.pick(ray).budgetExceeded);
  CHECK(ctx.pick(ray).budgetExceeded); // from the cache
  ctx.setPickMeshLimit(64);
  CHECK_FALSE(ctx.pick(ray).budgetExceeded);
}
