// emit_test.cpp — emitDocument() on hand-built scenes: the node mapping,
// naming, materials, cameras, lights, skins and animation tracks.
#include "AssetImport.hpp"

#include "x3d/sdk.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/PointSet.hpp"
#include "x3d/nodes/PhysicalMaterial.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/UnlitMaterial.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <string>

namespace imp = x3d::runtime::importer;
namespace sdk = x3d::sdk;

namespace {

bool has(const std::string &s, const std::string &needle) { return s.find(needle) != std::string::npos; }
std::size_t count(const std::string &s, const std::string &needle) {
  std::size_t n = 0;
  for (auto at = s.find(needle); at != std::string::npos; at = s.find(needle, at + needle.size())) ++n;
  return n;
}

imp::ImportMesh triangle(int material) {
  imp::ImportMesh m;
  m.name = "tri";
  m.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  m.indices = {0, 1, 2};
  m.materialIndex = material;
  return m;
}

/// One root node holding mesh 0.
imp::ImportScene oneMesh(imp::ImportMesh mesh, imp::ImportMaterial mat) {
  imp::ImportScene s;
  s.meshes.push_back(std::move(mesh));
  s.materials.push_back(std::move(mat));
  imp::ImportNode n;
  n.name = "root";
  n.meshIndices = {0};
  s.nodes.push_back(n);
  s.roots = {0};
  return s;
}

/// The material of the one Shape that a oneMesh() scene emits.
template <class M>
std::shared_ptr<M> materialOf(const imp::ImportScene &s) {
  const auto doc = imp::emitDocument(s, {});
  const auto root = std::dynamic_pointer_cast<x3d::nodes::Transform>(doc.scene.rootNodes.at(0));
  REQUIRE(root);
  const auto shape = std::dynamic_pointer_cast<x3d::nodes::Shape>(root->getChildren().at(0));
  REQUIRE(shape);
  const auto look = std::dynamic_pointer_cast<x3d::nodes::Appearance>(shape->getAppearance());
  REQUIRE(look);
  const auto material = std::dynamic_pointer_cast<M>(look->getMaterial());
  REQUIRE(material);
  return material;
}

std::string xmlOf(const imp::ImportScene &s, imp::EmitReport *rep = nullptr, imp::EmitOptions o = {}) {
  return sdk::XmlWriter{}.writeDocument(imp::emitDocument(s, o, rep));
}

} // namespace

TEST_CASE("emit: hierarchy, unique DEF names and shared meshes") {
  imp::ImportScene s;
  s.meshes.push_back(triangle(-1));
  for (int i = 0; i < 3; ++i) {
    imp::ImportNode n;
    n.name = i == 0 ? "my node" : "child";
    if (i > 0) n.meshIndices = {0};
    s.nodes.push_back(n);
  }
  s.nodes[0].childIndices = {1, 2};
  s.nodes[0].localTransform.m[12] = 5; // translation x
  s.roots = {0};
  imp::EmitReport rep;
  const std::string xml = xmlOf(s, &rep);
  CHECK(rep.transforms == 3);
  CHECK(rep.shapes == 1); // one Shape, USEd by the second placement
  CHECK(has(xml, "DEF=\"my_node\""));
  CHECK(has(xml, "translation=\"5 0 0\""));
  CHECK(has(xml, "DEF=\"child\""));
  CHECK(has(xml, "DEF=\"child_2\""));
  CHECK(count(xml, "<IndexedTriangleSet") == 1);
  CHECK(has(xml, "<Shape USE="));
}

TEST_CASE("emit: material models and alpha modes") {
  imp::ImportMaterial pbr;
  pbr.name = "pbr";
  pbr.pbr = imp::PbrParams{{0.5f, 0.25f, 1.0f, 0.5f}, 0.0f, 0.3f};
  pbr.alpha = imp::AlphaMode::Blend;
  pbr.doubleSided = true;
  std::string xml = xmlOf(oneMesh(triangle(0), pbr));
  CHECK(has(xml, "<PhysicalMaterial"));
  CHECK(has(xml, "baseColor=\"0.5 0.25 1\""));
  CHECK(has(xml, "transparency=\"0.5\""));
  CHECK(has(xml, "alphaMode=\"BLEND\""));
  CHECK(has(xml, "solid=\"false\""));

  imp::ImportMaterial mask;
  mask.alpha = imp::AlphaMode::Mask;
  mask.alphaCutoff = 0.25f;
  xml = xmlOf(oneMesh(triangle(0), mask));
  CHECK(has(xml, "<Material"));
  CHECK(has(xml, "alphaMode=\"MASK\""));
  CHECK(has(xml, "alphaCutoff=\"0.25\""));

  imp::ImportMaterial unlit;
  unlit.unlit = true;
  unlit.diffuse = {0, 1, 0};
  xml = xmlOf(oneMesh(triangle(0), unlit));
  CHECK(has(xml, "<UnlitMaterial"));
  CHECK(has(xml, "emissiveColor=\"0 1 0\""));
}

TEST_CASE("emit: lines and points are unlit IndexedLineSet and PointSet") {
  imp::ImportMesh lines = triangle(0);
  lines.topology = imp::ImportMesh::Topology::Lines;
  lines.indices = {0, 1, 1, 2};
  imp::ImportMaterial m;
  m.diffuse = {1, 0, 0};
  std::string xml = xmlOf(oneMesh(lines, m));
  CHECK(has(xml, "<IndexedLineSet coordIndex=\"0 1 -1 1 2 -1\""));
  CHECK(has(xml, "<UnlitMaterial"));
  imp::ImportMesh points = triangle(0);
  points.topology = imp::ImportMesh::Topology::Points;
  xml = xmlOf(oneMesh(points, m));
  CHECK(has(xml, "<PointSet"));
}

TEST_CASE("emit: cameras keep the smaller-side field of view") {
  imp::ImportScene s;
  imp::ImportCamera portrait;
  portrait.name = "tall";
  portrait.yfov = 1.0f;
  portrait.aspectRatio = 0.5f;
  imp::ImportCamera ortho;
  ortho.kind = imp::ImportCamera::Kind::Orthographic;
  ortho.xmag = 2;
  ortho.ymag = 1;
  s.cameras = {portrait, ortho};
  imp::ImportNode n;
  n.camera = 0;
  s.nodes.push_back(n);
  s.roots = {0};
  imp::EmitReport rep;
  const auto doc = imp::emitDocument(s, {}, &rep);
  const std::string xml = sdk::XmlWriter{}.writeDocument(doc);
  CHECK(rep.viewpoints == 2);
  CHECK(has(xml, "description=\"tall\""));
  const float fov = 2.0f * std::atan(std::tan(0.5f) * 0.5f);
  CHECK(has(xml, "fieldOfView=\"" + std::to_string(fov).substr(0, 5)));
  CHECK(has(xml, "<OrthoViewpoint"));
  CHECK(has(xml, "fieldOfView=\"-2 -1 2 1\""));
}

