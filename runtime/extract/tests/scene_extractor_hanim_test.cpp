#include "GeometryFields.hpp"
#include "HAnimJointLimits.hpp"
#include "RuntimeSession.hpp"
#include "SceneExtractor.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "XmlWriter.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "doctest/doctest.h"

#include <any>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace {
void set(const std::shared_ptr<X3DNode> &node, const char *name, const std::any &value) {
  for (const auto &field : node->fields())
    if (field.x3dName == name && field.set) { field.set(*node, value); return; }
}

std::shared_ptr<X3DNode> shapeWith(const std::shared_ptr<X3DNode> &coord) {
  auto geom = createX3DNode("IndexedFaceSet");
  set(geom, "coord", std::shared_ptr<X3DNode>(coord));
  set(geom, "coordIndex", std::vector<int>{0, 1, 2, -1, 0, 2, 3, -1});
  auto shape = createX3DNode("Shape");
  set(shape, "geometry", std::shared_ptr<X3DNode>(geom));
  return shape;
}
}

TEST_CASE("HAnim skin placement, corner remap, pose delta and snapshot") {
  auto coord = createX3DNode("Coordinate");
  set(coord, "point", std::vector<SFVec3f>{{0,0,0}, {1,0,0}, {1,1,0}, {0,1,0}});
  auto skin = shapeWith(coord);
  auto joint = createX3DNode("HAnimJoint");
  auto segment = createX3DNode("HAnimSegment");
  auto segmentCoord = createX3DNode("Coordinate");
  set(segmentCoord, "point", std::vector<SFVec3f>{{0,0,0}, {1,0,0}, {1,1,0}, {0,1,0}});
  set(segment, "coord", std::shared_ptr<X3DNode>(segmentCoord));
  auto displacer = createX3DNode("HAnimDisplacer");
  set(displacer, "coordIndex", std::vector<int>{0});
  set(displacer, "displacements", std::vector<SFVec3f>{{0,0,1}});
  set(segment, "displacers", std::vector<std::shared_ptr<X3DNode>>{displacer});
  set(segment, "children", std::vector<std::shared_ptr<X3DNode>>{shapeWith(segmentCoord)});
  set(joint, "children", std::vector<std::shared_ptr<X3DNode>>{segment});
  auto jointDisplacer = createX3DNode("HAnimDisplacer");
  set(jointDisplacer, "coordIndex", std::vector<int>{1});
  set(jointDisplacer, "displacements", std::vector<SFVec3f>{{0,0,1}});
  set(joint, "displacers", std::vector<std::shared_ptr<X3DNode>>{jointDisplacer});
  auto humanoid = createX3DNode("HAnimHumanoid");
  set(humanoid, "skinCoord", std::shared_ptr<X3DNode>(coord));
  set(humanoid, "skin", std::vector<std::shared_ptr<X3DNode>>{skin});
  set(humanoid, "skeleton", std::vector<std::shared_ptr<X3DNode>>{joint});
  set(humanoid, "joints", std::vector<std::shared_ptr<X3DNode>>{joint});
  set(humanoid, "segments", std::vector<std::shared_ptr<X3DNode>>{segment});
  set(humanoid, "sites", std::vector<std::shared_ptr<X3DNode>>{createX3DNode("HAnimSite")});
  Scene scene;
  scene.addRootNode(humanoid);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.buildFrom(scene);
  SceneExtractor extractor(ctx, scene);
  auto first = extractor.fullSnapshot();
  REQUIRE(first.added.size() == 2); // one skin, one rigid Segment; no references.
  const auto skinId = first.added[1];
  const auto &item = extractor.item(skinId);
  REQUIRE(item.skin.has_value());
  CHECK(item.mesh->sourceCoordIndex == std::vector<std::uint32_t>{0,1,2,0,2,3});
  CHECK(item.mesh->sourceCoordIndex.size() == item.mesh->positions.size());
  const auto bind = extractor.deformedMesh(skinId);
  CHECK(bind.positions == item.mesh->positions); // rest pose: deformed == bind

  const auto restBinding = extractor.item(skinId).skin->binding;
  REQUIRE(ctx.writeField(joint.get(), "rotation", std::any(SFRotation{0,0,1,1})) ==
          FieldWriteResult::Ok);
  ctx.tick(1.0);
  auto changed = extractor.delta();
  CHECK(changed.updatedSkinPose == std::vector<RenderItemId>{skinId});
  CHECK(changed.updatedGeometry.empty());
  const auto version = extractor.item(skinId).skin->poseVersion;
  CHECK(version > 0);
  extractor.fullSnapshot();
  CHECK(extractor.item(skinId).skin->poseVersion == version);
  CHECK(extractor.item(skinId).skin->binding == restBinding); // pose change: no recompile

  REQUIRE(ctx.writeField(displacer.get(), "weight", std::any(1.0f)) ==
          FieldWriteResult::Ok);
  ctx.tick(2.0);
  auto segmentChange = extractor.delta();
  CHECK(segmentChange.updatedGeometry == std::vector<RenderItemId>{first.added[0]});
  CHECK(segmentChange.updatedSkinPose.empty());
  // Segment displacer (0,0,1) at weight 1 moves the Segment mesh's point 0.
  CHECK(extractor.item(first.added[0]).mesh->positions[0].z == 1.0f);
  CHECK(extractor.item(first.added[0]).mesh->positions[1].z == 0.0f);
  // The authored Coordinate is untouched.
  CHECK(std::dynamic_pointer_cast<Coordinate>(segmentCoord)->getPoint()[0].z == 0.0f);

  const auto oldBinding = extractor.item(skinId).skin->binding;
  REQUIRE(ctx.writeField(jointDisplacer.get(), "weight", std::any(0.5f)) ==
          FieldWriteResult::Ok);
  ctx.tick(2.5);
  auto weightChange = extractor.delta();
  CHECK(weightChange.updatedSkinPose == std::vector<RenderItemId>{skinId});
  CHECK(extractor.item(skinId).skin->binding == oldBinding); // weight is pose, not binding
  REQUIRE(ctx.writeField(joint.get(), "skinCoordWeight", std::any(std::vector<float>{1.0f})) ==
          FieldWriteResult::Ok);
  ctx.tick(3.0);
  auto bindingChange = extractor.delta();
  CHECK(bindingChange.updatedSkinPose == std::vector<RenderItemId>{skinId});
  CHECK(extractor.item(skinId).skin->binding != oldBinding);
}

TEST_CASE("HAnim skin accepts direct geometry") {
  auto coord = createX3DNode("Coordinate");
  set(coord, "point", std::vector<SFVec3f>{{0,0,0}, {1,0,0}, {0,1,0}});
  auto geom = createX3DNode("TriangleSet");
  set(geom, "coord", std::shared_ptr<X3DNode>(coord));
  auto humanoid = createX3DNode("HAnimHumanoid");
  set(humanoid, "skinCoord", std::shared_ptr<X3DNode>(coord));
  set(humanoid, "skin", std::vector<std::shared_ptr<X3DNode>>{geom});
  Scene scene;
  scene.addRootNode(humanoid);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor extractor(ctx, scene);
  auto snapshot = extractor.fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  CHECK(extractor.item(snapshot.added.front()).mesh->sourceCoordIndex ==
        std::vector<std::uint32_t>{0,1,2});
}

