#include "GeoFrame.hpp"
#include "LightSystem.hpp"

#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::addChild;
using x3d::test::feq;

// PROOF 1: PointLight location world-resolves under a Transform
// Group -> Transform(+10x) -> PointLight(location 1,2,3). The collected
// worldLocation must be (11,2,3): the transform translation applied to the
// authored location via the per-path accumulation.
TEST_CASE("light system: PointLight location resolves through nested Transforms") {
  auto pl = createX3DNode("PointLight");
  setF(pl, "location", std::any(SFVec3f{1, 2, 3}));

  auto T = createX3DNode("Transform");
  setF(T, "translation", std::any(SFVec3f{10, 0, 0}));
  addChild(T, pl);

  auto group = createX3DNode("Group");
  addChild(group, T);

  Scene scene;
  scene.addRootNode(group);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  extract::LightSystem ls;
  auto lights = ls.collect(scene, ctx.geoProjection());
  CHECK((lights.size() == 1));
  const extract::LightDesc &L = lights[0];
  CHECK((L.type == extract::LightDesc::Type::Point));
  // World-resolved location: (1,2,3) + (10,0,0).
  CHECK((feq(L.worldLocation.x, 11.0f)));
  CHECK((feq(L.worldLocation.y, 2.0f)));
  CHECK((feq(L.worldLocation.z, 3.0f)));
  // PointLight spec default global=true, carried verbatim.
  CHECK((L.global == true));
  // scopeRoot is the enclosing grouping node the light was collected under.
  CHECK((L.scopeRoot == T.get()));
}

TEST_CASE("light system: DirectionalLight global defaults to false") {
  auto dl = createX3DNode("DirectionalLight"); // no fields set => spec defaults
  Scene scene;
  scene.addRootNode(dl);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  extract::LightSystem ls;
  auto lights = ls.collect(scene, ctx.geoProjection());
  CHECK((lights.size() == 1));
  const extract::LightDesc &L = lights[0];
  CHECK((L.type == extract::LightDesc::Type::Directional));
  // the fidelity assertion: DirectionalLight global default is false, carried
  // verbatim — never silently promoted to scene-wide.
  CHECK((L.global == false));
  // Default direction (0,0,-1) world-resolves to itself under identity.
  CHECK((feq(L.worldDirection.x, 0.0f)));
  CHECK((feq(L.worldDirection.y, 0.0f)));
  CHECK((feq(L.worldDirection.z, -1.0f)));
  // No enclosing grouping node => scopeRoot null (light is a root itself).
  CHECK((L.scopeRoot == nullptr));
}

TEST_CASE("light system: on==false lights are skipped") {
  auto pl = createX3DNode("PointLight");
  setF(pl, "on", std::any(false));
  Scene scene;
  scene.addRootNode(pl);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::LightSystem ls;
  CHECK((ls.collect(scene, ctx.geoProjection()).empty()));
}

TEST_CASE("light system: generic field reads: color/intensity/radius/attenuation") {
  auto pl = createX3DNode("PointLight");
  setF(pl, "color", std::any(SFColor{0.2f, 0.4f, 0.6f}));
  setF(pl, "intensity", std::any(0.5f));
  setF(pl, "radius", std::any(42.0f));
  setF(pl, "attenuation", std::any(SFVec3f{0, 1, 0}));
  Scene scene;
  scene.addRootNode(pl);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::LightSystem ls;
  auto lights = ls.collect(scene, ctx.geoProjection());
  CHECK((lights.size() == 1));
  const extract::LightDesc &L = lights[0];
  CHECK((feq(L.color.r, 0.2f) && feq(L.color.g, 0.4f) && feq(L.color.b, 0.6f)));
  CHECK((feq(L.intensity, 0.5f)));
  CHECK((feq(L.radius, 42.0f)));
  CHECK((feq(L.attenuation.x, 0.0f) && feq(L.attenuation.y, 1.0f)));
}