TEST_CASE("emit: an animated portrait camera keeps the smaller-side field of view") {
  imp::ImportScene s;
  imp::ImportCamera camera;
  camera.yfov = 2 * std::atan(0.75f);
  camera.aspectRatio = 0.5f;
  s.cameras = {camera};
  s.nodes.resize(1);
  s.nodes[0].camera = 0;
  s.roots = {0};
  imp::AnimationChannel zoom;
  zoom.path = imp::AnimationChannel::Path::CameraYfov;
  zoom.target = 0;
  zoom.times = {0, 1};
  zoom.values = {camera.yfov, 2 * std::atan(0.25f)};
  s.animations.push_back({"zoom", {zoom}});
  imp::EmitOptions options;
  options.samplesPerInterval = 4;
  const auto track = [&] {
    const auto doc = imp::emitDocument(s, options);
    for (const auto &node : doc.scene.rootNodes)
      if (const auto *in = dynamic_cast<const x3d::nodes::ScalarInterpolator *>(node.get()))
        return std::pair{in->getKey(), in->getKeyValue()};
    return std::pair<std::vector<float>, std::vector<float>>{};
  };
  const auto [keys, values] = track();
  REQUIRE(keys.size() == 5);
  REQUIRE(values.size() == 5);
  for (std::size_t i = 0; i < keys.size(); ++i) {
    const float yfov = zoom.values[0] + keys[i] * (zoom.values[1] - zoom.values[0]);
    CHECK(values[i] == doctest::Approx(2 * std::atan(std::tan(yfov / 2) * 0.5f)));
  }
  // The height is the smaller side of a landscape view.
  s.cameras[0].aspectRatio = 2;
  CHECK(track().second == zoom.values);
}

TEST_CASE("emit: light intensity passes through; values X3D cannot hold are reported") {
  imp::ImportScene s;
  imp::ImportLight spot;
  spot.kind = imp::ImportLight::Kind::Spot;
  spot.intensity = 5;
  spot.range = 0;
  spot.innerConeAngle = 0.2f;
  spot.outerConeAngle = 0.4f;
  s.lights = {spot};
  imp::ImportNode n;
  n.light = 0;
  s.nodes.push_back(n);
  s.roots = {0};
  imp::EmitReport rep;
  const std::string xml = xmlOf(s, &rep);
  CHECK(has(xml, "<SpotLight"));
  // X3D 4.0 intensity is [0, inf): a glTF intensity above 1 is kept, as the
  // exporter writes it. global TRUE is the SpotLight default.
  CHECK(!has(xml, "global=\"false\""));
  CHECK(has(xml, "intensity=\"5\""));
  CHECK(has(xml, "beamWidth=\"0.2\""));
  CHECK(has(xml, "cutOffAngle=\"0.4\""));
  CHECK(rep.warnings.empty());

  s.lights[0].intensity = -1;
  imp::EmitReport neg;
  CHECK(has(xmlOf(s, &neg), "intensity=\"0\""));
  CHECK(neg.warnings.size() == 1);
}

TEST_CASE("emit: STEP keys jump, CUBICSPLINE is sampled, autoplay picks the clock") {
  imp::ImportScene s = oneMesh(triangle(0), imp::ImportMaterial{});
  s.nodes[0].trs = imp::Trs{};
  imp::AnimationChannel step;
  step.path = imp::AnimationChannel::Path::Translation;
  step.interpolation = imp::AnimationChannel::Interpolation::Step;
  step.target = 0;
  step.times = {0, 1, 2};
  step.values = {0, 0, 0, 1, 0, 0, 2, 0, 0};
  imp::AnimationChannel cubic;
  cubic.path = imp::AnimationChannel::Path::Scale;
  cubic.interpolation = imp::AnimationChannel::Interpolation::CubicSpline;
  cubic.target = 0;
  cubic.times = {0, 2};
  cubic.values = {0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 2, 2, 2, 0, 0, 0};
  s.animations.push_back({"walk", {step}});
  s.animations.push_back({"grow", {cubic}});
  imp::EmitReport rep;
  imp::EmitOptions o;
  o.samplesPerInterval = 4;
  const std::string xml = xmlOf(s, &rep, o);
  CHECK(rep.timeSensors == 2);
  CHECK(rep.interpolators == 2);
  CHECK(rep.routes == 4);
  // STEP: each key is held to the next one, then jumps.
  CHECK(has(xml, "key=\"0 0.5 0.5 1 1\""));
  CHECK(has(xml, "keyValue=\"0 0 0 0 0 0 1 0 0 1 0 0 2 0 0\""));
  // CUBICSPLINE: 4 samples per interval.
  CHECK(has(xml, "key=\"0 0.25 0.5 0.75 1\""));
  CHECK(has(xml, "cycleInterval=\"2\""));
  CHECK(count(xml, "enabled=\"false\"") == 1);
  CHECK(has(xml, "description=\"walk\""));
}

TEST_CASE("emit: a skin becomes an HAnimHumanoid with the bind pose") {
  imp::ImportScene s;
  imp::ImportMesh m = triangle(-1);
  m.influences = {{{0, 1.0f}}, {{0, 0.5f}, {1, 0.5f}}, {{1, 1.0f}}};
  s.meshes.push_back(m);
  imp::ImportNode hip, knee, body;
  hip.name = "hip";
  knee.name = "knee";
  knee.localTransform.m[13] = 1; // y = 1
  hip.childIndices = {1};
  body.name = "body";
  body.meshIndices = {0};
  body.skin = 0;
  s.nodes = {hip, knee, body};
  s.roots = {0, 2};
  imp::ImportSkin skin;
  skin.joints = {0, 1};
  imp::Mat4 kneeIbm;
  kneeIbm.m[13] = -1;
  skin.inverseBind = {imp::Mat4{}, kneeIbm};
  SUBCASE("ordinary glTF skin") {}
  SUBCASE("a marked frame with a nonidentity bind remains a joint") {
    skin.skeleton = 0;
    skin.hanim.emplace();
    skin.hanim->jointNames.emplace(1, "real_knee");
    skin.inverseBind[0].m[12] = -2;
    s.meshes[0].influences[1] = {{0, 0.5f}};
  }
  s.skins.push_back(skin);
  imp::EmitReport rep;
  const auto doc = imp::emitDocument(s, {}, &rep);
  const std::string xml = sdk::XmlWriter{}.writeDocument(doc);
  CHECK(rep.humanoids == 1);
  CHECK(rep.joints == 2);
  CHECK(has(xml, "<HAnimHumanoid"));
  CHECK(has(xml, "skinCoordIndex=\"0 1\""));
  // A source blend is normalized, so one weight of 0.5 holds the whole vertex.
  CHECK(has(xml, skin.inverseBind[0].m[12] == 0 ? "skinCoordWeight=\"1 0.5\"" : "skinCoordWeight=\"1 1\""));
  const std::string bind = skin.inverseBind[0].m[12] == 0 ? "0 0 0 0 1 0" : "2 0 0 -2 1 0";
  CHECK(has(xml, "jointBindingPositions=\"" + bind + "\""));
  // The document runs: the humanoid builds a skin binding.
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto snap = session->fullSnapshot();
  REQUIRE(snap.added.size() == 1);
  CHECK(session->extractor().item(snap.added[0]).skin.has_value());
}

