// generated_cube_map_test.cpp — §34.4.2 GeneratedCubeMapTexture.
//
// The extractor surfaces a generated cube (TextureRef::generatedCube: node,
// update, size) for the consumer to render, and GeneratedCubeMapSystem resets
// update NEXT_FRAME_ONLY to none at the start of the frame after the one that
// drew it, emitting update_changed. Live update edits reach the render feed.
#include "RuntimeSessionDecl.hpp"
#include "X3DParse.hpp"

#include "doctest/doctest.h"

#include <any>
#include <string>

using namespace x3d::runtime;
using extract::TextureRef;
using Update = x3d::core::GeneratedCubeMapTextureUpdateChoices;

namespace {
const TextureRef *cubeRef(RuntimeSession &s) {
  for (extract::RenderItemId id = 0; id < s.extractor().itemCount(); ++id)
    for (const TextureRef &t : s.extractor().item(id).material.textures)
      if (t.generatedCube.node) return &t;
  return nullptr;
}

std::string update(RuntimeSession &s, const char *def) {
  return enumToken(*s.scene().resolve(def), "update", "?");
}

} // namespace

TEST_CASE("GeneratedCubeMapTexture: descriptor and NEXT_FRAME_ONLY reset (REQ-CUBE)") {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
<Shape><Appearance>
  <GeneratedCubeMapTexture DEF='G' update='NEXT_FRAME_ONLY' size='64'/>
</Appearance><Box/></Shape>
<Shape><Appearance><GeneratedCubeMapTexture DEF='H'/></Appearance>
  <Sphere/></Shape>
<ROUTE fromNode='G' fromField='update_changed' toNode='H' toField='set_update'/>
</Scene></X3D>)"));
  s->fullSnapshot();
  const TextureRef *ref = cubeRef(*s);
  REQUIRE(ref);
  CHECK(ref->source == TextureRef::Source::Cube);
  CHECK(ref->generatedCube.node == s->scene().resolve("G").get());
  CHECK(ref->generatedCube.size == 64);
  CHECK(ref->generatedCube.update == "NEXT_FRAME_ONLY");

  // The authored value is drawn after the first tick, reset at the second.
  s->tick(0);
  s->delta();
  CHECK(cubeRef(*s)->generatedCube.update == "NEXT_FRAME_ONLY");
  s->tick(0.1);
  CHECK(update(*s, "G") == "NONE");
  s->delta();
  CHECK(cubeRef(*s)->generatedCube.update == "NONE");

  // always persists.
  auto *g = s->scene().resolve("G").get();
  s->context().postEvent(g, "update", std::any(Update::ALWAYS));
  s->tick(0.2);
  s->tick(0.3);
  CHECK(update(*s, "G") == "ALWAYS");
  CHECK(update(*s, "H") == "ALWAYS"); // update_changed was routed

  // An event during tick N is drawn after N and reset at the start of N + 1,
  // and the reset reaches ROUTEs as update_changed.
  s->context().postEvent(g, "update", std::any(Update::NEXT_FRAME_ONLY));
  s->tick(0.4);
  s->delta();
  CHECK(update(*s, "G") == "NEXT_FRAME_ONLY");
  CHECK(cubeRef(*s)->generatedCube.update == "NEXT_FRAME_ONLY");
  s->tick(0.5);
  CHECK(update(*s, "G") == "NONE");
  CHECK(update(*s, "H") == "NONE");
}

TEST_CASE("generatedCubeMaps: origin, users and render flag (REQ-CUBE)") {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
<Transform translation='3 0 0' rotation='0 1 0 1.5707963'>
  <Shape><Appearance><GeneratedCubeMapTexture DEF='G' update='ALWAYS' size='32'/>
  </Appearance><Box/></Shape>
</Transform>
<Transform translation='-5 1 0'>
  <Shape><Appearance><GeneratedCubeMapTexture USE='G'/></Appearance><Sphere/></Shape>
  <Shape><Appearance><GeneratedCubeMapTexture DEF='H' size='16'/></Appearance><Cone/></Shape>
</Transform>
<Shape><Box/></Shape>
</Scene></X3D>)"));
  s->fullSnapshot();
  const auto cubes = s->extractor().generatedCubeMaps();
  REQUIRE(cubes.size() == 2);
  const auto &g = cubes[0].node == s->scene().resolve("G").get() ? cubes[0] : cubes[1];
  const auto &h = &g == &cubes[0] ? cubes[1] : cubes[0];
  CHECK(g.node == s->scene().resolve("G").get());
  CHECK(g.render);
  CHECK(g.size == 32);
  CHECK(g.update == "ALWAYS");
  REQUIRE(g.users.size() == 2);
  // Drawn from the first user's origin; both users are left out of it.
  const auto &first = s->extractor().item(g.users.front());
  CHECK(first.worldTransform.transformPoint({0, 0, 0}).x == doctest::Approx(g.worldOrigin.x));
  CHECK(g.worldOrigin.y == doctest::Approx(first.worldTransform.transformPoint({0, 0, 0}).y));
  CHECK(g.users[0] < g.users[1]);
  CHECK_FALSE(h.render);
  CHECK(h.update == "NONE");
  CHECK(h.size == 16);
  CHECK(h.users.size() == 1);
  CHECK(h.worldOrigin.x == doctest::Approx(-5.0f));
  CHECK(h.worldOrigin.y == doctest::Approx(1.0f));
}

