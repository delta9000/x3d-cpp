// render_hints_test.cpp — renderer hints the SDK reads for the host:
// §10.3.1 bboxDisplay, §18.4.9 TextureProperties hints, and §28.4.4-6 PDU
// whichGeometry.
#include "MaterialSystem.hpp"
#include "TextureExtract.hpp"
#include "PickSystem.hpp"
#include "SceneExtractor.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>

using namespace x3d::core;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::nodes;
using x3d::test::addChild;
using x3d::test::feq;
using x3d::test::setF;

namespace {
std::shared_ptr<X3DNode> boxShape(SFVec3f size) {
  auto box = createX3DNode("Box");
  setF(box, "size", std::any(size));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(box)));
  return shape;
}
} // namespace

TEST_CASE("bboxDisplay: one box per flagged placement, computed or authored") {
  auto shape = boxShape({2, 4, 6});
  auto inner = createX3DNode("Transform");
  setF(inner, "translation", std::any(SFVec3f{10, 0, 0}));
  setF(inner, "scale", std::any(SFVec3f{2, 2, 2}));
  setF(inner, "bboxDisplay", std::any(SFBool{true}));
  addChild(inner, shape);
  auto outer = createX3DNode("Group");
  setF(outer, "bboxDisplay", std::any(SFBool{true}));
  addChild(outer, inner);
  auto authored = createX3DNode("Group");
  setF(authored, "bboxDisplay", std::any(SFBool{true}));
  setF(authored, "bboxCenter", std::any(SFVec3f{1, 1, 1}));
  setF(authored, "bboxSize", std::any(SFVec3f{3, 3, 3}));
  addChild(authored, boxShape({1, 1, 1}));
  auto hidden = createX3DNode("Group"); // bboxDisplay FALSE: no box
  addChild(hidden, boxShape({1, 1, 1}));

  Scene scene;
  scene.addRootNode(outer);
  scene.addRootNode(authored);
  scene.addRootNode(hidden);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();

  const auto boxes = ex.boundingBoxDisplays();
  REQUIRE(boxes.size() == 3);
  // The Group: the Transform's scaled, translated box, in the Group's frame.
  CHECK(boxes[0].node == outer.get());
  CHECK_FALSE(boxes[0].authored);
  CHECK(feq(boxes[0].center.x, 10.0f));
  CHECK(feq(boxes[0].size.x, 4.0f));
  CHECK(feq(boxes[0].size.z, 12.0f));
  // The Transform: its children's box in its own frame; world adds the TRS.
  CHECK(boxes[1].node == inner.get());
  CHECK(boxes[1].path.size() == 2);
  CHECK(feq(boxes[1].center.x, 0.0f));
  CHECK(feq(boxes[1].size.y, 4.0f));
  CHECK(feq(boxes[1].world.transformPoint({0, 0, 0}).x, 10.0f));
  // Authored bboxSize wins over the geometry.
  CHECK(boxes[2].node == authored.get());
  CHECK(boxes[2].authored);
  CHECK(feq(boxes[2].center.y, 1.0f));
  CHECK(feq(boxes[2].size.z, 3.0f));
}

TEST_CASE("bboxDisplay: hidden shared placements contribute to computed bounds") {
  auto shape = boxShape({2, 4, 6});
  setF(shape, "bboxDisplay", std::any(SFBool{true}));
  auto left = createX3DNode("Transform");
  setF(left, "translation", std::any(SFVec3f{-10, 0, 0}));
  setF(left, "rotation", std::any(SFRotation{0, 0, 1, 1.5707963f}));
  addChild(left, shape);
  auto right = createX3DNode("Transform");
  setF(right, "translation", std::any(SFVec3f{10, 0, 0}));
  setF(right, "visible", std::any(SFBool{false}));
  addChild(right, shape);
  auto group = createX3DNode("Group");
  setF(group, "bboxDisplay", std::any(SFBool{true}));
  addChild(group, left);
  addChild(group, right);
  auto choice = createX3DNode("Switch");
  addChild(choice, shape); // No selected child.
  addChild(group, choice);

  Scene scene;
  scene.addRootNode(group);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);

  REQUIRE(ex.fullSnapshot().added.size() == 1);
  auto boxes = ex.boundingBoxDisplays();
  REQUIRE(boxes.size() == 3);
  CHECK(boxes[0].node == group.get());
  CHECK(feq(boxes[0].center.x, -0.5f));
  CHECK(feq(boxes[0].size.x, 23.0f));
  CHECK(boxes[1].node == shape.get());
  CHECK(boxes[1].path[1] == left.get());
  CHECK(feq(boxes[1].world.transformPoint({1, 0, 0}).y, 1.0f));
  CHECK(boxes[2].node == shape.get());
  CHECK(boxes[2].path[1] == right.get());
  CHECK(feq(boxes[2].world.transformPoint({0, 0, 0}).x, 10.0f));
  CHECK(feq(boxes[2].size.y, 4.0f));

  ctx.postEvent(shape.get(), "visible", SFBool{false});
  ctx.tick(1.0);
  const auto hidden = ex.delta();
  REQUIRE(hidden.removed.size() == 1);
  CHECK(hidden.added.empty());
  boxes = ex.boundingBoxDisplays();
  REQUIRE(boxes.size() == 3);
  CHECK(feq(boxes[0].size.x, 23.0f));
  CHECK(feq(boxes[1].size.y, 4.0f));
  CHECK(feq(boxes[2].size.y, 4.0f));

  ctx.postEvent(right.get(), "scale", SFVec3f{0, 1, 1});
  ctx.tick(2.0);
  ex.delta();
  boxes = ex.boundingBoxDisplays();
  REQUIRE(boxes.size() == 3);
  CHECK(feq(boxes[0].size.x, 22.0f));
  CHECK(feq(boxes[2].size.x, 2.0f));
  CHECK(feq(boxes[2].world.transformPoint({1, 0, 0}).x, 10.0f));
}

