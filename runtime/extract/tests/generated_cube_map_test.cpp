// generated_cube_map_test.cpp — §34.4.2 GeneratedCubeMapTexture.
//
// The extractor surfaces a generated cube (TextureRef::generatedCube: node,
// update, size) for the consumer to render, and GeneratedCubeMapSystem resets
// update NEXT_FRAME_ONLY to none at the start of the frame after the one that
// drew it, emitting update_changed. Live update edits reach the render feed.
#include "EnvironmentLight.hpp"
#include "LightSystem.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"

#include "doctest/doctest.h"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/GeneratedCubeMapTexture.hpp"

#include <algorithm>
#include <any>
#include <functional>
#include <random>
#include <set>
#include <string>
#include <unordered_set>
#include <vector>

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

namespace {

// The definition of generatedCubeMaps(): every active EnvironmentLight in walk
// order, then every live placement in scene order, read without any index.
std::vector<extract::GeneratedCubeMapDesc> scannedCubes(RuntimeSession &s,
                                                        const std::vector<extract::RenderItemId> &live) {
  std::vector<extract::GeneratedCubeMapDesc> out;
  const auto entry = [&](const TextureRef &r, SFVec3f origin) -> auto & {
    for (auto &d : out)
      if (d.node == r.generatedCube.node) return d;
    const auto &g = r.generatedCube;
    return out.emplace_back(extract::GeneratedCubeMapDesc{g.node, g.update, g.size, g.update != "NONE", origin, {}});
  };
  extract::LightSystem lights;
  const auto levels = s.context().forcedLodLevels();
  lights.forcedLodLevels = &levels;
  x3d::WalkBudget budget(x3d::kMaxGraphWalkVisits);
  for (const auto &light : lights.collectEnvironmentLights(
           s.scene(), s.context().geoProjection(), budget, s.context().cameraWorldPosition(),
           s.context().cameraWorldUp()))
    for (const auto *r : {&light.diffuseTexture, &light.specularTexture})
      if (r->generatedCube.node) entry(*r, light.worldOrigin);
  for (auto id : live) {
    const auto &item = s.extractor().item(id);
    const std::function<void(const std::vector<TextureRef> &)> scan = [&](const auto &refs) {
      for (const TextureRef &r : refs) {
        if (r.generatedCube.node) {
          auto &users = entry(r, item.worldTransform.transformPoint({0, 0, 0})).users;
          if (users.empty() || users.back() != id) users.push_back(id);
        }
        scan(r.multiStages);
      }
    };
    scan(item.material.textures);
    if (item.material.backMaterial) scan(item.material.backMaterial->textures);
    if (item.shaderProgram)
      for (const auto &field : item.shaderProgram->fields) scan(field.textures);
  }
  return out;
}

constexpr const char *kCubeScene = R"(
<Viewpoint DEF='V' position='0 0 10'/>
<Transform DEF='T0'><Shape><Appearance DEF='A0'><Material DEF='M0'/>
  <GeneratedCubeMapTexture DEF='C0' update='ALWAYS'/></Appearance><Box/></Shape></Transform>
<Transform DEF='T1' translation='1 0 0'>
  <Shape><Appearance DEF='A1'><Material DEF='M1'/><MultiTexture><PixelTexture image='1 1 1 0xFF'/>
    <GeneratedCubeMapTexture DEF='C1' size='32'/></MultiTexture></Appearance><Box/></Shape>
  <Shape><Appearance><Material/><Material containerField='backMaterial'>
    <GeneratedCubeMapTexture DEF='C2' containerField='emissiveTexture'/></Material></Appearance><Box/></Shape>
</Transform>
<Transform DEF='T2'><Shape><Appearance DEF='A2'><Material DEF='M2'/>
  <ComposedShader language='GLSL'>
    <field name='env' type='SFNode' accessType='inputOutput'><GeneratedCubeMapTexture DEF='C3'/></field>
    <field name='stages' type='SFNode' accessType='inputOutput'><MultiTexture><PixelTexture image='1 1 1 0xFF'/>
      <GeneratedCubeMapTexture DEF='C5'/></MultiTexture></field>
    <ShaderPart type='VERTEX'><![CDATA[void main(){}]]></ShaderPart>
    <ShaderPart type='FRAGMENT'><![CDATA[void main(){}]]></ShaderPart>
  </ComposedShader></Appearance><Sphere/></Shape></Transform>
<Switch DEF='S0' whichChoice='0'>
  <Group><Shape><Appearance USE='A0'/><Cone/></Shape>
    <EnvironmentLight DEF='E0' global='false'>
      <GeneratedCubeMapTexture DEF='C4' containerField='diffuseTexture'/></EnvironmentLight></Group>
  <Transform translation='0 7 0'><Shape><Appearance><GeneratedCubeMapTexture USE='C1'/></Appearance><Box/></Shape></Transform>
</Switch>
<LOD DEF='L0' range='15'>
  <Group><Shape><Appearance USE='A1'/><Box/></Shape><EnvironmentLight>
    <GeneratedCubeMapTexture USE='C1' containerField='specularTexture'/></EnvironmentLight></Group>
  <Shape><Box/></Shape>
</LOD>
<Transform DEF='T3' translation='0 3 0'><EnvironmentLight DEF='E1' on='false' origin='1 0 0'>
  <GeneratedCubeMapTexture USE='C0' containerField='specularTexture'/></EnvironmentLight></Transform>
<Transform DEF='T4' translation='0 -3 0'><Transform USE='T3'/></Transform>
<Inline DEF='I0' url='"cube.x3d"' load='false'/>
)";