TEST_CASE("light system: X3D 4.0 §17.3.1 shadow controls: defaults + authored (all types)") {
  // Default: shadows FALSE, shadowIntensity 1 (spec X3DLightNode defaults).
  auto dl = createX3DNode("DirectionalLight");
  Scene scene;
  scene.addRootNode(dl);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::LightSystem ls;
  auto lights = ls.collect(scene, ctx.geoProjection());
  CHECK((lights.size() == 1));
  CHECK((lights[0].shadows == false));
  CHECK((feq(lights[0].shadowIntensity, 1.0f)));
}

TEST_CASE("light system: SpotLight authored shadows and shadowIntensity") {
  // Authored: a SpotLight opts into shadows at reduced intensity.
  auto sl = createX3DNode("SpotLight");
  setF(sl, "shadows", std::any(true));
  setF(sl, "shadowIntensity", std::any(0.6f));
  Scene scene;
  scene.addRootNode(sl);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::LightSystem ls;
  auto lights = ls.collect(scene, ctx.geoProjection());
  CHECK((lights.size() == 1));
  CHECK((lights[0].type == extract::LightDesc::Type::Spot));
  CHECK((lights[0].shadows == true));
  CHECK((feq(lights[0].shadowIntensity, 0.6f)));
}

TEST_CASE("point_light_radius_scales_with_parent_transform") {
  auto light = createX3DNode("PointLight");
  setF(light, "radius", std::any(3.0f));
  auto transform = createX3DNode("Transform");
  setF(transform, "scale", std::any(SFVec3f{2, 2, 2}));
  addChild(transform, light);
  Scene scene;
  scene.addRootNode(transform);
  extract::LightSystem system;
  const auto lights = system.collect(scene, geo::builtinProjection());
  REQUIRE(lights.size() == 1);
  CHECK(lights[0].radius == doctest::Approx(6.0f));
}

TEST_CASE("spot_light_radius_scales_with_parent_transform") {
  auto light = createX3DNode("SpotLight");
  setF(light, "radius", std::any(3.0f));
  auto transform = createX3DNode("Transform");
  setF(transform, "scale", std::any(SFVec3f{2, 2, 2}));
  addChild(transform, light);
  Scene scene;
  scene.addRootNode(transform);
  extract::LightSystem system;
  const auto lights = system.collect(scene, geo::builtinProjection());
  REQUIRE(lights.size() == 1);
  CHECK(lights[0].radius == doctest::Approx(6.0f));
}

// ISO/IEC 19775-1 §17.2.2.3: lightDistance is measured in the light's
// coordinate system. Under a parent scale 2 a world distance d is d / 2 there,
// so the coefficients for world distances are c1, c2 / 2 and c3 / 4, and the
// factor at a world point equals the authored factor at the local distance.
TEST_CASE("positional_light_attenuation_is_in_the_lights_coordinate_system") {
  for (const char *type : {"PointLight", "SpotLight"}) {
    auto light = createX3DNode(type);
    setF(light, "location", std::any(SFVec3f{0, 0, 1}));
    setF(light, "attenuation", std::any(SFVec3f{0.25f, 1.0f, 0.5f}));
    auto transform = createX3DNode("Transform");
    setF(transform, "scale", std::any(SFVec3f{2, 2, 2}));
    addChild(transform, light);
    auto plain = createX3DNode(type);
    setF(plain, "attenuation", std::any(SFVec3f{0.25f, 1.0f, 0.5f}));
    Scene scene;
    scene.addRootNode(transform);
    scene.addRootNode(plain);
    extract::LightSystem system;
    const auto lights = system.collect(scene, geo::builtinProjection());
    REQUIRE(lights.size() == 2);
    CAPTURE(type);
    CHECK(lights[0].attenuation.x == doctest::Approx(0.25f));
    CHECK(lights[0].attenuation.y == doctest::Approx(0.5f));
    CHECK(lights[0].attenuation.z == doctest::Approx(0.125f));
    CHECK(lights[1].attenuation.y == doctest::Approx(1.0f));
    CHECK(lights[1].attenuation.z == doctest::Approx(0.5f));
    // The light is at world (0, 0, 2). A point 6 world units below it is 3
    // units away in the light's system: 1 / (0.25 + 3 + 4.5).
    CHECK(lights[0].worldLocation.z == doctest::Approx(2.0f));
    CHECK(extract::lightFalloff(lights[0], {0, 0, -4}) == doctest::Approx(1.0f / 7.75f));
    // The same world distance from the unscaled light is 6 units: 1 / (0.25 + 6 + 18).
    CHECK(extract::lightFalloff(lights[1], {0, 0, -6}) == doctest::Approx(1.0f / 24.25f));
  }
}