TEST_CASE("emit: a marked frame's share of a blended vertex becomes a weight sum below 1") {
  imp::ImportScene s;
  s.meshes.push_back(triangle(-1));
  s.meshes[0].influences = {{{1, 1.0f}}, {{0, 0.5f}, {1, 0.5f}}, {{0, 1.0f}}};
  s.nodes.resize(3);
  s.nodes[0].childIndices = {1};
  s.nodes[2].meshIndices = {0};
  s.nodes[2].skin = 0;
  s.roots = {0, 2};
  imp::ImportSkin skin;
  skin.joints = {0, 1};
  skin.skeleton = 0;
  skin.hanim.emplace();
  skin.hanim->jointNames.emplace(1, "real_knee");
  s.skins.push_back(skin);
  imp::EmitReport rep;
  const std::string xml = sdk::XmlWriter{}.writeDocument(imp::emitDocument(s, {}, &rep));
  CHECK(rep.joints == 1);
  CHECK(has(xml, "real_knee"));
  CHECK(has(xml, "skinCoordIndex=\"0 1\""));
  CHECK(has(xml, "skinCoordWeight=\"1 0.5\""));
}

TEST_CASE("emit: relocating skin and rigid joint meshes preserves their original fog") {
  imp::ImportScene s;
  auto mesh = triangle(-1);
  mesh.influences = {{{0, 1.f}}, {{0, 1.f}}, {{1, 1.f}}};
  s.meshes.push_back(mesh);
  s.nodes.resize(4);
  s.roots = {0, 3};
  s.nodes[0].childIndices = {1};
  s.nodes[0].trs = imp::Trs{};
  s.nodes[0].trs->scale = {2, 2, 2};
  s.nodes[0].localFogs = {{{1, 0, 0}, false, 10}};
  s.nodes[1].childIndices = {2};
  s.nodes[1].localFogs = {{{0, 1, 0}, true, 20}};
  s.nodes[2].meshIndices = {0};  // Rigid attachment on the child joint.
  s.nodes[3].meshIndices = {0};  // Skin outside the joint tree.
  s.nodes[3].skin = 0;
  s.skins.resize(1);
  s.skins[0].joints = {1, 2};
  float skinRange = 0;
  SUBCASE("no scene fog") {}
  SUBCASE("bound fog") {
    skinRange = 30;
    s.fog = imp::ImportFog{{0, 0, 1}, false, skinRange};
  }
  SUBCASE("scene-wide LocalFog takes precedence") {
    skinRange = 40;
    s.fog = imp::ImportFog{{0, 0, 1}, false, 30};
    s.localFogs = {{{0, 0, 1}, false, skinRange}};
  }
  auto session = sdk::RuntimeSession::create(imp::emitDocument(s));
  auto &ex = session->extractor();
  const auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 2);
  unsigned skinned = 0;
  for (auto id : snap.added) {
    const auto &item = ex.item(id);
    REQUIRE(item.localFog >= 0);
    const auto &fog = ex.snapshotLocalFogs().at(static_cast<std::size_t>(item.localFog));
    if (item.skin) {
      ++skinned;
      CHECK(fog.visibilityRange == skinRange);
      CHECK(fog.fogType == sdk::FogDesc::Type::Linear);
      if (skinRange > 0) CHECK(fog.color == x3d::core::SFColor{0, 0, 1});
    } else {
      CHECK(fog.visibilityRange == 20);
      CHECK(fog.fogType == sdk::FogDesc::Type::Exponential);
      CHECK(fog.color == x3d::core::SFColor{0, 1, 0});
    }
  }
  CHECK(skinned == 1);
}