TEST_CASE("HAnim joint references do not introduce a second spatial placement on a live edit") {
  auto human = std::make_shared<HAnimHumanoid>();
  auto parent = std::make_shared<HAnimJoint>();
  auto child = std::make_shared<HAnimJoint>();
  human->setTranslation({2, 0, 0});
  parent->setTranslation({3, 0, 0});
  child->setTranslation({4, 0, 0});
  parent->setChildren({child});
  human->setSkeleton({parent});
  Scene scene;
  scene.addRootNode(human);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.postEvent(human.get(), "joints", MFNode{child});
  ctx.tick(1);
  CHECK(ctx.worldTransformAny(child.get()).transformPoint({}).x == 9);
  CHECK(ctx.worldTransformUnder(human.get(), child.get()).transformPoint({}).x == 0);
  ctx.postEvent(human.get(), "skeleton", MFNode{child});
  ctx.tick(2);
  CHECK(ctx.worldTransformAny(child.get()).transformPoint({}).x == 6);
  CHECK(ctx.worldTransformUnder(human.get(), child.get()).transformPoint({}).x == 6);
  ctx.postEvent(human.get(), "skeleton", MFNode{});
  ctx.tick(3);
  CHECK(ctx.worldTransformAny(child.get()).transformPoint({}).x == 0);
}

TEST_CASE("X3D 4.0 HAnimHumanoid keeps typed references and informational fields") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <HAnimHumanoid DEF="Human" name="human" description="A small rig" info='"author=Example"'
                   translation="1 0 0" version="2.0" skeletalConfiguration="CUSTOM" jointBindingPositions="0 0 0">
      <HAnimJoint DEF="Root" name="humanoid_root" containerField="skeleton">
        <HAnimSegment DEF="Segment" name="sacrum">
          <HAnimSite DEF="Site" name="eye_view"><Viewpoint/></HAnimSite>
        </HAnimSegment>
      </HAnimJoint>
      <HAnimJoint USE="Root" containerField="joints"/>
      <HAnimSegment USE="Segment" containerField="segments"/>
      <HAnimSite USE="Site" containerField="sites"/>
      <HAnimSite USE="Site" containerField="viewpoints"/>
      <HAnimMotion DEF="Motion" name="walk" enabled="false"/>
    </HAnimHumanoid>
    <Group DEF="Wrong"/>
  </Scene></X3D>)");
  doc = x3d::codec::parseDocument(x3d::codec::XmlWriter{}.writeDocument(doc));
  const auto human = std::dynamic_pointer_cast<HAnimHumanoid>(doc.scene.resolve("Human"));
  const auto wrong = doc.scene.resolve("Wrong");
  REQUIRE(human);
  REQUIRE(wrong);
  CHECK(human->getName() == "human");
  CHECK(human->getDescription() == "A small rig");
  CHECK(human->getInfo() == MFString{"author=Example"});
  CHECK(human->getSkeletalConfiguration() == "CUSTOM");
  CHECK(human->getVersion() == HanimVersionChoices::_2_0);
  CHECK(human->getTranslation() == SFVec3f{1, 0, 0});

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  const auto checkReference = [&](std::string_view field, const char *def, const MFNode &nodes) {
    const auto target = doc.scene.resolve(def);
    REQUIRE(target);
    CHECK(nodes == MFNode{target});
    CHECK(ctx.writeField(human.get(), std::string(field), MFNode{wrong}) == FieldWriteResult::Filtered);
    CHECK(nodes == MFNode{target});
  };
  checkReference("skeleton", "Root", human->getSkeleton());
  checkReference("joints", "Root", human->getJoints());
  checkReference("segments", "Segment", human->getSegments());
  checkReference("sites", "Site", human->getSites());
  checkReference("viewpoints", "Site", human->getViewpoints());
  checkReference("motions", "Motion", human->getMotions());
  CHECK(ctx.writeField(human.get(), "version", HanimVersionChoices::_2_1) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(human.get(), "set_version", SFString{"2.1"}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(human.get(), "loa", SFInt32{5}) == FieldWriteResult::Filtered);
  CHECK(human->getVersion() == HanimVersionChoices::_2_0);
  CHECK(human->getLoa() == -1);
}