TEST_CASE("light_under_inactive_switch_does_not_illuminate") {
  auto light = createX3DNode("PointLight");
  auto sw = createX3DNode("Switch"); // whichChoice defaults to -1
  addChild(sw, light);
  Scene scene;
  scene.addRootNode(sw);
  extract::LightSystem system;
  CHECK(system.collect(scene, geo::builtinProjection()).empty());
}

TEST_CASE("light_under_unselected_lod_level_does_not_illuminate") {
  auto lod = createX3DNode("LOD");
  addChild(lod, createX3DNode("PointLight"));
  addChild(lod, createX3DNode("SpotLight"));
  setF(lod, "range", std::any(std::vector<float>{10.0f}));
  Scene scene;
  scene.addRootNode(lod);
  extract::LightSystem system;
  const auto nearLights = system.collect(scene, geo::builtinProjection(), SFVec3f{0, 0, 0});
  const auto farLights = system.collect(scene, geo::builtinProjection(), SFVec3f{0, 0, 20});
  REQUIRE(nearLights.size() == 1);
  REQUIRE(farLights.size() == 1);
  CHECK(nearLights[0].type == extract::LightDesc::Type::Point);
  CHECK(farLights[0].type == extract::LightDesc::Type::Spot);
}

TEST_CASE("positional light falloff uses all axes of a nonuniform ancestor frame") {
  auto parent = createX3DNode("Transform");
  setF(parent, "scale", std::any(SFVec3f{2, 3, 4}));
  setF(parent, "rotation", std::any(SFRotation{0, 0, 1, 1.57079632679f}));
  setF(parent, "translation", std::any(SFVec3f{4, 6, 8}));
  auto point = createX3DNode("PointLight");
  auto spot = createX3DNode("SpotLight");
  for (const auto &light : {point, spot}) {
    setF(light, "location", std::any(SFVec3f{1, 2, 0}));
    setF(light, "radius", std::any(3.0f));
    setF(light, "attenuation", std::any(SFVec3f{0, 2, 1}));
    addChild(parent, light);
  }
  setF(spot, "beamWidth", std::any(0.25f));
  setF(spot, "cutOffAngle", std::any(0.75f));
  Scene scene;
  scene.addRootNode(parent);
  const auto lights = extract::LightSystem{}.collect(scene, geo::builtinProjection());
  REQUIRE(lights.size() == 2);
  const auto &p = lights[0], &s = lights[1];
  const auto toWorld = [](float x, float y, float z) -> SFVec3f {
    return {-2 - 3 * y, 8 + 2 * x, 8 + 4 * z};
  };
  CHECK(p.worldLocation.x == doctest::Approx(-2));
  CHECK(p.worldLocation.y == doctest::Approx(8));
  CHECK(p.worldLocation.z == doctest::Approx(8));
  for (const auto &world : {toWorld(2, 0, 0), toWorld(0, 2, 0), toWorld(0, 0, 2)}) {
    CHECK(extract::lightFalloff(p, world) == doctest::Approx(0.125f));
  }
  for (const auto &world : {toWorld(3.5f, 0, 0), toWorld(0, 3.5f, 0), toWorld(0, 0, 3.5f)}) {
    CHECK(extract::lightFalloff(p, world) == 0);
  }
  CHECK(extract::lightFalloff(s, toWorld(0, 0, -2)) == doctest::Approx(0.125f));
  const float side = 2 * std::sin(0.5f), depth = -2 * std::cos(0.5f);
  CHECK(extract::lightFalloff(s, toWorld(side, 0, depth)) == doctest::Approx(0.0625f));
  CHECK(extract::lightFalloff(s, toWorld(0, side, depth)) == doctest::Approx(0.0625f));
  CHECK(extract::lightFalloff(s, toWorld(2 * std::sin(0.8f), 0, -2 * std::cos(0.8f))) == 0);
  CHECK(extract::lightFalloff(s, toWorld(0, 0, -3.5f)) == 0);

  setF(spot, "beamWidth", std::any(1.0f));
  const auto wide = extract::LightSystem{}.collect(scene, geo::builtinProjection()).back();
  CHECK(wide.beamWidth == wide.cutOffAngle);
  CHECK(extract::lightFalloff(wide, toWorld(side, 0, depth)) == doctest::Approx(0.125f));
}