TEST_CASE("HAnim import maps source names and preserves the animated skin in a metre Y-up frame") {
  using x3d::core::SFVec3f;
  using x3d::nodes::Coordinate;
  using x3d::nodes::HAnimHumanoid;
  using x3d::nodes::HAnimJoint;
  using Path = imp::AnimationChannel::Path;
  using Interpolation = imp::AnimationChannel::Interpolation;
  imp::ImportScene s;
  auto mesh = triangle(-1);
  mesh.positions = {{0, 0, 100}, {100, 0, 100}, {0, 0, 200}};
  mesh.normals = {{0, -1, 0}, {0, -1, 0}, {0, -1, 0}};
  mesh.influences = {{{0, 1.f}}, {{0, 1.f}}, {{0, 1.f}}};
  mesh.morphTargets = {{{{0, 0, 0}, {0, 0, 20}, {0, 0, 0}}, {}}};
  s.meshes.push_back(std::move(mesh));
  const std::vector<std::string> names = {
      "Stage", "Armature", "model:mixamorig:Hips", "LowerBack", "Spine",
      "rightUpperArm", "mixamorig:LeftHandPinky2", "rig:tail spring", "Body",
      "mixamorig:LeftForeArm", "leftLowerArm",
  };
  s.nodes.resize(names.size());
  for (std::size_t i = 0; i < names.size(); ++i) s.nodes[i].name = names[i];
  constexpr float quarterTurn = 0.70710678118f;
  float xScale = 2;
  SUBCASE("one rig scale") { xScale = 1; }
  SUBCASE("a positive uneven rig scale") { xScale = 2; }
  SUBCASE("a reflected rig frame") { xScale = -2; }
  s.nodes[0].trs = imp::Trs{{3, 4, 5}, {-quarterTurn, 0, 0, quarterTurn},
                            {0.01f, 0.01f, 0.01f}};
  s.nodes[1].trs = imp::Trs{{10, 0, 0}, {0, 0, 0, 1}, {xScale, 1, 1}};
  s.nodes[2].trs = imp::Trs{{0, 0, 100}};
  s.nodes[0].childIndices = {1};
  s.nodes[1].childIndices = {2, 7};
  s.nodes[2].childIndices = {3, 5, 6, 9, 10};
  s.nodes[3].childIndices = {4};
  s.nodes[8].meshIndices = {0};
  s.nodes[8].skin = 0;
  s.roots = {0, 8};
  imp::ImportSkin skin;
  skin.joints = {2, 3, 4, 5, 6, 7, 9, 10};
  imp::Mat4 hipBind;
  hipBind.m[14] = -100;
  skin.inverseBind = {hipBind};
  s.skins.push_back(std::move(skin));
  s.animations.push_back({"Move", {
      {Path::Translation, Interpolation::Linear, 1, {0, 1}, {10, 0, 0, 30, 0, 0}},
      {Path::Translation, Interpolation::Linear, 2, {0, 1}, {0, 0, 100, 25, 0, 100}},
      {Path::Weights, Interpolation::Linear, 8, {0, 1}, {0, 1}},
  }});

  imp::ImportOptions opts;
  opts.textures = false;
  auto plain = imp::importScene(s, ".", opts);
  REQUIRE(plain.report.emit.warnings.size() == 1); // the baked morph target
  CHECK(has(plain.report.emit.warnings[0].message, "morph targets baked"));
  CHECK(has(sdk::XmlWriter{}.writeDocument(plain.document), "name=\"model_mixamorig_Hips\""));
  opts.hanim = true;
  auto mapped = imp::importScene(s, ".", opts);
  const auto &warnings = mapped.report.emit.warnings;
  // A joint of its own holds an uneven basis, so humanoid_root is no root.
  const bool even = xScale == 1;
  REQUIRE(warnings.size() == (even ? 3 : 4));
  CHECK(std::ranges::any_of(warnings, [](const auto &w) { return has(w.message, "unmapped joint 'rig:tail spring'"); }));
  CHECK(std::ranges::any_of(warnings, [](const auto &w) { return has(w.message, "duplicate joint name 'l_elbow'"); }));

  // Check the persisted document, including descriptions, references and ROUTEs.
  const auto xml = sdk::XmlWriter{}.writeDocument(mapped.document);
  auto reread = sdk::parseDocument(xml, sdk::Encoding::XML);
  for (const auto &d : sdk::validate(reread, {.hanim = false, .profile = false}).diagnostics)
    if (std::string_view(sdk::severityName(d.severity)) == "error") FAIL_CHECK(d.message);
  auto aligned = sdk::RuntimeSession::create(std::move(reread));
  auto source = sdk::RuntimeSession::create(std::move(plain.document));
  const HAnimHumanoid *human = nullptr;
  sdk::forEachNode(aligned->scene(), [&](const auto *node) {
    if (const auto *h = dynamic_cast<const HAnimHumanoid *>(node)) human = h;
  });
  REQUIRE(human);
  CHECK(human->getLoa() == (even ? 0 : -1));
  auto nameFor = [&](std::string_view description) -> std::string {
    for (const auto &ref : human->getJoints())
      if (const auto *joint = dynamic_cast<const HAnimJoint *>(ref.get());
          joint && joint->getDescription() == description)
        return joint->getName();
    return {};
  };
  CHECK(nameFor(names[2]) == "humanoid_root");
  CHECK(nameFor(names[3]) == "vl5");
  CHECK(nameFor(names[4]) == "vt10");
  CHECK(nameFor(names[5]) == "r_shoulder");
  CHECK(nameFor(names[6]) == "l_carpal_proximal_interphalangeal_5");
  CHECK(nameFor(names[7]) == names[7]);
  CHECK(nameFor(names[9]) == "l_elbow");
  CHECK(nameFor(names[10]) == "l_elbow");
  const auto *coord = dynamic_cast<const Coordinate *>(human->getSkinCoord().get());
  REQUIRE(coord);
  REQUIRE(coord->getPoint().size() == 3);
  CHECK(coord->getPoint()[1].x == doctest::Approx(xScale));
  CHECK(coord->getPoint()[2].y == doctest::Approx(2));
  CHECK(std::abs(coord->getPoint()[2].z) < 1e-6f);

  auto samePoint = [](SFVec3f a, SFVec3f b) {
    CHECK(a.x == doctest::Approx(b.x));
    CHECK(a.y == doctest::Approx(b.y));
    CHECK(a.z == doctest::Approx(b.z));
  };
  const auto hip = human->getJoints().front();
  samePoint(aligned->context().worldTransformAny(hip.get()).transformPoint({0, 0, 0}), {3.1f, 5, 5});
  const auto frame = aligned->context().worldTransformAny(human);
  samePoint(frame.transformPoint({0, 0, 0}), {3.1f, 4, 5});
  samePoint(frame.transformDirection({1, 0, 0}), {1, 0, 0});
  samePoint(frame.transformDirection({0, 1, 0}), {0, 1, 0});
  samePoint(frame.transformDirection({0, 0, 1}), {0, 0, 1});
  aligned->tick(0);
  source->tick(0);
  for (const double now : {0.0, 0.5}) {
    aligned->tick(now);
    source->tick(now);
    const auto a = aligned->fullSnapshot(), b = source->fullSnapshot();
    REQUIRE(a.added.size() == 1);
    REQUIRE(b.added.size() == 1);
    const auto &aItem = aligned->extractor().item(a.added.front());
    const auto &bItem = source->extractor().item(b.added.front());
    const auto aMesh = aligned->extractor().deformedMesh(a.added.front());
    const auto bMesh = source->extractor().deformedMesh(b.added.front());
    REQUIRE(aMesh.positions.size() == bMesh.positions.size());
    REQUIRE(aMesh.positions.size() == 3);
    CHECK(aMesh.ccw == (xScale > 0));
    for (std::size_t i = 0; i < aMesh.positions.size(); ++i)
      samePoint(aItem.worldTransform.transformPoint(aMesh.positions[i]),
                bItem.worldTransform.transformPoint(bMesh.positions[i]));
    // Source vertex 1 has both a skin influence and a +Z morph. Check the
    // animated result independently of the comparison with default import.
    const auto corner = std::ranges::find(aItem.mesh->sourceCoordIndex, 1u);
    REQUIRE(corner != aItem.mesh->sourceCoordIndex.end());
    const float fraction = static_cast<float>(now);
    const auto position = aMesh.positions[static_cast<std::size_t>(corner - aItem.mesh->sourceCoordIndex.begin())];
    samePoint(aItem.worldTransform.transformPoint(position),
              {3.1f + 0.2f * fraction + xScale * (1 + 0.25f * fraction),
               5 + 0.2f * fraction, 5});
    CHECK(aMesh.normals.front().z == doctest::Approx(1));
  }
}

TEST_CASE("HAnim import declares the highest complete articulation level") {
  const std::pair<int, int> levels[] = {{0, 0}, {1, 1}, {2, 2}, {3, 3}, {4, 4}, {1, 0}, {1, -1}};
  for (const auto &pair : levels) {
    // Plain locals: clang 14 cannot capture structured bindings in CAPTURE.
    const int level = pair.first;
    const int expected = pair.second;
    CAPTURE(level);
    CAPTURE(expected);
    imp::ImportScene s;
    imp::ImportSkin skin;
    const auto table = sdk::standardJointNames();
    std::unordered_map<std::string_view, int> indices;
    for (const auto &entry : table) {
      if (entry.loa > level) continue;
      const int index = static_cast<int>(s.nodes.size());
      imp::ImportNode joint;
      joint.name = entry.name;
      s.nodes.push_back(std::move(joint));
      auto parent = entry.parent;
      while (!parent.empty() && !indices.contains(parent)) {
        const auto ancestor = std::ranges::find(table, parent, &sdk::HAnimName::name);
        REQUIRE(ancestor != table.end());
        parent = ancestor->parent;
      }
      if (!parent.empty()) s.nodes[indices.at(parent)].childIndices.push_back(index);
      indices.emplace(entry.name, index);
      skin.joints.push_back(index);
    }
    if (expected == 0 && level == 1) { // all LOA 1 names, knee on the wrong leg
      const int knee = indices.at("l_knee");
      std::erase(s.nodes[indices.at("l_hip")].childIndices, knee);
      s.nodes[indices.at("r_hip")].childIndices.push_back(knee);
    }
    if (expected < 0) { // two distinct joints map to humanoid_root
      const int extra = static_cast<int>(s.nodes.size());
      s.nodes.emplace_back().name = "Hips";
      s.nodes.front().childIndices.push_back(extra);
      skin.joints.push_back(extra);
    }
    s.roots = {0};
    s.skins.push_back(std::move(skin));
    imp::EmitOptions opts;
    opts.hanim = true;
    auto document = imp::emitDocument(s, opts);
    REQUIRE(document.scene.rootNodes.size() == 1);
    const auto *human = dynamic_cast<const x3d::nodes::HAnimHumanoid *>(document.scene.rootNodes.front().get());
    REQUIRE(human);
    CHECK(human->getLoa() == expected);
    if (expected == level) CHECK(sdk::validateHAnim(*human).empty());
  }
}