TEST_CASE("bboxDisplay: every bounded node type shows its box") {
  for (const char *type : {"Anchor", "Billboard", "CADAssembly", "CADFace", "CADLayer", "CADPart",
                           "Collision", "GaussianSplats", "GeoLOD", "GeoLocation", "GeoTransform", "Group",
                           "HAnimHumanoid", "HAnimJoint", "HAnimSegment", "HAnimSite", "LOD",
                           "LayoutGroup", "ParticleSystem", "PickableGroup", "ScreenGroup", "Shape",
                           "StaticGroup", "Switch", "Transform", "Viewport", "VolumeData",
                           "IsoSurfaceVolumeData", "SegmentedVolumeData", "Inline", "NurbsSet",
                           "CollidableShape", "CollidableOffset", "CollisionSpace"}) {
    CAPTURE(std::string(type));
    auto node = createX3DNode(type);
    REQUIRE(node);
    setF(node, "bboxDisplay", std::any(SFBool{true}));
    setF(node, "bboxSize", std::any(SFVec3f{1, 2, 3}));
    Scene scene;
    scene.addRootNode(node);
    X3DExecutionContext ctx;
    ctx.buildSceneGraph(scene);
    SceneExtractor ex(ctx, scene);
    ex.fullSnapshot();
    CHECK(ex.boundingBoxDisplays().size() == 1);
    setF(node, "bboxDisplay", std::any(SFBool{false}));
    CHECK(ex.boundingBoxDisplays().empty());
  }
}

TEST_CASE("bboxDisplay: boxes come and go with field changes and added nodes") {
  auto group = createX3DNode("Group");
  addChild(group, boxShape({1, 1, 1}));
  Scene scene;
  scene.addRootNode(group);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();
  CHECK(ex.boundingBoxDisplays().empty());

  double now = 0.0;
  const auto display = [&](const std::shared_ptr<X3DNode> &node, bool on) {
    ctx.postEvent(node.get(), "bboxDisplay", SFBool{on});
    ctx.tick(now += 1.0);
    ex.delta();
    return ex.boundingBoxDisplays().size();
  };
  CHECK(display(group, true) == 1);
  CHECK(display(group, false) == 0);

  auto added = boxShape({2, 2, 2});
  setF(added, "bboxDisplay", std::any(SFBool{true}));
  ctx.postEvent(group.get(), "addChildren", std::any(std::vector<std::shared_ptr<X3DNode>>{added}));
  ctx.tick(now += 1.0);
  ex.delta();
  const auto boxes = ex.boundingBoxDisplays();
  REQUIRE(boxes.size() == 1);
  CHECK(boxes[0].node == added.get());
  CHECK(display(added, false) == 0);
}

TEST_CASE("TextureProperties borderWidth, texturePriority and textureCompression reach the sampler") {
  auto props = createX3DNode("TextureProperties");
  auto tex = createX3DNode("ImageTexture");
  setF(tex, "textureProperties", std::any(std::shared_ptr<X3DNode>(props)));
  ExtendedSamplerParams defaults = extendedSamplerOf(tex);
  CHECK(defaults.borderWidth == 0);
  CHECK(defaults.texturePriority == 0.0f);
  CHECK(defaults.textureCompression == TextureCompression::Default);

  setF(props, "borderWidth", std::any(SFInt32{1}));
  setF(props, "texturePriority", std::any(SFFloat{0.75f}));
  setF(props, "textureCompression", std::any(TextureCompressionModeChoices::HIGH));
  auto material = createX3DNode("Material");
  setF(material, "diffuseTexture", std::any(std::shared_ptr<X3DNode>(tex)));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(material)));
  MaterialDesc m = materialOf(app.get());
  REQUIRE(m.textures.size() == 1);
  CHECK(m.textures[0].extSampler.borderWidth == 1);
  CHECK(feq(m.textures[0].extSampler.texturePriority, 0.75f));
  CHECK(m.textures[0].extSampler.textureCompression == TextureCompression::High);

  setF(props, "borderWidth", std::any(SFInt32{7}));
  setF(props, "texturePriority", std::any(SFFloat{3.0f}));
  ExtendedSamplerParams clamped = extendedSamplerOf(tex);
  CHECK(clamped.borderWidth == 1);
  CHECK(clamped.texturePriority == 1.0f);
}