// Random edits on the scene in `body`, each checked against scannedCubes().
struct CubeWorld {
  std::unique_ptr<RuntimeSession> s;
  std::set<extract::RenderItemId> live;
  std::vector<std::shared_ptr<X3DNode>> added;
  std::mt19937 random;
  double now = 0;
  std::size_t withUsers = 0, lightFirst = 0, incremental = 0;

  CubeWorld(unsigned seed, const std::string &body) : random(seed) {
    const auto scene = [](const std::string &text) {
      return x3d::codec::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + text + "</Scene></X3D>");
    };
    SessionOptions options;
    options.inlineResolver = [scene](const auto &, const std::string &) {
      return std::make_shared<Scene>(std::move(scene(R"(<Shape><Appearance>
        <GeneratedCubeMapTexture update='ALWAYS'/></Appearance><Box/></Shape><EnvironmentLight>
        <GeneratedCubeMapTexture containerField='diffuseTexture'/></EnvironmentLight>)").scene));
    };
    s = RuntimeSession::create(scene(body), std::move(options));
    s->tick(now);
    reset();
  }
  std::size_t below(std::size_t n) { return random() % n; }
  std::string name(const char *prefix, std::size_t count) { return prefix + std::to_string(below(count)); }
  X3DNode *node(const std::string &def) { return s->scene().resolve(def).get(); }
  void post(const std::string &def, const char *field, std::any value) {
    if (auto *n = node(def)) s->context().postEvent(n, field, std::move(value));
  }
  void reset() {
    const auto all = s->fullSnapshot().added;
    live = {all.begin(), all.end()};
  }

  void edit() {
    static constexpr Update updates[] = {Update::NONE, Update::NEXT_FRAME_ONLY, Update::ALWAYS};
    const auto update = updates[below(3)];
    const SFVec3f place{float(below(9)) - 4, float(below(5)), 0};
    switch (below(15)) {
    case 0: post(name("C", 6), "update", update); break;
    case 1: { // a field write outside the event cascade
      if (auto *n = node(name("C", 6))) (void)s->context().writeField(n, "update", std::any(update));
      break;
    }
    case 2: { // a setter call the context never sees, then a material edit
      if (auto n = std::dynamic_pointer_cast<x3d::nodes::GeneratedCubeMapTexture>(s->scene().resolve(name("C", 6))))
        n->setUpdate(update);
      post(name("M", 3), "transparency", float(below(4)) / 4);
      break;
    }
    case 3: post(name("M", 3), "transparency", float(below(4)) / 4); break;
    case 4:
    case 5: post(name("T", 5), "translation", place); break;
    case 6: post("S0", "whichChoice", int(below(3)) - 1); break;
    case 7: post("V", "position", SFVec3f{0, 0, below(2) ? 10.0f : 30.0f}); break;
    case 8: post(name("E", 2), "on", bool(below(2))); break;
    case 9: post(name("E", 2), below(2) ? "origin" : "rotation", std::any(place)); break;
    case 10: post(name("E", 2), "global", bool(below(2))); break;
    case 11: { // a shared cube, a new one, another texture or none
      std::shared_ptr<X3DNode> texture = s->scene().resolve(name("C", 6));
      if (const auto kind = below(5); kind == 0) texture = nullptr;
      else if (kind == 1) texture = s->createNodes("<GeneratedCubeMapTexture update='ALWAYS'/>")[0];
      else if (kind == 2) texture = s->createNodes("<PixelTexture image='1 1 1 0xFF'/>")[0];
      post(name("A", 3), "texture", texture);
      break;
    }
    case 12: { // a new user, light or plain shape
      static const char *const kinds[] = {
          ("<Transform translation='2 2 2'><Shape><Appearance><GeneratedCubeMapTexture update='ALWAYS'/>"
           "</Appearance><Box/></Shape></Transform>"),
          "<EnvironmentLight origin='0 4 0'><GeneratedCubeMapTexture containerField='diffuseTexture'/></EnvironmentLight>",
          "<EnvironmentLight/>", "<Shape><Box/></Shape>"};
      const auto made = s->createNodes(kinds[below(std::size(kinds))])[0];
      added.push_back(made);
      post(name("T", 5), "addChildren", x3d::core::MFNode{made});
      break;
    }
    case 13: {
      if (added.empty()) break;
      const auto at = added.begin() + below(added.size());
      for (int i = 0; i < 5; ++i) post("T" + std::to_string(i), "removeChildren", x3d::core::MFNode{*at});
      added.erase(at);
      break;
    }
    default: post("I0", "load", bool(below(2)));
    }
  }

  void check() {
    // scene_extractor_scoped_selection_test compares the order with fresh snapshots.
    const auto &order = s->extractor().placementOrder();
    REQUIRE(std::set<extract::RenderItemId>(order.begin(), order.end()) == live);
    REQUIRE(order.size() == live.size());
    const auto expected = scannedCubes(*s, order);
    const auto got = s->extractor().generatedCubeMaps();
    REQUIRE(got.size() == expected.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
      CHECK(got[i].node == expected[i].node);
      CHECK(got[i].update == expected[i].update);
      CHECK(got[i].size == expected[i].size);
      CHECK(got[i].render == expected[i].render);
      CHECK((got[i].worldOrigin == expected[i].worldOrigin));
      CHECK(got[i].users == expected[i].users);
      withUsers += !got[i].users.empty();
      lightFirst += i == 0 && got[i].users.empty();
    }
  }

  void step() {
    for (std::size_t i = 0, n = 1 + below(3); i < n; ++i) edit();
    s->tick(now += 0.1);
    if (below(5) == 0) check(); // the previous delta's items, the new scene's lights
    if (below(8) == 0) s->tick(now += 0.1); // a tick no delta reads
    if (below(10) == 0) {
      reset();
    } else {
      const auto delta = s->delta();
      for (auto id : delta.removed) live.erase(id);
      live.insert(delta.added.begin(), delta.added.end());
      incremental += !delta.replacement;
    }
    check();
  }
};

} // namespace