TEST_CASE("generatedCubeMaps: an EnvironmentLight draws its cube from its origin") {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(R"(
<X3D profile='Full' version='4.1'><Scene>
<Transform translation='0 2 0'>
  <EnvironmentLight origin='1 0 0' rotation='0 1 0 1'>
    <GeneratedCubeMapTexture DEF='G' containerField='specularTexture' update='ALWAYS'/>
  </EnvironmentLight>
</Transform>
<Transform translation='7 0 0'>
  <Shape><Appearance><GeneratedCubeMapTexture USE='G'/></Appearance><Box/></Shape>
</Transform>
</Scene></X3D>)"));
  s->fullSnapshot();
  const auto cubes = s->extractor().generatedCubeMaps();
  REQUIRE(cubes.size() == 1);
  CHECK(cubes[0].worldOrigin.x == doctest::Approx(1.0f));
  CHECK(cubes[0].worldOrigin.y == doctest::Approx(2.0f));
  CHECK(cubes[0].users.size() == 1);
}

TEST_CASE("Cube-map refs carry the 3D texture transform (REQ-CUBE)") {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
<Shape><Appearance>
  <ComposedCubeMapTexture>
    <PixelTexture containerField='frontTexture' image='1 1 1 0xFF'/>
  </ComposedCubeMapTexture>
  <TextureTransform3D rotation='0 1 0 1.5707963'/>
</Appearance><Sphere/></Shape>
</Scene></X3D>)"));
  s->fullSnapshot();
  REQUIRE(s->extractor().itemCount() == 1);
  const TextureRef &t = s->extractor().item(0).material.textures.at(0);
  REQUIRE(t.source == TextureRef::Source::Cube);
  // The +Z lookup turns to +X (cubeLookupDirection), as for a 3D texture.
  const auto d = extract::cubeLookupDirection(t, nullptr, {0, 0, 1}, Mat4::identity());
  CHECK(d.x == doctest::Approx(1.0f).epsilon(1e-4));
  CHECK(d.z == doctest::Approx(0.0f).epsilon(1e-4));
}

TEST_CASE("cubeLookupDirection: generator, authored coordinates, eye to world") {
  TextureRef ref;
  ref.source = TextureRef::Source::Cube;
  // A camera turned to look down -X: eye +Z is world +X.
  const Mat4 eyeToWorld = Mat4::rotation(x3d::core::SFRotation{0, 1, 0, 1.5707963f});
  const x3d::core::SFVec3f eyeZ{0, 0, 1}, authored{0, 1, 0};
  auto d = extract::cubeLookupDirection(ref, nullptr, eyeZ, eyeToWorld);
  CHECK(d.x == doctest::Approx(1.0f).epsilon(1e-4)); // default reflection: eye -> world
  d = extract::cubeLookupDirection(ref, &authored, eyeZ, eyeToWorld);
  CHECK(d.y == doctest::Approx(1.0f)); // authored (s, t, r) as is
  ref.hasTexCoordGen = true;
  ref.texCoordGen.mode = extract::TexCoordGenMode::Coord; // object space: as is
  d = extract::cubeLookupDirection(ref, &authored, eyeZ, eyeToWorld);
  CHECK(d.z == doctest::Approx(1.0f));
  ref.texCoordGen.mode = extract::TexCoordGenMode::CameraSpaceNormal;
  d = extract::cubeLookupDirection(ref, &authored, eyeZ, eyeToWorld);
  CHECK(d.x == doctest::Approx(1.0f).epsilon(1e-4));
}