TEST_CASE("HAnim partial bind pose supplies independent coordinates and normals to skin consumers") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <HAnimHumanoid DEF="Human" name="human" translation="10 0 0"
                   skeletalConfiguration="CUSTOM" jointBindingPositions="1 0 0">
      <HAnimJoint DEF="Root" name="humanoid_root" containerField="skeleton" translation="1 0 0">
        <HAnimJoint DEF="Hip" name="l_hip" translation="3 0 0" skinCoordIndex="0 1 2" skinCoordWeight="1 1 1"/>
      </HAnimJoint>
      <HAnimJoint USE="Root" containerField="joints"/>
      <HAnimJoint USE="Hip" containerField="joints"/>
      <Coordinate DEF="Source" containerField="skinCoord" point="0 0 0 1 0 0 0 1 0"/>
      <CoordinateDouble DEF="Bind" containerField="skinBindingCoords" point="2 0 0 3 0 0 2 1 0"/>
      <Normal DEF="SourceNormal" containerField="skinNormal" vector="0 0 1"/>
      <Normal DEF="BindNormal" containerField="skinBindingNormals" vector="1 0 0"/>
      <Shape containerField="skin"><IndexedFaceSet coordIndex="0 1 2 -1" normalIndex="0 0 0 -1">
        <Coordinate USE="Source"/><Normal USE="SourceNormal"/>
      </IndexedFaceSet></Shape>
    </HAnimHumanoid>
  </Scene></X3D>)");
  doc = x3d::codec::parseDocument(x3d::codec::XmlWriter{}.writeDocument(doc));
  const auto human = std::dynamic_pointer_cast<HAnimHumanoid>(doc.scene.resolve("Human"));
  const auto bind = doc.scene.resolve("Bind");
  REQUIRE(human);
  REQUIRE(bind);
  CHECK(human->getJointBindingPositions() == MFVec3f{{1, 0, 0}});
  CHECK(human->getJointBindingRotations().empty());
  CHECK(human->getJointBindingScales().empty());
  CHECK(human->getSkinBindingCoords() == bind);
  CHECK(human->getSkinBindingNormals() == doc.scene.resolve("BindNormal"));

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  SceneExtractor extractor(ctx, doc.scene);
  const auto initial = extractor.fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  const auto id = initial.added.front();
  REQUIRE(extractor.item(id).skin);
  const auto binding = extractor.item(id).skin->binding;
  CHECK(binding->diagnostics.empty());
  CHECK(binding->bindPositions.front() == SFVec3f{2, 0, 0});
  CHECK(binding->bindNormals == MFVec3f{{1, 0, 0}});
  const auto pose = hanim::evaluatePose(*binding, ctx.geoProjection());
  REQUIRE(pose.palette.size() == 2);
  CHECK(pose.palette[1].transformPoint(binding->bindPositions.front()) == SFVec3f{4, 0, 0});
  CHECK(extractor.deformedMesh(id).positions.front() == SFVec3f{4, 0, 0});
  CHECK(extractor.deformedMesh(id).normals.front() == SFVec3f{1, 0, 0});
  CHECK(extractor.item(id).worldTransform.transformPoint({}) == SFVec3f{10, 0, 0});

  CHECK(ctx.writeField(human.get(), "skinBindingNormals", SFNode{bind}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(human.get(), "jointBindingScales", MFVec3f{{1, 0, 1}}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(human.get(), "skin", MFNode{bind}) == FieldWriteResult::Filtered);
  REQUIRE(ctx.writeField(bind.get(), "point", MFVec3d{{3, 0, 0}, {4, 0, 0}, {3, 1, 0}}) ==
          FieldWriteResult::Ok);
  ctx.tick(1);
  CHECK(extractor.delta().updatedSkinPose == std::vector{id});
  CHECK(extractor.deformedMesh(id).positions.front() == SFVec3f{5, 0, 0});
}

TEST_CASE("HAnim direct skin geometry generates the same bind normals as a Shape") {
  // X3D §26.3.2 permits the same IndexedFaceSet directly in skin or inside a Shape.
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <HAnimHumanoid name="human" skeletalConfiguration="CUSTOM" jointBindingPositions="0 0 0">
      <HAnimJoint DEF="Root" name="humanoid_root" containerField="skeleton">
        <HAnimJoint DEF="Hip" name="sacroiliac" skinCoordIndex="2 0 1" skinCoordWeight="1 1 1"/>
      </HAnimJoint>
      <HAnimJoint USE="Root" containerField="joints"/>
      <HAnimJoint USE="Hip" containerField="joints"/>
      <Coordinate DEF="Source" containerField="skinCoord" point="0 0 0 1 0 0 0 1 0"/>
      <Coordinate containerField="skinBindingCoords" point="1 0 0 0 1 0 1 0 1"/>
      <IndexedFaceSet DEF="Faces" containerField="skin" coordIndex="0 1 2 -1">
        <Coordinate USE="Source"/>
      </IndexedFaceSet>
      <Shape containerField="skin"><IndexedFaceSet USE="Faces"/></Shape>
    </HAnimHumanoid>
    <Shape><IndexedFaceSet USE="Faces"/></Shape>
  </Scene></X3D>)"));
  session->tick(0);
  const auto ids = session->fullSnapshot().added;
  REQUIRE(ids.size() == 3);
  auto &ex = session->extractor();
  const MFVec3f bind{{1,0,0}, {0,1,0}, {1,0,1}};
  const auto check = [&](float scale) {
    // The binding triangle has edges (-scale,1,0) and (0,0,1).
    for (auto id : {ids[0], ids[1]}) {
      REQUIRE(ex.item(id).skin);
      CHECK(ex.item(id).mesh->positions == bind);
      CHECK(ex.skinStream(id).cornerNormal == ex.skinStream(ids[1]).cornerNormal);
      const auto mesh = ex.deformedMesh(id);
      CHECK(mesh.positions == MFVec3f{{scale,0,0}, {0,1,0}, {scale,0,1}});
      CHECK(ex.skinFrame(id).posedPositions == mesh.positions);
      REQUIRE(mesh.normals.size() == 3);
      for (const auto &n : mesh.normals) {
        CHECK(n.x == doctest::Approx(1 / std::sqrt(1 + scale * scale)));
        CHECK(n.y == doctest::Approx(scale * n.x));
        CHECK(n.z == doctest::Approx(0));
      }
    }
    // A USE outside the humanoid still faces +Z.
    CHECK_FALSE(ex.item(ids[2]).skin);
    CHECK(ex.deformedMesh(ids[2]).normals == MFVec3f(3, SFVec3f{0,0,1}));
  };
  check(1);
  REQUIRE(session->context().writeField(session->scene().resolve("Root").get(), "scale",
                                         SFVec3f{2,1,1}) == FieldWriteResult::Ok);
  session->tick(1);
  CHECK(session->delta().updatedSkinPose == std::vector{ids[0], ids[1]});
  check(2);
}

TEST_CASE("HAnim generated skin normals come from the binding pose") {
  // ISO/IEC 19774-1 §6.2: skinBindingCoords is the mesh the joints move. The
  // binding triangle faces +X, while the skinCoord triangle faces +Z.
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <HAnimHumanoid name="human" skeletalConfiguration="CUSTOM" jointBindingPositions="0 0 0">
      <HAnimJoint DEF="Root" name="humanoid_root" containerField="skeleton"
                  skinCoordIndex="0 1 2" skinCoordWeight="1 1 1"/>
      <HAnimJoint USE="Root" containerField="joints"/>
      <Coordinate DEF="Source" containerField="skinCoord" point="0 0 0 1 0 0 0 1 0"/>
      <Coordinate DEF="Bind" containerField="skinBindingCoords" point="0 0 0 0 1 0 0 0 1"/>
      <Shape containerField="skin"><IndexedFaceSet coordIndex="0 1 2 -1">
        <Coordinate USE="Source"/></IndexedFaceSet></Shape>
    </HAnimHumanoid>
  </Scene></X3D>)");
  const auto bind = doc.scene.resolve("Bind");
  REQUIRE(bind);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  SceneExtractor extractor(ctx, doc.scene);
  const auto initial = extractor.fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  const auto id = initial.added.front();
  CHECK(extractor.deformedMesh(id).normals == MFVec3f(3, SFVec3f{1, 0, 0}));

  // Edit the binding pose to face +Y: the normals follow it.
  REQUIRE(ctx.writeField(bind.get(), "point", MFVec3f{{0, 0, 0}, {0, 0, 1}, {1, 0, 0}}) ==
          FieldWriteResult::Ok);
  ctx.tick(1);
  extractor.delta();
  CHECK(extractor.deformedMesh(id).positions[1] == SFVec3f{0, 0, 1});
  CHECK(extractor.deformedMesh(id).normals == MFVec3f(3, SFVec3f{0, 1, 0}));
}

TEST_CASE("HAnim skin geometry with a Normal of its own keeps it") {
  // §11.2.3: the geometry's normal field decides; only a USE of skinNormal is
  // the humanoid's.
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <HAnimHumanoid name="human">
      <HAnimJoint DEF="Root" name="humanoid_root" containerField="skeleton"
                  skinCoordIndex="0 1 2" skinCoordWeight="1 1 1"/>
      <HAnimJoint USE="Root" containerField="joints"/>
      <Coordinate DEF="Source" containerField="skinCoord" point="0 0 0 1 0 0 0 1 0"/>
      <Normal DEF="Shared" containerField="skinNormal" vector="1 0 0 1 0 0 1 0 0"/>
      <Shape containerField="skin"><IndexedFaceSet coordIndex="0 1 2 -1">
        <Coordinate USE="Source"/><Normal vector="0 0 1 0 0 1 0 0 1"/></IndexedFaceSet></Shape>
      <Shape containerField="skin"><IndexedFaceSet coordIndex="0 1 2 -1">
        <Coordinate USE="Source"/><Normal USE="Shared"/></IndexedFaceSet></Shape>
    </HAnimHumanoid>
  </Scene></X3D>)");
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  SceneExtractor extractor(ctx, doc.scene);
  const auto initial = extractor.fullSnapshot();
  REQUIRE(initial.added.size() == 2);
  const MFVec3f own(3, SFVec3f{0, 0, 1}), shared(3, SFVec3f{1, 0, 0});
  CHECK(extractor.deformedMesh(initial.added[0]).normals == own);
  CHECK(extractor.skinStream(initial.added[0]).cornerNormal == own);
  CHECK(extractor.deformedMesh(initial.added[1]).normals == shared);
  CHECK(extractor.skinStream(initial.added[1]).cornerNormal == shared);
}