TEST_CASE("generatedCubeMaps equals a scan of every live placement after random edits") {
  std::size_t withUsers = 0, lightFirst = 0, incremental = 0;
  for (const std::string &body : {std::string(kCubeScene),
                                  kCubeScene + std::string(R"(<Shape><Appearance><RenderedTexture><EnvironmentLight>
                                    <GeneratedCubeMapTexture USE='C2' containerField='diffuseTexture'/></EnvironmentLight>
                                    <Shape><Appearance USE='A0'/><Box/></Shape></RenderedTexture></Appearance><Box/></Shape>)"),
                                  std::string("<Viewpoint DEF='V'/><Transform DEF='T0'><EnvironmentLight DEF='E0'/>"
                                              "<Shape><Appearance DEF='A0'><Material DEF='M0'/></Appearance><Box/></Shape>"
                                              "</Transform><Group><Transform DEF='T1'/></Group><Inline DEF='I0' url='\"cube.x3d\"' load='false'/>")})
    for (unsigned seed = 1; seed <= 12; ++seed) {
      CAPTURE(seed);
      CubeWorld world(seed, body);
      for (int step = 0; step < 60; ++step) {
        CAPTURE(step);
        world.step();
      }
      withUsers += world.withUsers;
      lightFirst += world.lightFirst;
      incremental += world.incremental;
    }
  CHECK(withUsers > 500);
  CHECK(lightFirst > 100);
  CHECK(incremental > 500);
  MESSAGE(withUsers << " cubes with users, " << lightFirst << " lights first, " << incremental << " incremental deltas");
}