TEST_CASE("DIS radio PDUs: whichGeometry selects the visualization") {
  auto receiver = createX3DNode("ReceiverPdu");
  setF(receiver, "bboxSize", std::any(SFVec3f{2, 2, 2}));
  auto signal = createX3DNode("SignalPdu");
  setF(signal, "whichGeometry", std::any(SFInt32{0}));
  auto silent = createX3DNode("TransmitterPdu");
  setF(silent, "whichGeometry", std::any(SFInt32{-1}));
  auto xf = createX3DNode("Transform");
  setF(xf, "translation", std::any(SFVec3f{0, 5, 0}));
  addChild(xf, receiver);
  addChild(xf, signal);
  addChild(xf, silent);

  Scene scene;
  scene.addRootNode(xf);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();

  auto visuals = ex.disPduVisuals();
  REQUIRE(visuals.size() == 2); // whichGeometry -1 draws nothing
  CHECK(visuals[0].node == receiver.get());
  CHECK(visuals[0].path == PathKey{xf.get(), receiver.get()});
  CHECK(visuals[0].whichGeometry == 1);
  CHECK(feq(visuals[0].bboxSize.x, 2.0f));
  CHECK(feq(visuals[0].world.transformPoint({0, 0, 0}).y, 5.0f));
  CHECK(visuals[1].node == signal.get());
  CHECK(visuals[1].whichGeometry == 0);

  // Values are read at call time.
  setF(receiver, "whichGeometry", std::any(SFInt32{3}));
  visuals = ex.disPduVisuals();
  CHECK(visuals[0].whichGeometry == 3);
}

TEST_CASE("DIS radio PDUs: geoCoords place the visual on the globe") {
  auto receiver = createX3DNode("ReceiverPdu");
  setF(receiver, "geoSystem", std::any(std::vector<std::string>{"GC"}));
  setF(receiver, "geoCoords", std::any(SFVec3d{6378137, 0, 0}));
  Scene scene;
  scene.addRootNode(receiver);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();
  auto visuals = ex.disPduVisuals();
  REQUIRE(visuals.size() == 1);
  const SFVec3f at = visuals[0].world.transformPoint({0, 0, 0});
  CHECK(at.x == doctest::Approx(6378137.0f).epsilon(1e-6));
  CHECK(std::fabs(at.y) < 1.0f);
  CHECK(std::fabs(at.z) < 1.0f);
}

TEST_CASE("bounds and picking skip MFNode geometry fields (RigidBody, NurbsSet)") {
  // RigidBody.geometry and NurbsSet.geometry are MFNode. The bounds, pick and
  // collision walks read a placement's geometry as Shape.geometry (SFNode) and
  // must not take these fields for it.
  auto body = createX3DNode("RigidBody");
  setF(body, "geometry", std::any(std::vector<std::shared_ptr<X3DNode>>{createX3DNode("CollidableShape")}));
  auto collection = createX3DNode("RigidBodyCollection");
  setF(collection, "bodies", std::any(std::vector<std::shared_ptr<X3DNode>>{body}));
  auto set = createX3DNode("NurbsSet");
  setF(set, "geometry", std::any(std::vector<std::shared_ptr<X3DNode>>{createX3DNode("NurbsPatchSurface")}));
  auto group = createX3DNode("Group");
  setF(group, "bboxDisplay", std::any(SFBool{true}));
  addChild(group, set);
  addChild(group, boxShape({2, 2, 2}));

  Scene scene;
  scene.addRootNode(collection);
  scene.addRootNode(group);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();

  const Aabb bounds = ctx.visibleSceneBounds();
  REQUIRE_FALSE(bounds.empty);
  CHECK(feq(bounds.size().x, 2.0f));
  const auto boxes = ex.boundingBoxDisplays();
  REQUIRE(boxes.size() == 1);
  CHECK(feq(boxes[0].size.x, 2.0f));
  // Picking and avatar collision walk the same placements.
  CHECK(ctx.pick(Ray{{0.0f, 0.0f, 10.0f}, {0.0f, 0.0f, -1.0f}}).hit);
}
