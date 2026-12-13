// scene_extractor_collision_proxy_test.cpp —  (campaign wave-4 fix): a Collision node's
// `proxy` geometry is collision-only and must never be emitted as a visible render
// item (ISO/IEC 19775-1 §23.4.2). The Collision `children` still render normally.
#include "SceneExtractor.hpp"
#include "GeometryFields.hpp"
#include "MaterialSystem.hpp"
#include "PickSystem.hpp"
#include "X3DParse.hpp"

#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <memory>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;

static std::shared_ptr<X3DNode> makeTriShape() {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point",
       std::any(std::vector<SFVec3f>{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}));
  auto tri = createX3DNode("TriangleSet");
  setF(tri, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(tri)));
  return shape;
}

TEST_CASE("scene extractor collision proxy: a Collision proxy is not rendered") {
  // Collision with one rendered child Shape + a proxy Shape (collision-only).
  auto collision = createX3DNode("Collision");
  auto child = makeTriShape();
  setF(collision, "children",
       std::any(std::vector<std::shared_ptr<X3DNode>>{child}));
  setF(collision, "proxy", std::any(std::shared_ptr<X3DNode>(makeTriShape())));

  Scene scene;
  scene.addRootNode(collision);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();

  // Only the child renders; the proxy is excluded (§23.4.2).
  REQUIRE(snap.added.size() == 1);
  CHECK(ex.item(snap.added.front()).path.back() == child.get());

  ctx.postEvent(collision.get(), "enabled", SFBool{false});
  ctx.tick(1.0);
  snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 1);
  CHECK(ex.item(snap.added.front()).path.back() == child.get());
}


TEST_CASE("Propagation ray queries return the collision proxy surface and its material") {
  auto doc = x3d::codec::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <Transform DEF='Outer' translation='3 0 0'>
    <Collision DEF='Obstacle'>
      <Shape DEF='Visual'><Box size='4 4 4'/></Shape>
      <Transform DEF='ProxyPlacement' containerField='proxy' translation='-2 0 0'
                 rotation='0 1 0 1.570796327' scale='1 2 3'>
        <Shape DEF='Proxy'>
          <Appearance>
            <AcousticProperties DEF='Surface' absorption='0.25' diffuse='0.5'
                                refraction='0.75' specular='0.125'/>
          </Appearance>
          <Box size='2 2 2'/>
        </Shape>
      </Transform>
    </Collision>
  </Transform>
</Scene></X3D>)");
  auto &scene = doc.scene;
  const auto def = [&](const char *name) { return scene.defs.at(name).get(); };
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  const Ray ray{{10, 0, 0}, {-1, 0, 0}};
  const auto visible = ctx.pick(ray);
  REQUIRE(visible.hit);
  CHECK(visible.node == def("Visual"));
  CHECK(visible.distance == doctest::Approx(5));

  const auto contact = ctx.collide(ray, 10.0f);
  REQUIRE(contact.hit);
  CHECK(contact.node == def("Proxy"));
  CHECK(contact.distance == doctest::Approx(6));
  CHECK(contact.point.x == doctest::Approx(4));
  CHECK(contact.path == extract::PathKey{def("Outer"), def("Obstacle"),
                                         def("ProxyPlacement"), def("Proxy")});
  CHECK(contact.normal.x == doctest::Approx(1));
  CHECK(contact.normal.y == doctest::Approx(0));
  CHECK(contact.normal.z == doctest::Approx(0));
  CHECK(contact.texCoord.x == doctest::Approx(0.5f));
  CHECK(contact.texCoord.y == doctest::Approx(0.5f));
  CHECK_FALSE(ctx.collide(ray, 5.5f).hit);
  CHECK_FALSE(ctx.collide(Ray{{10, 0, 1.5f}, {-1, 0, 0}}, 10.0f).hit);

  const auto appearance = geombounds::getNode(*contact.node, "appearance");
  const auto material = extract::materialOf(appearance.get());
  REQUIRE(material.acoustic);
  CHECK(material.acoustic->absorption == 0.25f);
  CHECK(material.acoustic->diffuse == 0.5f);
  CHECK(material.acoustic->refraction == 0.75f);
  CHECK(material.acoustic->specular == 0.125f);

  CHECK(ctx.postEvent(def("Surface"), "absorption", SFFloat{0.875f}) == FieldWriteResult::Ok);
  ctx.tick(1.0);
  const auto updated = extract::materialOf(appearance.get());
  REQUIRE(updated.acoustic);
  CHECK(updated.acoustic->absorption == 0.875f);
  CHECK(ctx.postEvent(def("Obstacle"), "enabled", SFBool{false}) == FieldWriteResult::Ok);
  ctx.tick(2.0);
  CHECK_FALSE(ctx.collide(ray, 10.0f).hit);
}

TEST_CASE("Shape extraction requires a visual placement with attached geometry") {
  const auto shape = makeTriShape();
  const auto empty = createX3DNode("Shape");
  const auto appearance = createX3DNode("Appearance");
  const auto material = createX3DNode("UnlitMaterial");
  setF(material, "emissiveColor", SFColor{0.25f, 0.5f, 0.75f});
  setF(appearance, "material", SFNode{material});
  setF(shape, "appearance", SFNode{appearance});
  setF(empty, "appearance", SFNode{appearance});

  const auto left = createX3DNode("Transform");
  const auto right = createX3DNode("Transform");
  setF(left, "translation", SFVec3f{-4, 0, 0});
  setF(right, "translation", SFVec3f{4, 0, 0});
  setF(left, "children", MFNode{shape, empty});
  setF(right, "children", MFNode{shape});
  const auto collision = createX3DNode("Collision");
  setF(collision, "proxy", SFNode{shape});
  const auto stray = createX3DNode("Box");

  Scene scene;
  scene.rootNodes = {left, right, collision, stray};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  const auto snapshot = ex.fullSnapshot();
  REQUIRE(snapshot.added.size() == 2);
  for (const auto id : snapshot.added) {
    const auto &item = ex.item(id);
    CHECK(item.path.back() == shape.get());
    const auto *root = item.path.front();
    REQUIRE((root == left.get() || root == right.get()));
    CHECK(item.worldTransform.transformPoint({}).x ==
          doctest::Approx(root == left.get() ? -4 : 4));
    CHECK(item.material.model == extract::MaterialModel::Unlit);
    CHECK(item.material.emissive == SFColor{0.25f, 0.5f, 0.75f});
  }
  CHECK(ex.item(snapshot.added.front()).geometry == ex.item(snapshot.added.back()).geometry);
  ctx.postEvent(shape.get(), "geometry", SFNode{});
  ctx.tick(1);
  const auto removed = ex.delta();
  CHECK(removed.added.empty());
  CHECK(removed.removed.size() == 2);
}