TEST_CASE("HAnim import uses only the selected scene's rig ancestors") {
  imp::ImportScene s;
  s.nodes.resize(3);
  s.nodes[0].trs = imp::Trs{{}, {0, 0, 0, 1}, {9, 9, 9}};
  s.nodes[0].childIndices = {1};
  s.nodes[1].childIndices = {2};
  s.nodes[2].name = "rig:HiPs";
  s.roots = {1};
  s.skins.push_back({"Body", {2}, {}, -1, std::nullopt});
  imp::EmitOptions opts;
  opts.hanim = true;
  imp::EmitReport report;
  auto document = imp::emitDocument(s, opts, &report);
  const auto human = std::dynamic_pointer_cast<x3d::nodes::HAnimHumanoid>(
      document.scene.resolve("Body"));
  REQUIRE(human);
  CHECK(human->getLoa() == 0);
  REQUIRE(human->getSkeleton().size() == 1);
  CHECK(human->getJoints() == human->getSkeleton());
  CHECK(report.warnings.empty());
}

TEST_CASE("HAnim import resolves BVH shoulders and VRM thumb naming conventions") {
  imp::ImportScene s;
  const std::pair<std::string, std::string> bones[] = {
      {"LeftCollar", "l_sternoclavicular"}, {"LeftShoulder", "l_shoulder"},
      {"LeftElbow", "l_elbow"}, {"LeftWrist", "l_radiocarpal"},
      {"leftThumbProximal", "l_carpometacarpal_1"}, {"leftThumbIntermediate", "l_metacarpophalangeal_1"},
      {"rightThumbMetacarpal", "r_carpometacarpal_1"}, {"rightThumbProximal", "r_metacarpophalangeal_1"},
      {"RightShoulder", "r_sternoclavicular"}, {"RightUpArm", "r_shoulder"}};
  imp::ImportSkin skin;
  for (const auto &bone : bones) {
    const int i = static_cast<int>(s.nodes.size());
    s.nodes.emplace_back().name = bone.first;
    if (i > 0) s.nodes.front().childIndices.push_back(i);
    skin.joints.push_back(i);
  }
  s.skins.push_back(skin);
  imp::EmitOptions opts;
  opts.hanim = true;
  imp::EmitReport report;
  const auto document = imp::emitDocument(s, opts, &report);
  CHECK(report.warnings.empty());
  for (const auto &[name, expected] : bones) {
    const auto joint = std::dynamic_pointer_cast<x3d::nodes::HAnimJoint>(document.scene.resolve(name));
    REQUIRE(joint);
    CHECK(joint->getName() == expected);
  }
}

TEST_CASE("HAnim import preserves normal direction under large anisotropic scale") {
  imp::ImportScene s;
  s.nodes.resize(3);
  s.nodes[0].trs = imp::Trs{{}, {0, 0, 0, 1}, {1e13f, 1, 1}};
  s.nodes[0].childIndices = {1};
  s.nodes[1].name = "Hips";
  s.nodes[2].skin = 0;
  s.nodes[2].meshIndices = {0};
  auto mesh = triangle(-1);
  mesh.normals.assign(3, {1, 0, 0});
  mesh.influences.assign(3, {{0, 1}});
  s.meshes.push_back(mesh);
  s.skins.push_back({"Rig", {1}, {}, -1, std::nullopt});
  imp::EmitOptions opts;
  opts.hanim = true;
  const auto document = imp::emitDocument(s, opts);
  const auto human = std::dynamic_pointer_cast<x3d::nodes::HAnimHumanoid>(document.scene.resolve("Rig"));
  REQUIRE(human);
  const auto normals = std::dynamic_pointer_cast<x3d::nodes::Normal>(human->getSkinNormal());
  REQUIRE(normals);
  REQUIRE(normals->getVector().size() == 3);
  CHECK(normals->getVector().front() == x3d::core::SFVec3f{1, 0, 0});
}

TEST_CASE("HAnim import keeps small rig rotations and morphed point positions") {
  imp::ImportScene s;
  s.nodes.resize(3);
  s.nodes[0].trs = imp::Trs{{}, {0, 0, 0.00005f, 1}, {2, 1, 1}};
  s.nodes[0].childIndices = {1};
  s.nodes[1].name = "Hips";
  s.nodes[2].skin = 0;
  s.nodes[2].meshIndices = {0, 1};
  s.meshes.push_back(triangle(-1));
  imp::ImportMesh points;
  points.topology = imp::ImportMesh::Topology::Points;
  points.positions = {{1, 0, 0}};
  points.morphTargets = {{{{2, 0, 0}}, {}}};
  points.morphWeights = {0.5f};
  s.meshes.push_back(points);
  s.skins.push_back({"Rig", {1}, {}, -1, std::nullopt});
  imp::EmitOptions opts;
  opts.hanim = true;
  const auto document = imp::emitDocument(s, opts);
  const auto human = std::dynamic_pointer_cast<x3d::nodes::HAnimHumanoid>(document.scene.resolve("Rig"));
  REQUIRE(human);
  REQUIRE(human->getSkeleton().size() == 1);
  const auto basis = std::dynamic_pointer_cast<x3d::nodes::HAnimJoint>(human->getSkeleton().front());
  REQUIRE(basis);
  CHECK(std::abs(basis->getRotation().angle - 0.0001f) < 1e-8f);
  const x3d::nodes::PointSet *pointSet = nullptr;
  sdk::forEachNode(document.scene, [&](const auto *node) {
    if (const auto *ps = dynamic_cast<const x3d::nodes::PointSet *>(node)) pointSet = ps;
  });
  REQUIRE(pointSet);
  const auto coord = std::dynamic_pointer_cast<x3d::nodes::Coordinate>(pointSet->getCoord());
  REQUIRE(coord);
  REQUIRE(coord->getPoint().size() == 1);
  CHECK(coord->getPoint()[0].x == doctest::Approx(4));
  CHECK(std::abs(coord->getPoint()[0].y - 0.0004f) < 1e-7f);
}