TEST_CASE("HAnim joint hints leave the applied transform and skin pose authored") {
  auto coord = std::make_shared<Coordinate>();
  coord->setPoint({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}});
  auto joint = std::make_shared<HAnimJoint>();
  joint->setSkinCoordIndex({0, 1, 2, 3});
  joint->setSkinCoordWeight({1, 1, 1, 1});
  joint->setLlimit({-0.3f, -2, -2});
  joint->setUlimit({0.5f, 2, 2});
  joint->setStiffness({1, 1, 1});
  // +X of the limit frame points along the joint's +Z.
  joint->setLimitOrientation({0, 1, 0, -1.57079632679f});
  joint->setRotation({0, 0, 1, 2});
  auto human = std::make_shared<HAnimHumanoid>();
  float bindAngle = 0;
  SUBCASE("identity bind pose") {}
  SUBCASE("authored bind rotation lies outside the live limits") {
    bindAngle = 1.25f;
    human->setJointBindingRotations({{0, 0, 1, bindAngle}});
  }
  human->setJoints({joint});
  human->setSkeleton({joint});
  human->setSkinCoord(coord);
  human->setSkin({shapeWith(coord)});
  auto receiver = std::make_shared<Transform>();
  Scene scene;
  scene.sourceVersion = X3DVersion{4, 0};
  scene.addRootNode(human);
  scene.addRootNode(receiver);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.addRoute({joint.get(), "rotation"}, {receiver.get(), "rotation"});
  SceneExtractor extractor(ctx, scene);
  const auto first = extractor.fullSnapshot();
  REQUIRE(first.added.size() == 1);
  const auto id = first.added.front();
  REQUIRE(extractor.item(id).skin);
  const auto binding = extractor.item(id).skin->binding;

  auto checkPose = [&](float expectedAngle) {
    const auto world = ctx.worldTransformAny(joint.get()).transformDirection({1, 0, 0});
    CHECK(world.x == doctest::Approx(std::cos(expectedAngle)));
    CHECK(world.y == doctest::Approx(std::sin(expectedAngle)));
    const auto &indices = extractor.item(id).mesh->sourceCoordIndex;
    auto index = std::ranges::find(indices, 1u);
    REQUIRE(index != indices.end());
    const auto mesh = extractor.deformedMesh(id);
    const auto &point = mesh.positions[static_cast<std::size_t>(index - indices.begin())];
    CHECK(point.x == doctest::Approx(std::cos(expectedAngle - bindAngle)));
    CHECK(point.y == doctest::Approx(std::sin(expectedAngle - bindAngle)));
    CHECK(extractor.item(id).skin->binding == binding);
  };

  checkPose(2);
  CHECK(joint->getRotation().angle == 2);
  REQUIRE(ctx.postEvent(joint.get(), "ulimit", MFFloat{0.2f, 2, 2}) == FieldWriteResult::Ok);
  ctx.tick(1);
  CHECK(joint->getUlimit() == MFFloat{0.2f, 2, 2});
  CHECK(ctx.dirtyTracker().flags(joint.get()) == DirtyHint);
  CHECK(extractor.delta().updatedSkinPose.empty());
  checkPose(2);
  ctx.postEvent(joint.get(), "rotation", SFRotation{0, 0, 1, -1});
  ctx.tick(2);
  CHECK(extractor.delta().updatedSkinPose == std::vector<RenderItemId>{id});
  checkPose(-1);
  CHECK(joint->getRotation().angle == -1);
  CHECK(receiver->getRotation() == SFRotation{0, 0, 1, -1});
  ctx.postEvent(joint.get(), "limitOrientation", SFRotation{0, 0, 1, 0});
  ctx.tick(3);
  CHECK(extractor.delta().updatedSkinPose.empty());
  checkPose(-1);
  ctx.postEvent(joint.get(), "limitOrientation", SFRotation{0, 1, 0, -1.57079632679f});
  ctx.postEvent(joint.get(), "llimit", MFFloat{});
  ctx.postEvent(joint.get(), "stiffness", MFFloat{});
  ctx.tick(4);
  CHECK(extractor.delta().updatedSkinPose.empty());
  checkPose(-1);
}