TEST_CASE("light system: ambientIntensity pass-through for PointLight and SpotLight") {
  // X3D 4.0 §17.2.1.1/prose/7: "All light sources contain an intensity, a color,
  // and an ambientIntensity field ... the ambientIntensity specifies the intensity
  // of the ambient emission from the light." The pass-through must hold for every
  // light source node type, not only DirectionalLight.
  for (const std::string node : {"PointLight", "SpotLight"}) {
    CAPTURE(node);
    auto light = createX3DNode(node);
    setF(light, "color", std::any(SFColor{0.2f, 0.4f, 0.6f}));
    setF(light, "intensity", std::any(0.5f));
    setF(light, "ambientIntensity", std::any(0.35f));
    Scene scene;
    scene.addRootNode(light);
    X3DExecutionContext ctx;
    ctx.buildSceneGraph(scene);
    extract::LightSystem ls;
    auto lights = ls.collect(scene, ctx.geoProjection());
    REQUIRE((lights.size() == 1));
    const extract::LightDesc &L = lights[0];
    CHECK((feq(L.color.r, 0.2f) && feq(L.color.g, 0.4f) && feq(L.color.b, 0.6f)));
    CHECK((feq(L.intensity, 0.5f)));
    CHECK((feq(L.ambientIntensity, 0.35f)));

    // Boundary of the ambient range: 0.0 is the last value below the range and
    // 1.0 the last valid one; the authored value must still be carried through.
    setF(light, "ambientIntensity", std::any(1.0f));
    ctx.buildSceneGraph(scene);
    auto upper = ls.collect(scene, ctx.geoProjection());
    REQUIRE((upper.size() == 1));
    CHECK((feq(upper[0].ambientIntensity, 1.0f)));
    setF(light, "ambientIntensity", std::any(0.0f));
    ctx.buildSceneGraph(scene);
    auto lower = ls.collect(scene, ctx.geoProjection());
    REQUIRE((lower.size() == 1));
    CHECK((feq(lower[0].ambientIntensity, 0.0f)));
  }
}