TEST_CASE("HAnim import adds no joint for the rounding of a large bind") {
  // Rotated joints below a rig in centimetres, with the constant scale
  // channels that many exporters write.
  imp::ImportScene s;
  const std::vector<std::string> names = {"Hips", "LeftUpLeg", "LeftLeg", "LeftFoot", "LeftToeBase"};
  s.nodes.resize(names.size() + 1);
  s.nodes[0].trs = imp::Trs{{}, {0, 0, 0, 1}, {100, 100, 100}};
  s.nodes[0].childIndices = {1};
  s.roots = {0};
  imp::ImportSkin skin;
  imp::ImportAnimation move;
  auto world = sdk::Mat4::scale({100, 100, 100});
  for (std::size_t i = 0; i < names.size(); ++i) {
    const int node = static_cast<int>(i) + 1;
    const float x = 0.3f + 0.1f * static_cast<float>(i), y = 0.5f, z = -0.2f;
    const float w = std::sqrt(1 - x * x - y * y - z * z);
    auto &joint = s.nodes[i + 1];
    joint.name = names[i];
    joint.trs = imp::Trs{{0.1f, 0.4f, 0.3f}, {x, y, z, w}, {1, 1, 1}};
    if (i + 1 < names.size()) joint.childIndices = {node + 1};
    const float angle = 2 * std::acos(w), sine = std::sqrt(1 - w * w);
    world = world * sdk::Mat4::translation({0.1f, 0.4f, 0.3f}) *
            sdk::Mat4::rotation({x / sine, y / sine, z / sine, angle});
    imp::Mat4 inverse;
    inverse.m = world.inverse().m;
    skin.joints.push_back(node);
    skin.inverseBind.push_back(inverse);
    move.channels.push_back({imp::AnimationChannel::Path::Scale, imp::AnimationChannel::Interpolation::Linear,
                             node, {0, 1}, {1, 1, 1, 1, 1, 1}});
  }
  s.skins.push_back(skin);
  s.animations.push_back(move);
  imp::EmitOptions opts;
  SUBCASE("plain") {}
  SUBCASE("aligned") { opts.hanim = true; }
  imp::EmitReport report;
  imp::emitDocument(s, opts, &report);
  CHECK(report.joints == names.size());
  CHECK(report.warnings.empty());
}

TEST_CASE("HAnim import retains a singular frame and maps the joints") {
  imp::ImportScene s;
  s.nodes.resize(3);
  s.nodes[0].name = "Rig";
  s.nodes[0].trs = imp::Trs{{1, 2, 3}, {0, 0, 0, 1}, {1, 0, 2}};
  s.nodes[0].childIndices = {1, 2};
  s.nodes[1].name = "LEFTFOOT";
  s.nodes[2].name = "RIGHTFOOT";
  s.skins.push_back({"Feet", {1, 2}, {}, -1, std::nullopt});
  imp::EmitOptions opts;
  opts.hanim = true;
  imp::EmitReport report;
  auto document = imp::emitDocument(s, opts, &report);
  const auto human = std::dynamic_pointer_cast<x3d::nodes::HAnimHumanoid>(document.scene.resolve("Rig"));
  REQUIRE(human);
  CHECK(human->getLoa() == -1);
  CHECK(human->getTranslation() == x3d::core::SFVec3f{1, 2, 3});
  CHECK(human->getScale() == x3d::core::SFVec3f{1, 0, 2});
  REQUIRE(human->getJoints().size() == 2);
  CHECK(dynamic_cast<const x3d::nodes::HAnimJoint &>(*human->getJoints()[0]).getName() == "l_talocrural");
  REQUIRE(report.warnings.size() == 1);
  CHECK(has(report.warnings[0].message, "singular rig frame"));
}

TEST_CASE("HAnim import emits each tree of a multi-root skin once") {
  imp::ImportScene s;
  s.nodes.resize(2);
  s.nodes[0].name = "Hips";
  s.nodes[0].meshIndices = {0}; // rigid geometry attached to a joint
  s.meshes.push_back(triangle(-1));
  s.nodes[1].name = "leftHand";
  s.skins.push_back({"Rig", {0, 1}, {}, -1, std::nullopt});
  SUBCASE("explicit scene roots") { s.roots = {1, 0}; }
  SUBCASE("inferred scene roots") {}
  imp::EmitOptions opts;
  opts.hanim = true;
  auto document = imp::emitDocument(s, opts);
  REQUIRE(document.scene.rootNodes.size() == 1);
  const auto human = std::dynamic_pointer_cast<x3d::nodes::HAnimHumanoid>(document.scene.rootNodes.front());
  REQUIRE(human);
  REQUIRE(human->getJoints().size() == 2);
  CHECK(human->getSkeleton() == human->getJoints());
  CHECK(human->getLoa() == 0);
  auto session = sdk::RuntimeSession::create(std::move(document));
  CHECK(session->fullSnapshot().added.size() == 1);
}

TEST_CASE("HAnim import breaks a cycle in a programmatic joint hierarchy") {
  imp::ImportScene s;
  s.nodes.resize(2);
  s.nodes[0].name = "Hips";
  s.nodes[0].childIndices = {1};
  s.nodes[1].name = "Spine";
  s.nodes[1].childIndices = {0};
  s.skins.push_back({"Rig", {0, 1}, {}, -1, std::nullopt});
  imp::EmitOptions opts;
  opts.hanim = true;
  imp::EmitReport report;
  auto document = imp::emitDocument(s, opts, &report);
  REQUIRE(document.scene.rootNodes.size() == 1);
  const auto human = std::dynamic_pointer_cast<x3d::nodes::HAnimHumanoid>(document.scene.rootNodes.front());
  REQUIRE(human);
  CHECK(human->getJoints().size() == 2);
  REQUIRE(report.warnings.size() == 1);
  CHECK(has(report.warnings[0].message, "cycle in import hierarchy"));
}

TEST_CASE("emit: transmission becomes blended PhysicalMaterial transparency") {
  imp::ImportMaterial mat;
  mat.pbr = imp::PbrParams{};
  mat.transmission = 0.6f;
  imp::EmitReport rep;
  const std::string xml = xmlOf(oneMesh(triangle(0), mat), &rep);
  CHECK(has(xml, "<PhysicalMaterial"));
  // 0.6 of the light that ior 1.5 lets through two faces.
  CHECK(materialOf<x3d::nodes::PhysicalMaterial>(oneMesh(triangle(0), mat))->getTransparency() ==
        doctest::Approx(0.6f * 0.9216f));
  CHECK(has(xml, "alphaMode=\"BLEND\""));
  CHECK(rep.warnings.size() == 1);
}

TEST_CASE("emit: a hierarchy deeper than kMaxNestingDepth is cut and reported") {
  // ImportScene is public input; a 100000-deep chain must not exhaust the stack.
  imp::ImportScene s;
  constexpr int kDepth = 100000;
  s.nodes.resize(kDepth);
  for (int i = 0; i + 1 < kDepth; ++i) s.nodes[static_cast<std::size_t>(i)].childIndices = {i + 1};
  s.roots = {0};
  imp::EmitReport rep;
  const auto doc = imp::emitDocument(s, {}, &rep);
  CHECK(rep.transforms == x3d::kMaxNestingDepth);
  CHECK(std::ranges::any_of(rep.warnings, [](const auto &w) { return has(w.message, "dropped"); }));
}