TEST_CASE("HAnim application joint limits handle hinge angles through a half turn") {
  HAnimJoint joint;
  constexpr float pi = std::numbers::pi_v<float>;
  SFVec3f probe{1, 0, 0}, expected{};
  SUBCASE("Y hinge above a quarter turn") {
    joint.setRotation({0, 1, 0, 2.5f});
    SUBCASE("zero lower bound") { joint.setLlimit({0, 0, 0}); }
    SUBCASE("empty lower bound is equivalent") { joint.setLlimit({}); }
    joint.setUlimit({0, 2.0f, 0});
    expected = {std::cos(2.0f), 0, -std::sin(2.0f)};
  }
  SUBCASE("a half turn fits an interval ending at positive pi") {
    joint.setRotation({0, 0, 1, pi});
    joint.setLlimit({0, 0, 0});
    joint.setUlimit({0, 0, pi});
    expected = {-1, 0, 0};
  }
  SUBCASE("the closest endpoint is across the principal angle cut") {
    joint.setRotation({0, 0, 1, -3.0f});
    joint.setLlimit({0, 0, 0});
    joint.setUlimit({0, 0, 2.8f});
    expected = {std::cos(2.8f), std::sin(2.8f), 0};
  }
  SUBCASE("mixed rotations at gimbal lock use the Z angle") {
    const auto rotation = Mat4::rotation({0, 1, 0, pi / 2}) * Mat4::rotation({1, 0, 0, 0.7f});
    joint.setRotation(rotationFromMatrix(rotation));
    joint.setLlimit({0, 0, -0.25f});
    joint.setUlimit({0, 2, 0});
    probe = {0, 1, 0};
    expected = {std::sin(0.25f), std::cos(0.25f), 0};
  }
  SUBCASE("a nonfinite limit frame leaves the authored rotation usable") {
    joint.setRotation({0, 0, 1, 1.0f});
    joint.setLlimit({0, 0, 0});
    joint.setUlimit({0, 0, 0.5f});
    joint.setLimitOrientation({0, 1, 0, std::numeric_limits<float>::quiet_NaN()});
    expected = {std::cos(1.0f), std::sin(1.0f), 0};
  }
  SUBCASE("short arrays still constrain their paired axis") {
    joint.setRotation({1, 0, 0, 1.0f});
    joint.setLlimit({0});
    joint.setUlimit({0.5f, 0, 0});
    probe = {0, 1, 0};
    expected = {0, std::cos(0.5f), std::sin(0.5f)};
  }
  SUBCASE("invalid pairs leave the affected axes free") {
    joint.setRotation({0, 0, 1, 1.0f});
    joint.setLlimit({0, 0, 2});
    joint.setUlimit({0, 0, 0});
    SUBCASE("inverted bounds") {}
    SUBCASE("non-finite bounds") {
      joint.setLlimit({0, 0, std::numeric_limits<float>::quiet_NaN()});
    }
    expected = {std::cos(1.0f), std::sin(1.0f), 0};
  }
  SUBCASE("a 0..0 pair leaves its axis free") {
    joint.setRotation({0, 1, 0, 1.0f});
    joint.setLlimit({0, 0, 0});
    joint.setUlimit({1.57f, 0, 0});
    expected = {std::cos(1.0f), 0, -std::sin(1.0f)};
  }
  SUBCASE("an equal nonzero pair locks its axis at that angle") {
    joint.setRotation({0, 1, 0, 1.0f});
    joint.setLlimit({0, 0.3f, 0});
    joint.setUlimit({0, 0.3f, 0});
    expected = {std::cos(0.3f), 0, -std::sin(0.3f)};
  }
  SUBCASE("empty upper bound is equivalent to zero") {
    joint.setRotation({0, 0, 1, 1.0f});
    joint.setLlimit({0, 0, -0.5f});
    SUBCASE("zero upper bound") { joint.setUlimit({0, 0, 0}); }
    SUBCASE("empty upper bound") { joint.setUlimit({}); }
    expected = {1, 0, 0};
  }
  SUBCASE("factory defaults allow motion") {
    joint.setRotation({0, 0, 1, 1.0f});
    expected = {std::cos(1.0f), std::sin(1.0f), 0};
  }
  const auto rotation = hanim::limitedJointRotation(joint, joint.getRotation());
  const auto applied = Mat4::rotation(rotation).transformDirection(probe);
  CHECK(applied.x == doctest::Approx(expected.x));
  CHECK(applied.y == doctest::Approx(expected.y));
  CHECK(applied.z == doctest::Approx(expected.z));
}

TEST_CASE("HAnim authored joint limits follow the document angle unit") {
  auto doc = x3d::codec::parseDocument(
      R"(<X3D profile="Full" version="4.0">)"
      R"(<head><unit category="angle" name="degree" conversionFactor="0.0174532925199433"/></head>)"
      R"(<Scene><HAnimHumanoid><HAnimJoint DEF="Joint" containerField="skeleton")"
      R"( rotation="0 0 1 120" limitOrientation="0 1 0 -90" llimit="-30 -180 -180")"
      R"( ulimit="60 180 180" stiffness="0.25 0.5 0.75"/></HAnimHumanoid></Scene></X3D>)",
      x3d::codec::Encoding::XML);
  doc = x3d::codec::parseDocument(x3d::codec::XmlWriter{}.writeDocument(doc));
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  const auto human = std::dynamic_pointer_cast<HAnimHumanoid>(doc.scene.rootNodes.front());
  REQUIRE(human);
  REQUIRE(human->getSkeleton().size() == 1);
  const auto joint = std::dynamic_pointer_cast<HAnimJoint>(human->getSkeleton().front());
  REQUIRE(joint);
  const auto actual = ctx.worldTransformAny(joint.get()).transformDirection({1, 0, 0});
  CHECK(actual.x == doctest::Approx(-0.5));
  CHECK(actual.y == doctest::Approx(0.8660254));
  CHECK(joint->getRotation().angle == doctest::Approx(2 * std::numbers::pi / 3));
  CHECK(joint->getLlimit()[0] == doctest::Approx(-std::numbers::pi / 6));
  CHECK(joint->getUlimit()[0] == doctest::Approx(std::numbers::pi / 3));
  CHECK(joint->getLimitOrientation().angle == doctest::Approx(-std::numbers::pi / 2));
  CHECK(joint->getStiffness() == MFFloat{0.25f, 0.5f, 0.75f});
}

TEST_CASE("HAnim skin normalIndex follows each corner's coordinate influences") {
  auto coord = createX3DNode("Coordinate");
  set(coord, "point", std::vector<SFVec3f>{{-1,-1,0}, {1,-1,0}, {1,1,0}, {-1,1,0}});
  auto normal = createX3DNode("Normal");
  set(normal, "vector", std::vector<SFVec3f>(4, {0,0,1}));
  auto geom = createX3DNode("IndexedFaceSet");
  set(geom, "coord", std::shared_ptr<X3DNode>(coord));
  set(geom, "normal", std::shared_ptr<X3DNode>(normal));
  set(geom, "coordIndex", std::vector<int>{0,1,2,-1,0,2,3,-1});
  set(geom, "normalIndex", std::vector<int>{3,0,1,-1,3,1,2,-1});
  auto tangent = createX3DNode("Tangent"); // X3D 4.1, indexed like the normals
  set(tangent, "vector", std::vector<SFVec4f>(4, {1,0,0,-1}));
  set(geom, "tangent", std::shared_ptr<X3DNode>(tangent));
  auto shape = createX3DNode("Shape");
  set(shape, "geometry", std::shared_ptr<X3DNode>(geom));
  auto joint = createX3DNode("HAnimJoint");
  set(joint, "skinCoordIndex", std::vector<int>{0});
  set(joint, "skinCoordWeight", std::vector<float>{1});
  set(joint, "rotation", SFRotation{0,1,0,1});
  auto humanoid = createX3DNode("HAnimHumanoid");
  set(humanoid, "skinCoord", std::shared_ptr<X3DNode>(coord));
  set(humanoid, "skinNormal", std::shared_ptr<X3DNode>(normal));
  set(humanoid, "skin", std::vector<std::shared_ptr<X3DNode>>{shape});
  set(humanoid, "skeleton", std::vector<std::shared_ptr<X3DNode>>{joint});
  set(humanoid, "joints", std::vector<std::shared_ptr<X3DNode>>{joint});
  Scene scene; scene.addRootNode(humanoid);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor extractor(ctx, scene);
  auto snapshot = extractor.fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto id = snapshot.added[0];
  CHECK(extractor.item(id).mesh->sourceNormalIndex ==
        std::vector<std::uint32_t>{3,0,1,3,1,2});
  const auto mesh = extractor.deformedMesh(id);
  CHECK(mesh.normals[0].x == doctest::Approx(std::sin(1.0f)));
  CHECK(mesh.normals[3].x == doctest::Approx(std::sin(1.0f)));
  CHECK(mesh.normals[1].x == doctest::Approx(0));
  CHECK(mesh.normals[2].x == doctest::Approx(0));
  CHECK(mesh.normals[5].x == doctest::Approx(0));
  // Tangents follow the surface: corner 0 (coordinate 0, weight 1) turns with
  // the joint's 1 rad rotation about +Y; the w sign is kept.
  REQUIRE(mesh.tangents.size() == mesh.positions.size());
  CHECK(mesh.tangents[0].x == doctest::Approx(std::cos(1.0f)));
  CHECK(mesh.tangents[0].z == doctest::Approx(-std::sin(1.0f)));
  CHECK(mesh.tangents[0].w == -1.0f);
  CHECK(mesh.tangents[3].x == doctest::Approx(std::cos(1.0f)));
  CHECK(mesh.tangents[1].x == doctest::Approx(1));
  CHECK(mesh.tangents[5].z == doctest::Approx(0));
}