TEST_CASE("spot light direction follows ancestor rotation") {
  auto parent = createX3DNode("Transform");
  setF(parent, "rotation", std::any(SFRotation{0, 1, 0, 1.57079632679f}));
  setF(parent, "translation", std::any(SFVec3f{4, 6, 8}));
  auto spot = createX3DNode("SpotLight");
  setF(spot, "radius", std::any(3.0f));
  setF(spot, "beamWidth", std::any(0.25f));
  setF(spot, "cutOffAngle", std::any(0.5f));
  addChild(parent, spot);
  Scene scene;
  scene.addRootNode(parent);
  const auto lights = extract::LightSystem{}.collect(scene, geo::builtinProjection());
  REQUIRE(lights.size() == 1);
  const auto &s = lights[0];
  CHECK(s.worldLocation.x == doctest::Approx(4));
  CHECK(s.worldLocation.y == doctest::Approx(6));
  CHECK(s.worldLocation.z == doctest::Approx(8));
  // local direction (0,0,-1) rotated by +90 deg about Y is (-1,0,0)
  CHECK(s.worldDirection.x == doctest::Approx(-1));
  CHECK(s.worldDirection.y == doctest::Approx(0));
  CHECK(s.worldDirection.z == doctest::Approx(0));
  // on the rotated cone axis, inside the radius: full factor
  CHECK(extract::lightFalloff(s, {2, 6, 8}) == doctest::Approx(1.0f));
  // 0.3 rad off the rotated axis: (0.3-0.5)/(0.25-0.5) = 0.8
  const float a = 0.3f;
  CHECK(extract::lightFalloff(s, {4 - 2 * std::cos(a), 6 + 2 * std::sin(a), 8}) ==
        doctest::Approx(0.8f));
  // the un-rotated local axis is 90 deg away: outside the cone
  CHECK(extract::lightFalloff(s, {4, 6, 6}) == 0);
  // beyond the radius along the rotated axis
  CHECK(extract::lightFalloff(s, {0, 6, 8}) == 0);
}

TEST_CASE("light system: PointLight shadow controls: defaults + authored (X3D 4.0 §17.4.2)") {
  // Default (spec §17.4.2 grammar): shadows FALSE, shadowIntensity 1.
  auto pl = createX3DNode("PointLight");
  Scene scene;
  scene.addRootNode(pl);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::LightSystem ls;
  auto lights = ls.collect(scene, ctx.geoProjection());
  REQUIRE((lights.size() == 1));
  CHECK((lights[0].type == extract::LightDesc::Type::Point));
  CHECK((lights[0].shadows == false));
  CHECK((feq(lights[0].shadowIntensity, 1.0f)));

  // Authored: a PointLight opts into shadows at reduced intensity.
  auto pl2 = createX3DNode("PointLight");
  setF(pl2, "shadows", std::any(true));
  setF(pl2, "shadowIntensity", std::any(0.35f));
  Scene scene2;
  scene2.addRootNode(pl2);
  X3DExecutionContext ctx2;
  ctx2.buildSceneGraph(scene2);
  extract::LightSystem ls2;
  auto lights2 = ls2.collect(scene2, ctx2.geoProjection());
  REQUIRE((lights2.size() == 1));
  CHECK((lights2[0].type == extract::LightDesc::Type::Point));
  CHECK((lights2[0].shadows == true));
  CHECK((feq(lights2[0].shadowIntensity, 0.35f)));
}

TEST_CASE("light system: direction magnitude does not change the transformed unit axis") {
  for (const char *type : {"DirectionalLight", "SpotLight"}) {
    for (float magnitude : {1.0f, 1e-20f, 1e20f, 1e38f}) {
      CAPTURE(type);
      CAPTURE(magnitude);
      auto light = createX3DNode(type);
      setF(light, "direction", SFVec3f{magnitude, 0, -magnitude});
      auto parent = createX3DNode("Transform");
      setF(parent, "scale", SFVec3f{3, 1, 4});
      addChild(parent, light);
      Scene scene;
      scene.addRootNode(parent);
      X3DExecutionContext ctx;
      ctx.buildSceneGraph(scene);
      const auto lights = extract::LightSystem{}.collect(scene, ctx.geoProjection());
      REQUIRE(lights.size() == 1);
      const auto axis = lights.front().worldDirection;
      CHECK(axis.x == doctest::Approx(0.6f));
      CHECK(axis.y == 0);
      CHECK(axis.z == doctest::Approx(-0.8f));
    }
  }
}
