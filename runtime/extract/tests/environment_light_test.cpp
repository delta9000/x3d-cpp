// environment_light_test.cpp — X3D 4.1 EnvironmentLight.
//
// SceneExtractor::environmentLights() surfaces each active EnvironmentLight
// world-resolved: colour, intensity, origin and the environment frame
// (ancestor rotation times the rotation field), the diffuse/specular cube
// refs resolved, global/scoped placement and on. EnvironmentLight.hpp turns
// diffuseCoefficients or a diffuse cube into irradiance (spherical harmonics).
#include "EnvironmentLight.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"

#include "doctest/doctest.h"

#include <cmath>
#include <string>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace {
std::unique_ptr<RuntimeSession> session(const std::string &body) {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>"));
  s->fullSnapshot();
  return s;
}

const char *kShape = "<Shape><Box/></Shape>";

std::string uniformCoefficients(float r, float g, float b) {
  // Only the l = 0 term: a uniform environment; Y00 = 0.282095.
  std::string s;
  for (int k = 0; k < 9; ++k) {
    const float f = k == 0 ? 3.14159265f / 0.282095f : 0.0f;
    s += std::to_string(r * f) + " " + std::to_string(g * f) + " " + std::to_string(b * f) + " ";
  }
  return s;
}

std::array<TexturePixels, 6> faces(std::array<std::uint8_t, 6> grey) {
  std::array<TexturePixels, 6> out;
  for (int f = 0; f < 6; ++f) {
    out[f].width = out[f].height = 4;
    for (int i = 0; i < 16; ++i)
      out[f].rgba.insert(out[f].rgba.end(), {grey[f], grey[f], grey[f], 255});
  }
  return out;
}
} // namespace

TEST_CASE("EnvironmentLight: fields, origin and the environment frame") {
  auto s = session("<Transform translation='1 2 3' rotation='0 1 0 1.5707963'>"
                   "<EnvironmentLight color='1 0.5 0.25' intensity='2' ambientIntensity='0.3' "
                   "origin='0 0 1' rotation='0 1 0 1.5707963' diffuseCoefficients='" +
                   uniformCoefficients(0.5f, 0.25f, 1.0f) + "'/></Transform>" + kShape);
  const auto lights = s->extractor().environmentLights();
  REQUIRE(lights.size() == 1);
  const EnvironmentLightDesc &L = lights[0];
  CHECK(L.color.g == doctest::Approx(0.5f));
  CHECK(L.intensity == doctest::Approx(2));
  CHECK(L.ambientIntensity == doctest::Approx(0.3f));
  CHECK(L.global); // default TRUE
  // origin (0 0 1) turned 90 degrees about +Y is (1 0 0), then translated.
  CHECK(L.worldOrigin.x == doctest::Approx(2).epsilon(1e-4));
  CHECK(L.worldOrigin.y == doctest::Approx(2));
  CHECK(L.worldOrigin.z == doctest::Approx(3).epsilon(1e-4));
  // Transform 90 + rotation 90 about +Y: world +X is the environment's -X.
  const SFVec3f d = environmentDirection(L, {1, 0, 0});
  CHECK(d.x == doctest::Approx(-1).epsilon(1e-4));
  CHECK(std::fabs(d.z) < 1e-4f);
  REQUIRE(L.hasDiffuseCoefficients());
  const auto c = irradianceCoefficients(L);
  REQUIRE(c);
  for (SFVec3f n : {SFVec3f{0, 1, 0}, SFVec3f{1, 0, 0}, SFVec3f{0, 0, -1}}) {
    const SFVec3f e = evalIrradiance(*c, n);
    CHECK(e.x == doctest::Approx(0.5f).epsilon(1e-3));
    CHECK(e.y == doctest::Approx(0.25f).epsilon(1e-3));
    CHECK(e.z == doctest::Approx(1.0f).epsilon(1e-3));
  }
}

TEST_CASE("EnvironmentLight: on, scope and the rendered scene") {
  auto s = session("<Group DEF='A'><EnvironmentLight DEF='Scoped' global='false'/>" +
                   std::string(kShape) + "</Group><Group>" + kShape +
                   "<EnvironmentLight DEF='Global'/><EnvironmentLight on='false'/></Group>");
  const auto lights = s->extractor().environmentLights();
  REQUIRE(lights.size() == 2);
  const EnvironmentLightDesc &scoped = lights[0].global ? lights[1] : lights[0];
  const EnvironmentLightDesc &global = lights[0].global ? lights[0] : lights[1];
  CHECK(scoped.node == s->scene().resolve("Scoped").get());
  auto &ex = s->extractor();
  REQUIRE(ex.itemCount() == 2);
  for (RenderItemId id = 0; id < ex.itemCount(); ++id) {
    const bool inA = ex.item(id).path.front() == s->scene().resolve("A").get();
    CHECK(environmentLightApplies(scoped, ex.item(id)) == inA);
    CHECK(environmentLightApplies(global, ex.item(id)));
  }
  // No diffuse source: no irradiance.
  CHECK_FALSE(irradianceCoefficients(global));
}