TEST_CASE("Segment-shared geometry keeps per-Segment displacement in snapshot and delta") {
  bool useDouble = false;
  bool bakeTexture = false;
  SUBCASE("Coordinate shared by both segments") {}
  SUBCASE("CoordinateDouble shared by both segments") { useDouble = true; }
  SUBCASE("identical texture bake preserves each Segment deformation") { bakeTexture = true; }
  auto coord = createX3DNode(useDouble ? "CoordinateDouble" : "Coordinate");
  const auto points = [&](float height) -> std::any {
    if (useDouble) return MFVec3d{{0,0,height}, {1,0,0}, {0,1,0}, {1,1,0}};
    return MFVec3f{{0,0,height}, {1,0,0}, {0,1,0}, {1,1,0}};
  };
  set(coord, "point", points(0));
  auto sharedShape = shapeWith(coord);
  if (bakeTexture) {
    auto appearance = createX3DNode("Appearance");
    set(appearance, "textureTransform", createX3DNode("TextureTransform"));
    set(sharedShape, "appearance", appearance);
  }
  auto makeSegment = [&](float displacement, const char *name) {
    auto segment = createX3DNode("HAnimSegment");
    auto displacer = createX3DNode("HAnimDisplacer");
    set(segment, "name", std::string(name));
    set(displacer, "name", std::string(name) + "_action");
    set(displacer, "coordIndex", std::vector<int>{0});
    set(displacer, "displacements", std::vector<SFVec3f>{{0,0,displacement}});
    set(displacer, "weight", 1.0f);
    set(segment, "coord", std::shared_ptr<X3DNode>(coord));
    set(segment, "displacers", std::vector<std::shared_ptr<X3DNode>>{displacer});
    set(segment, "children", std::vector<std::shared_ptr<X3DNode>>{sharedShape});
    return std::pair{segment,displacer};
  };
  auto [firstSegment, firstDisplacer] = makeSegment(1, "first");
  auto [secondSegment, secondDisplacer] = makeSegment(2, "second");
  auto joint = createX3DNode("HAnimJoint");
  set(joint, "name", std::string("humanoid_root"));
  set(joint, "children", std::vector<std::shared_ptr<X3DNode>>{firstSegment,secondSegment});
  auto humanoid = createX3DNode("HAnimHumanoid");
  set(humanoid, "name", std::string("audit_humanoid"));
  set(humanoid, "skeleton", std::vector<std::shared_ptr<X3DNode>>{joint});
  Scene scene; scene.addRootNode(humanoid);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene); ctx.buildFrom(scene);
  SceneExtractor extractor(ctx,scene);
  auto initial = extractor.fullSnapshot();
  REQUIRE(initial.added.size()==2);
  CHECK(extractor.item(initial.added[0]).mesh->positions[0].z==doctest::Approx(1));
  CHECK(extractor.item(initial.added[1]).mesh->positions[0].z==doctest::Approx(2));
  CHECK(extractor.item(initial.added[0]).geometry != extractor.item(initial.added[1]).geometry);
  const auto firstIdentity = extractor.item(initial.added[0]).geometry;
  const auto secondIdentity = extractor.item(initial.added[1]).geometry;
  auto unchangedMesh = extractor.item(initial.added[0]).mesh;
  REQUIRE(ctx.writeField(secondDisplacer.get(), "weight", std::any(3.0f))==FieldWriteResult::Ok);
  ctx.tick(1);
  auto changed=extractor.delta();
  REQUIRE(changed.updatedGeometry.size()==1);
  CHECK(extractor.item(initial.added[0]).mesh == unchangedMesh);
  CHECK(extractor.item(initial.added[0]).geometry == firstIdentity);
  CHECK(extractor.item(initial.added[1]).geometry != secondIdentity);
  auto deltaFirst=extractor.item(initial.added[0]).mesh->positions[0].z;
  auto deltaSecond=extractor.item(initial.added[1]).mesh->positions[0].z;
  CHECK(deltaFirst == doctest::Approx(1));
  CHECK(deltaSecond == doctest::Approx(6));
  extractor.fullSnapshot();
  CHECK(deltaFirst==doctest::Approx(extractor.item(initial.added[0]).mesh->positions[0].z));
  CHECK(deltaSecond==doctest::Approx(extractor.item(initial.added[1]).mesh->positions[0].z));
  REQUIRE(ctx.writeField(coord.get(), "point", points(0.25f)) == FieldWriteResult::Ok);
  ctx.tick(2);
  CHECK(extractor.delta().updatedGeometry.size() == 2);
  CHECK(extractor.item(initial.added[0]).mesh->positions[0].z == doctest::Approx(1.25));
  CHECK(extractor.item(initial.added[1]).mesh->positions[0].z == doctest::Approx(6.25));
}

TEST_CASE("HAnimSite transforms its child geometry") {
  auto coord = createX3DNode("Coordinate");
  set(coord, "point", std::vector<SFVec3f>{{0,0,0}, {1,0,0}, {0,1,0}});
  auto geom = createX3DNode("TriangleSet");
  set(geom, "coord", std::shared_ptr<X3DNode>(coord));
  auto shape = createX3DNode("Shape");
  set(shape, "geometry", std::shared_ptr<X3DNode>(geom));
  auto site = createX3DNode("HAnimSite");
  set(site, "name", std::string("marker_pt"));
  set(site, "translation", SFVec3f{2,3,4});
  set(site, "children", std::vector<std::shared_ptr<X3DNode>>{shape});
  auto humanoid = createX3DNode("HAnimHumanoid");
  set(humanoid, "name", std::string("figure"));
  set(humanoid, "skeleton", std::vector<std::shared_ptr<X3DNode>>{site});
  Scene scene;
  scene.addRootNode(humanoid);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor extractor(ctx, scene);
  auto snapshot = extractor.fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto origin = extractor.item(snapshot.added[0]).worldTransform.transformPoint({0,0,0});
  CHECK(origin.x == doctest::Approx(2));
  CHECK(origin.y == doctest::Approx(3));
  CHECK(origin.z == doctest::Approx(4));
}