TEST_CASE("emit: two skins with disjoint joints under one ancestor share one humanoid") {
  // Rig holds four joints: skin A uses 1 and 2, skin B uses 3 and 4. Both
  // sets have Rig as their common ancestor; neither skin may be dropped.
  imp::ImportScene s;
  s.nodes.resize(5);
  s.nodes[0].name = "Rig";
  s.nodes[0].childIndices = {1, 2, 3, 4};
  for (int i = 1; i <= 4; ++i) s.nodes[static_cast<std::size_t>(i)].name = "j" + std::to_string(i);
  s.roots = {0};
  s.skins.push_back({"A", {1, 2}, {}, -1, std::nullopt});
  s.skins.push_back({"B", {3, 4}, {}, -1, std::nullopt});
  imp::EmitReport rep;
  auto document = imp::emitDocument(s, {}, &rep);
  CHECK(rep.humanoids == 1);
  CHECK(rep.joints == 4);
  CHECK(std::any_of(rep.warnings.begin(), rep.warnings.end(),
                    [](const auto &w) { return has(w.message, "emitted as one humanoid"); }));
  REQUIRE(document.scene.rootNodes.size() == 1);
  const auto human = std::dynamic_pointer_cast<x3d::nodes::HAnimHumanoid>(document.scene.rootNodes.front());
  REQUIRE(human);
  CHECK(human->getJoints().size() == 4);
}

TEST_CASE("emit: baked morph targets and their names are reported once per mesh") {
  imp::ImportScene s = oneMesh(triangle(0), imp::ImportMaterial{});
  imp::EmitReport none;
  xmlOf(s, &none);
  CHECK(none.warnings.empty());

  const std::vector<imp::Vec3> up = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
  s.meshes[0].morphTargets = {{up, {}, "smile"}, {up, {}}, {up, {}, "blink\xff"}};
  s.meshes[0].morphWeights = {0.5f, 0, 0};
  imp::ImportNode second = s.nodes[0];
  second.morphWeights = {0, 1, 0};
  s.nodes.push_back(second);
  s.roots.push_back(1);
  imp::EmitReport rep;
  xmlOf(s, &rep);
  REQUIRE(rep.warnings.size() == 2);
  using Warning = imp::ImportWarning;
  for (const Warning &w : rep.warnings) {
    CHECK(w.content == Warning::Content::Geometry);
    const bool names = w.effect == Warning::Effect::Dropped;
    CHECK(w.count == (names ? 2 : 3));
    CHECK(has(w.message, names ? "morph target names dropped: blink\xEF\xBF\xBD, smile" : "baked into the points"));
  }
}

TEST_CASE("emit: live morphs move the points as the baked ones do, and take a weight from an event") {
  using x3d::nodes::HAnimDisplacer;
  imp::ImportScene s;
  auto mesh = triangle(-1);
  mesh.normals = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
  mesh.morphTargets = {{{{0, 0, 2}, {0, 0, 0}, {0, 0, 0}}, {{0, 1, 0}, {0, 0, 0}, {0, 0, 0}}, "smile"},
                       {{{0, 0, 0}, {0, 3, 0}, {1, 0, 0}}, {}}};
  mesh.morphWeights = {0.5f, 0};
  bool skinned = false;
  SUBCASE("a placed mesh") {}
  SUBCASE("a skin") { skinned = true; }
  CAPTURE(skinned);
  s.nodes.resize(2);
  s.nodes[1].name = "Hips";
  s.nodes[1].trs = imp::Trs{{0, 1, 0}, {0, 0, 0.6f, 0.8f}};
  s.nodes[0].meshIndices = {0, 1};
  s.roots = {0, 1};
  if (skinned) {
    mesh.influences = {{{0, 1.f}}, {{0, 1.f}}, {{0, 1.f}}};
    s.nodes[0].skin = 0;
    s.skins.push_back({"Rig", {1}, {}, -1, std::nullopt});
  }
  s.meshes = {mesh, mesh}; // two primitives of one glTF mesh
  using Path = imp::AnimationChannel::Path;
  using Interpolation = imp::AnimationChannel::Interpolation;
  s.animations.push_back({"Talk", {{Path::Weights, Interpolation::Linear, 0, {0, 1}, {0.5f, 0, 1, 1}}}});

  imp::ImportOptions opts;
  opts.textures = false;
  auto baked = imp::importScene(s, ".", opts);
  opts.liveMorphs = true;
  auto live = imp::importScene(s, ".", opts);
  CHECK(live.document.version == (skinned ? "4.1" : "4.0"));
  REQUIRE(live.report.emit.warnings.size() == 1);
  CHECK(has(live.report.emit.warnings[0].message, "morph target normals dropped"));

  auto reread = sdk::parseDocument(sdk::XmlWriter{}.writeDocument(live.document), sdk::Encoding::XML);
  for (const auto &d : sdk::validate(reread, {.hanim = false, .profile = false}).diagnostics)
    if (std::string_view(sdk::severityName(d.severity)) == "error") FAIL_CHECK(d.message);
  auto a = sdk::RuntimeSession::create(std::move(reread));
  auto b = sdk::RuntimeSession::create(std::move(baked.document));
  std::vector<std::shared_ptr<HAnimDisplacer>> smiles, others;
  sdk::forEachNode(a->scene(), [&](auto *node) {
    if (auto *d = dynamic_cast<const HAnimDisplacer *>(node))
      (d->getName() == "smile" ? smiles : others)
          .push_back(std::dynamic_pointer_cast<HAnimDisplacer>(a->scene().resolve(d->getDEF())));
  });
  REQUIRE(smiles.size() == 2);
  REQUIRE(others.size() == 2);
  CHECK(smiles[0]->getWeight() == 0.5f);
  CHECK(smiles[0]->getCoordIndex().size() == 1); // only the points a target moves
  CHECK(others[0]->getName() == "Target1");

  const auto points = [](auto &session) {
    std::vector<x3d::core::SFVec3f> out;
    for (const auto id : session.fullSnapshot().added) {
      const auto &item = session.extractor().item(id);
      for (const auto &p : session.extractor().deformedMesh(id).positions)
        out.push_back(item.worldTransform.transformPoint(p));
    }
    return out;
  };
  a->tick(0);
  b->tick(0);
  for (const double now : {0.0, 0.25, 0.75}) {
    a->tick(now);
    b->tick(now);
    const auto p = points(*a), q = points(*b);
    REQUIRE(p.size() == 6);
    REQUIRE(q.size() == p.size());
    for (std::size_t i = 0; i < p.size(); ++i) {
      CAPTURE(i);
      CHECK(std::abs(p[i].x - q[i].x) < 1e-5f);
      CHECK(std::abs(p[i].y - q[i].y) < 1e-5f);
      CHECK(std::abs(p[i].z - q[i].z) < 1e-5f);
    }
  }
  CHECK(smiles[1]->getWeight() == doctest::Approx(0.875));
  CHECK(others[1]->getWeight() == doctest::Approx(0.75));
}