TEST_CASE("EnvironmentLight: irradiance projected from a diffuse cube map") {
  // A uniform linear environment of 0.5 evaluates to 0.5 everywhere.
  const auto uniform = projectIrradiance(faces({128, 128, 128, 128, 128, 128}), false);
  for (SFVec3f n : {SFVec3f{0, 1, 0}, SFVec3f{0.6f, 0, 0.8f}, SFVec3f{0, -1, 0}}) {
    const SFVec3f e = evalIrradiance(uniform, n);
    CHECK(e.x == doctest::Approx(128.0f / 255.0f).epsilon(0.01));
  }
  // The size of the faces does not matter, down to one texel each.
  for (int size : {1, 2, 3, 32}) {
    std::array<TexturePixels, 6> grey;
    for (auto &face : grey) {
      face.width = face.height = size;
      face.rgba.assign(static_cast<std::size_t>(size * size * 4), 255);
    }
    const auto c = projectIrradiance(grey, false);
    CHECK(evalIrradiance(c, {0, 1, 0}).x == doctest::Approx(1.0f).epsilon(0.005));
    CHECK(evalIrradiance(c, {0.6f, 0, 0.8f}).x == doctest::Approx(1.0f).epsilon(0.005));
  }
  // Only the top face lit (radiance 1): straight up receives most, straight
  // down almost none, and a side normal sits between. The exact cosine-weighted
  // irradiance / pi of a lit +Y face at the zenith is about 0.5.
  const auto top = projectIrradiance(faces({0, 0, 0, 0, 255, 0}), false);
  const float up = evalIrradiance(top, {0, 1, 0}).x;
  const float side = evalIrradiance(top, {1, 0, 0}).x;
  const float down = evalIrradiance(top, {0, -1, 0}).x;
  CHECK(up == doctest::Approx(0.5f).epsilon(0.15));
  CHECK(side < up);
  CHECK(down < side);
  CHECK(down < 0.05f);

  // Through the extractor: a ComposedCubeMapTexture diffuseTexture with
  // PixelTexture faces (sRGB-decoded) and a specular ImageCubeMapTexture ref.
  auto s = session(std::string("<EnvironmentLight><ComposedCubeMapTexture containerField='diffuseTexture'>") +
                   "<PixelTexture containerField='frontTexture' image='1 1 1 0'/>"
                   "<PixelTexture containerField='backTexture' image='1 1 1 0'/>"
                   "<PixelTexture containerField='leftTexture' image='1 1 1 0'/>"
                   "<PixelTexture containerField='rightTexture' image='1 1 1 0'/>"
                   "<PixelTexture containerField='topTexture' image='1 1 1 0xFF'/>"
                   "<PixelTexture containerField='bottomTexture' image='1 1 1 0'/>"
                   "</ComposedCubeMapTexture>"
                   "<ImageCubeMapTexture containerField='specularTexture' url='\"env.dds\"'/>"
                   "</EnvironmentLight>" + kShape);
  const auto lights = s->extractor().environmentLights();
  REQUIRE(lights.size() == 1);
  CHECK(lights[0].diffuseTexture.source == TextureRef::Source::Cube);
  CHECK(lights[0].specularTexture.source == TextureRef::Source::Cube);
  REQUIRE(lights[0].specularTexture.url.size() == 1);
  CHECK(lights[0].specularTexture.url[0] == "env.dds");
  const auto c = irradianceCoefficients(lights[0]);
  REQUIRE(c);
  // 1x1 faces sample the sphere coarsely; the zenith still dominates.
  const float zenith = evalIrradiance(*c, {0, 1, 0}).x;
  CHECK(zenith > 0.3f);
  CHECK(evalIrradiance(*c, {0, -1, 0}).x < zenith / 4);
}

TEST_CASE("environmentLights() and projectors() visit only the paths to their nodes") {
  std::string body;
  for (int i = 0; i < 200; ++i) body += "<Group><Shape><Box/></Shape></Group>";
  body += "<Transform translation='1 2 3'><EnvironmentLight/><TextureProjector/></Transform>";
  SessionOptions options;
  options.meshOptions.maxWalkVisits = 50; // a walk of the whole scene stops before the Transform
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>"), options);
  s->fullSnapshot();
  const auto lights = s->extractor().environmentLights();
  REQUIRE(lights.size() == 1);
  CHECK((lights[0].worldOrigin == x3d::core::SFVec3f{1, 2, 3}));
  CHECK(s->extractor().projectors().size() == 1);
}