// X3D 4.1 §26.3.1: a Site's displacers write to the points of its coord, so a
// child geometry using that coord is displaced (and follows weight edits).
TEST_CASE("HAnimSite coord and displacers deform the Site's own geometry") {
  auto coord = createX3DNode("Coordinate");
  set(coord, "point", std::vector<SFVec3f>{{0,0,0}, {1,0,0}, {0,1,0}, {1,1,0}});
  auto other = createX3DNode("Coordinate");
  set(other, "point", std::vector<SFVec3f>{{0,0,0}, {1,0,0}, {0,1,0}, {1,1,0}});
  auto displacer = createX3DNode("HAnimDisplacer");
  set(displacer, "name", std::string("marker_bulge"));
  set(displacer, "coordIndex", std::vector<int>{0});
  set(displacer, "displacements", std::vector<SFVec3f>{{0,0,1}});
  set(displacer, "weight", 0.5f);
  auto site = createX3DNode("HAnimSite");
  set(site, "name", std::string("marker_pt"));
  set(site, "coord", std::shared_ptr<X3DNode>(coord));
  set(site, "displacers", std::vector<std::shared_ptr<X3DNode>>{displacer});
  set(site, "children", std::vector<std::shared_ptr<X3DNode>>{shapeWith(coord), shapeWith(other)});
  auto humanoid = createX3DNode("HAnimHumanoid");
  set(humanoid, "name", std::string("figure"));
  set(humanoid, "skeleton", std::vector<std::shared_ptr<X3DNode>>{site});
  Scene scene;
  scene.addRootNode(humanoid);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.buildFrom(scene);
  SceneExtractor extractor(ctx, scene);
  auto snapshot = extractor.fullSnapshot();
  REQUIRE(snapshot.added.size() == 2);
  const auto &displaced = extractor.item(snapshot.added[0]);
  const auto &plain = extractor.item(snapshot.added[1]);
  CHECK(displaced.mesh->positions[0].z == doctest::Approx(0.5));
  CHECK(plain.mesh->positions[0].z == doctest::Approx(0)); // another coord: untouched
  REQUIRE(ctx.writeField(displacer.get(), "weight", std::any(2.0f)) == FieldWriteResult::Ok);
  ctx.tick(1);
  auto changed = extractor.delta();
  REQUIRE(changed.updatedGeometry.size() == 1);
  CHECK(extractor.item(snapshot.added[0]).mesh->positions[0].z == doctest::Approx(2));
  CHECK(geombounds::getField<std::vector<SFVec3f>>(*coord, "point", {})[0].z == 0); // authored
}

TEST_CASE("delta oracle: compiled skin inputs match a fresh extractor after edits") {
  int edit = 0;
  SUBCASE("joint displacement payload") {}
  SUBCASE("joint displacement indices") { edit = 1; }
  SUBCASE("joint bind center") { edit = 2; }
  SUBCASE("joint bind scale orientation") { edit = 3; }
  auto coord = createX3DNode("Coordinate");
  set(coord, "point", MFVec3f{{0,0,0},{1,0,0},{1,1,0},{0,1,0}});
  auto joint = createX3DNode("HAnimJoint"), displacer = createX3DNode("HAnimDisplacer");
  set(joint, "skinCoordIndex", MFInt32{0,1,2,3});
  set(joint, "skinCoordWeight", MFFloat{1,1,1,1});
  set(displacer, "coordIndex", MFInt32{0});
  set(displacer, "displacements", MFVec3f{{0,0,1}}); set(displacer, "weight", 1.0f);
  set(joint, "displacers", MFNode{displacer});
  auto h = createX3DNode("HAnimHumanoid");
  set(h, "skinCoord", coord); set(h, "skin", MFNode{shapeWith(coord)});
  set(h, "skeleton", MFNode{joint}); set(h, "joints", MFNode{joint});
  if (edit == 2) {
    set(joint, "rotation", SFRotation{0,0,1,1.57079632679f});
    set(h, "jointBindingRotations", MFRotation{{0,0,1,1.57079632679f}});
  }
  if (edit == 3) {
    set(joint, "scale", SFVec3f{2,1,1});
    set(h, "jointBindingScales", MFVec3f{{2,1,1}});
  }
  Scene scene; scene.rootNodes = {h};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene); REQUIRE(ex.fullSnapshot().added.size() == 1);
  if (edit == 0) ctx.postEvent(displacer.get(), "displacements", MFVec3f{{0,0,2}});
  if (edit == 1) ctx.postEvent(displacer.get(), "coordIndex", MFInt32{1});
  if (edit == 2) ctx.postEvent(joint.get(), "center", SFVec3f{1,0,0});
  if (edit == 3) ctx.postEvent(joint.get(), "scaleOrientation", SFRotation{0,0,1,0.78539816339f});
  ctx.tick(1); auto d = ex.delta();
  CHECK((!d.updatedSkinPose.empty() || !d.added.empty()));
  SceneExtractor oracle(ctx, scene); REQUIRE(oracle.fullSnapshot().added.size() == 1);
  auto actual = ex.deformedMesh(0), expected = oracle.deformedMesh(0);
  REQUIRE(actual.positions.size() == expected.positions.size());
  for (std::size_t i = 0; i < actual.positions.size(); ++i) {
    CHECK(std::fabs(actual.positions[i].x - expected.positions[i].x) < 1e-4f);
    CHECK(std::fabs(actual.positions[i].y - expected.positions[i].y) < 1e-4f);
    CHECK(std::fabs(actual.positions[i].z - expected.positions[i].z) < 1e-4f);
  }
}

TEST_CASE("delta oracle: a skin follows edits in a missed tick and joints added below a Segment") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene><Group DEF='H'><HAnimHumanoid DEF='Body'><HAnimJoint name='r' containerField='skeleton' "
      "skinCoordIndex='0 1 2' skinCoordWeight='1 1 1'><HAnimSegment DEF='S'><Group DEF='G'/></HAnimSegment></HAnimJoint>"
      "<Coordinate DEF='C' containerField='skinCoord' point='0 0 0 1 0 0 0 1 0'/><Shape containerField='skin'>"
      "<IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='C'/></IndexedFaceSet></Shape></HAnimHumanoid></Group></Scene></X3D>"));
  session->tick(1);
  auto added = session->delta().added;
  REQUIRE(added.size() == 1);
  auto id = added.front();
  const auto matchesFresh = [&] {
    if (const auto delta = session->delta(); !delta.added.empty()) id = delta.added.front();
    SceneExtractor fresh(session->context(), session->scene());
    added = fresh.fullSnapshot().added;
    REQUIRE(added.size() == 1);
    CHECK((session->extractor().deformedMesh(id).positions == fresh.deformedMesh(added.front()).positions));
  };
  SUBCASE("a tick that no delta read") {
    session->context().postEvent(session->scene().resolve("C").get(), "point", MFVec3f{{0,0,0},{5,0,0},{0,5,0}});
    session->tick(2);
    session->tick(3);
    matchesFresh();
  }
  SUBCASE("a write before the humanoid leaves and returns in one tick") {
    auto &ctx = session->context();
    const auto holder = session->scene().resolve("H"), humanoid = session->scene().resolve("Body");
    REQUIRE(ctx.writeField(session->scene().resolve("C").get(), "point", MFVec3f{{0,0,0},{5,0,0},{0,5,0}}) ==
            FieldWriteResult::Ok);
    REQUIRE(ctx.writeField(holder.get(), "removeChildren", MFNode{humanoid}) == FieldWriteResult::Ok);
    REQUIRE(ctx.writeField(holder.get(), "addChildren", MFNode{humanoid}) == FieldWriteResult::Ok);
    session->tick(2);
    matchesFresh();
  }
  SUBCASE("a joint below a Segment or a Group") {
    double now = 1;
    for (const char *parent : {"S", "G"}) {
      const auto joint = session->createNodes(
          "<HAnimJoint translation='0 0 7' name='n' skinCoordIndex='1' skinCoordWeight='3'/>")[0];
      session->context().postEvent(session->scene().resolve(parent).get(), "addChildren", MFNode{joint});
      session->tick(++now);
      matchesFresh();
    }
  }
}