TEST_CASE("emit: baking a morph animation is bounded") {
  // 100,000 vertices at 20,000 keys would bake 24 GB of coordinates.
  imp::ImportScene s;
  imp::ImportMesh mesh;
  mesh.topology = imp::ImportMesh::Topology::Points;
  mesh.positions.resize(100000);
  mesh.morphTargets.resize(1);
  mesh.morphTargets[0].positions.resize(100000);
  mesh.morphWeights = {0};
  s.meshes.push_back(mesh);
  s.nodes.resize(1);
  s.nodes[0].meshIndices = {0};
  s.roots = {0};
  imp::AnimationChannel ch;
  ch.target = 0;
  ch.path = imp::AnimationChannel::Path::Weights;
  for (int i = 0; i < 20000; ++i) ch.times.push_back(static_cast<float>(i));
  ch.values.assign(ch.times.size(), 0.5f);
  s.animations.push_back({"morph", {ch}});
  CHECK_THROWS_WITH_AS(imp::emitDocument(s), doctest::Contains("import budget"), std::runtime_error);
  s.animations[0].channels[0].times.resize(10);
  s.animations[0].channels[0].values.resize(10);
  CHECK_NOTHROW(imp::emitDocument(s));
}

TEST_CASE("emit: linear unlit colours are sRGB-encoded for UnlitMaterial") {
  imp::ImportMaterial m;
  m.unlit = true;
  m.pbr = imp::PbrParams{{1.0f, 0.21404114f, 0.0f, 1.0f}, 0.0f, 1.0f};
  auto s = oneMesh(triangle(0), m);
  CHECK(materialOf<x3d::nodes::UnlitMaterial>(s)->getEmissiveColor().g == doctest::Approx(0.5f));
  // Lines take the same path: X3D shows them with an UnlitMaterial.
  s.materials[0].unlit = false;
  s.meshes[0].topology = imp::ImportMesh::Topology::Lines;
  s.meshes[0].indices = {0, 1};
  CHECK(materialOf<x3d::nodes::UnlitMaterial>(s)->getEmissiveColor().g == doctest::Approx(0.5f));
}

TEST_CASE("emit: clear glass stays visible and absorption tints it") {
  imp::ImportMaterial glass;
  glass.pbr = imp::PbrParams{{1, 1, 1, 1}, 0.0f, 0.0f};
  glass.transmission = 1;
  auto of = [](const imp::ImportMaterial &m) {
    return materialOf<x3d::nodes::PhysicalMaterial>(oneMesh(triangle(0), m));
  };
  // ior 1.5 reflects 4% at each of two faces.
  CHECK(of(glass)->getTransparency() == doctest::Approx(0.9216f));
  glass.attenuationColor = {0.25f, 1, 1};
  glass.attenuationDistance = 2;
  glass.thickness = 1;
  const auto tinted = of(glass);
  CHECK(tinted->getBaseColor().r == doctest::Approx(0.5f));
  CHECK(tinted->getBaseColor().g == doctest::Approx(1.0f));
  CHECK(tinted->getTransparency() < 0.9f);
  // A cut-out keeps its alpha test instead of vanishing below the cutoff.
  glass.alpha = imp::AlphaMode::Mask;
  CHECK(of(glass)->getTransparency() == 0.0f);
}

TEST_CASE("emit: facets for glTF triangles without normals") {
  auto mesh = triangle(-1);
  mesh.normals.clear();
  mesh.flatNormals = true;
  imp::ImportScene s = oneMesh(mesh, {});
  CHECK(has(xmlOf(s), "normalPerVertex=\"false\""));
  s.meshes[0].flatNormals = false;
  CHECK_FALSE(has(xmlOf(s), "normalPerVertex"));
}

TEST_CASE("emit: a hidden node hides its subtree and turns its lights off") {
  imp::ImportScene s = oneMesh(triangle(0), {});
  s.lights.emplace_back();
  imp::ImportNode child;
  child.name = "lamp";
  child.light = 0;
  s.nodes.push_back(child);
  s.nodes[0].childIndices = {static_cast<int>(s.nodes.size()) - 1};
  CHECK_FALSE(has(xmlOf(s), "visible="));
  s.nodes[0].visible = false;
  std::string xml = xmlOf(s);
  CHECK(has(xml, "visible=\"false\""));
  CHECK(has(xml, "on=\"false\""));
  // Animated: one sequencer drives the Transform and the light.
  s.nodes[0].visible = true;
  imp::ImportAnimation a;
  a.channels.push_back({imp::AnimationChannel::Path::Visibility, imp::AnimationChannel::Interpolation::Step,
                        0, {0, 1, 2}, {1, 0, 1}});
  s.animations.push_back(a);
  xml = xmlOf(s);
  CHECK(has(xml, "<BooleanSequencer"));
  CHECK(has(xml, "keyValue=\"true false true\""));
  CHECK(has(xml, "toField=\"visible\""));
  CHECK(has(xml, "toField=\"on\""));
}

TEST_CASE("emit: a sheared node matrix is kept exactly") {
  // No product of one translation, rotation and axis scale is a shear;
  // Transform holds it through scaleOrientation.
  imp::ImportScene s;
  imp::ImportMesh mesh;
  mesh.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  mesh.indices = {0, 1, 2};
  s.meshes.push_back(mesh);
  imp::ImportNode n;
  n.localTransform.m = {1, 0, 0, 0, 0.5f, 1, 0, 0, 0, 0.25f, 2, 0, 3, 4, 5, 1};
  n.meshIndices = {0};
  s.nodes.push_back(n);
  s.roots = {0};
  imp::ImportOptions o;
  o.textures = false;
  auto session = sdk::RuntimeSession::create(imp::importScene(s, "", o).document);
  session->tick(0);
  auto &ex = session->extractor();
  const auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 1);
  const auto &world = ex.item(snap.added[0]).worldTransform;
  for (std::size_t i = 0; i < 16; ++i)
    CHECK(world.m[i] == doctest::Approx(n.localTransform.m[i]).epsilon(1e-4));
}

TEST_CASE("emit: a coat layer and an index of refraction are reported as dropped") {
  imp::ImportScene s;
  imp::ImportMaterial m;
  m.pbr = imp::PbrParams{};
  m.clearcoat = 1;
  m.ior = 1.33f;
  s.materials.push_back(m);
  imp::ImportMesh mesh;
  mesh.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  mesh.indices = {0, 1, 2};
  mesh.materialIndex = 0;
  s.meshes.push_back(mesh);
  imp::ImportNode node;
  node.meshIndices = {0};
  s.nodes.push_back(node);
  s.roots = {0};
  imp::EmitReport report;
  imp::emitDocument(s, {}, &report);
  const auto warned = [&](const std::string &text) {
    return std::ranges::any_of(report.warnings, [&](const auto &w) { return w.message.find(text) != std::string::npos; });
  };
  CHECK(warned("clearcoat"));
  CHECK(warned("index of refraction"));
}

TEST_CASE("emit: a warning says what it concerns, whether it was dropped, and how often") {
  imp::ImportMaterial coated;
  coated.pbr = imp::PbrParams{};
  coated.clearcoat = 1;
  imp::ImportScene s = oneMesh(triangle(0), coated);
  s.materials.push_back(coated);
  s.meshes.push_back(triangle(1));
  s.nodes[0].meshIndices = {0, 1};
  imp::EmitReport rep;
  imp::emitDocument(s, {}, &rep);
  REQUIRE(rep.warnings.size() == 1);
  CHECK(rep.warnings[0].content == imp::ImportWarning::Content::Material);
  CHECK(rep.warnings[0].effect == imp::ImportWarning::Effect::Dropped);
  CHECK(rep.warnings[0].count == 2);
}