TEST_CASE("generatedCubeMaps follows a material that gains or loses its cube in a material update") {
  CubeWorld world(1, "<Shape><Appearance DEF='A0'><Material DEF='M0'/></Appearance><Box/></Shape>");
  auto &appearance = dynamic_cast<x3d::nodes::Appearance &>(*world.node("A0"));
  const auto refresh = [&](std::shared_ptr<x3d::nodes::X3DAppearanceChildNode> texture, float transparency) {
    // The context does not see the setter: the next material edit reads it.
    appearance.setTexture(std::dynamic_pointer_cast<x3d::nodes::X3DTextureNode>(texture));
    world.post("M0", "transparency", transparency);
    world.s->tick(world.now += 0.1);
    const auto delta = world.s->delta();
    CHECK_FALSE(delta.replacement);
    CHECK(delta.updatedMaterial.size() == 1);
    world.check();
    return world.s->extractor().generatedCubeMaps().size();
  };
  CHECK(refresh(nullptr, 0.1f) == 0);
  CHECK(refresh(std::make_shared<x3d::nodes::GeneratedCubeMapTexture>(), 0.2f) == 1);
  CHECK(refresh(nullptr, 0.3f) == 0);
}

TEST_CASE("the EnvironmentLight walk visits only the paths it is given") {
  std::string body = "<Group DEF='G'><Transform DEF='T'><EnvironmentLight DEF='E'/></Transform>";
  for (int i = 0; i < 500; ++i) body += "<Group><Shape><Box/></Shape></Group>";
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene>" + body + "</Group></Scene></X3D>"));
  const auto visits = [&](const std::unordered_set<const X3DNode *> *paths) {
    extract::LightSystem lights;
    lights.environmentPaths = paths;
    x3d::WalkBudget budget(x3d::kMaxGraphWalkVisits);
    CHECK(lights.collectEnvironmentLights(s->scene(), s->context().geoProjection(), budget, {}).size() == 1);
    return x3d::kMaxGraphWalkVisits - budget.remaining;
  };
  const std::unordered_set<const X3DNode *> paths{s->scene().resolve("G").get(), s->scene().resolve("T").get(),
                                                 s->scene().resolve("E").get()};
  CHECK(visits(nullptr) > 1000);
  CHECK(visits(&paths) == 3);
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