TEST_CASE("delta oracle: skeletal Site motion publishes the dependent skin pose") {
  auto coord = createX3DNode("Coordinate");
  set(coord, "point", MFVec3f{{0,0,0},{1,0,0},{1,1,0},{0,1,0}});
  auto root = createX3DNode("HAnimJoint"), joint = createX3DNode("HAnimJoint");
  auto site = createX3DNode("HAnimSite");
  set(joint, "skinCoordIndex", MFInt32{0,1,2,3});
  set(joint, "skinCoordWeight", MFFloat{1,1,1,1});
  set(root, "children", MFNode{site}); set(site, "children", MFNode{joint});
  auto h = createX3DNode("HAnimHumanoid");
  set(h, "skinCoord", coord); set(h, "skin", MFNode{shapeWith(coord)});
  set(h, "skeleton", MFNode{root}); set(h, "joints", MFNode{root,joint});
  Scene scene; scene.rootNodes = {h};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene); REQUIRE(ex.fullSnapshot().added.size() == 1);
  auto mirror = ex.deformedMesh(0);
  ctx.postEvent(site.get(), "translation", SFVec3f{0,3,0}); ctx.tick(1);
  auto d = ex.delta();
  CHECK((!d.updatedSkinPose.empty() || !d.added.empty()));
  if (!d.updatedSkinPose.empty() || !d.added.empty()) mirror = ex.deformedMesh(0);
  SceneExtractor oracle(ctx, scene);
  REQUIRE(oracle.fullSnapshot().added.size() == 1);
  CHECK(mirror.positions == oracle.deformedMesh(0).positions);
  CHECK(mirror.positions.front().y == doctest::Approx(3));
}

// visiblePlacements bounds a skin from per-joint bind boxes instead of skinning
// it. Every deformed vertex has to stay inside, whatever the pose, weights and
// bindings are.
TEST_CASE("HAnim visibility never culls a deformed vertex") {
  auto coord = createX3DNode("Coordinate");
  set(coord, "point", std::vector<SFVec3f>{{0,0,0}, {1,0,0}, {1,1,0}, {0,1,0}, {5,0,0}});
  auto geom = createX3DNode("IndexedFaceSet");
  set(geom, "coord", std::shared_ptr<X3DNode>(coord));
  set(geom, "coordIndex", std::vector<int>{0,1,2,-1, 0,2,3,-1, 1,4,2,-1});
  auto skin = createX3DNode("Shape");
  set(skin, "geometry", std::shared_ptr<X3DNode>(geom));
  const auto displacer = [](int index, SFVec3f offset) {
    auto node = createX3DNode("HAnimDisplacer");
    set(node, "coordIndex", std::vector<int>{index});
    set(node, "displacements", std::vector<SFVec3f>{offset});
    return node;
  };
  auto morph = displacer(0, {-2, 0, 1});
  auto unweightedMorph = displacer(4, {3, 1, 0});
  auto bulge = displacer(2, {0, 2, -1});
  auto child = createX3DNode("HAnimJoint");
  set(child, "center", SFVec3f{1, 0, 0});
  set(child, "skinCoordIndex", std::vector<int>{1, 2});
  set(child, "skinCoordWeight", std::vector<float>{1.0f, 0.5f});
  set(child, "displacers", std::vector<std::shared_ptr<X3DNode>>{bulge});
  auto root = createX3DNode("HAnimJoint");
  set(root, "skinCoordIndex", std::vector<int>{0, 2, 3}); // point 4 follows no joint
  set(root, "skinCoordWeight", std::vector<float>{1.0f, 0.5f, 1.0f});
  set(root, "children", std::vector<std::shared_ptr<X3DNode>>{child});
  auto humanoid = createX3DNode("HAnimHumanoid");
  set(humanoid, "skinCoord", std::shared_ptr<X3DNode>(coord));
  set(humanoid, "skin", std::vector<std::shared_ptr<X3DNode>>{skin});
  set(humanoid, "skeleton", std::vector<std::shared_ptr<X3DNode>>{root});
  set(humanoid, "joints", std::vector<std::shared_ptr<X3DNode>>{root, child});
  set(humanoid, "displacers", std::vector<std::shared_ptr<X3DNode>>{morph, unweightedMorph});
  Scene scene;
  scene.addRootNode(humanoid);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.buildFrom(scene);
  SceneExtractor extractor(ctx, scene);
  const auto first = extractor.fullSnapshot();
  REQUIRE(first.added.size() == 1);
  const auto id = first.added[0];

  // An orthographic cube of half-size `half` around `p`.
  const auto around = [](const SFVec3f &p, float half) {
    ViewVolume view;
    view.depth = ClipDepth::MinusOneToOne;
    view.worldToClip = Mat4::identity();
    view.worldToClip.m[0] = view.worldToClip.m[5] = view.worldToClip.m[10] = 1.0f / half;
    view.worldToClip.m[12] = -p.x / half;
    view.worldToClip.m[13] = -p.y / half;
    view.worldToClip.m[14] = -p.z / half;
    return view;
  };
  const auto seen = [&](const ViewVolume &view) {
    std::vector<std::uint16_t> masks(extractor.itemCount());
    extractor.visiblePlacements(std::span(&view, 1), masks);
    return masks[id] == 1;
  };
  const auto write = [&](const std::shared_ptr<X3DNode> &node, const char *field, std::any value) {
    REQUIRE(ctx.writeField(node.get(), field, std::move(value)) == FieldWriteResult::Ok);
  };
  double now = 0;
  for (int step = 0; step < 24; ++step) {
    const float t = static_cast<float>(step);
    write(root, "rotation", SFRotation{0, 0, 1, 0.7f * t});
    write(child, "rotation", SFRotation{1, 0, 0, 0.4f * t});
    write(child, "translation", SFVec3f{0.3f * t, -0.2f * t, 0});
    write(morph, "weight", std::sin(t) * 2);
    write(unweightedMorph, "weight", std::cos(t) * 2);
    write(bulge, "weight", std::sin(2 * t) * 3);
    if (step == 8) write(child, "skinCoordWeight", std::vector<float>{0.25f, 1.0f});
    if (step == 16)
      write(coord, "point", std::vector<SFVec3f>{{-4,0,0}, {1,0,0}, {1,1,0}, {0,1,0}, {9,0,0}});
    ctx.tick(now += 1);
    // Both before and after the delta publishes the new pose.
    for (int published = 0; published < 2; ++published) {
      if (published) extractor.delta();
      for (const auto &p : extractor.deformedMesh(id).positions)
        CHECK(seen(around(p, 0.001f)));
    }
    CHECK_FALSE(seen(around({500, 500, 500}, 1)));
  }
}
