#include "CoordDisplacers.hpp"
#include "GeoFrame.hpp"
#include "HAnimSkin.hpp"
#include "SceneExtractor.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateDouble.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/HAnimSite.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "parse/X3DParse.hpp"
#include "doctest/doctest.h"
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <numbers>
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime::hanim;
using x3d::runtime::extract::displaceCoordOwnerPoints;
static bool near(float a,float b) { return std::fabs(a-b)<1e-4f; }
static void xy(SFVec3f p,float x,float y) { CHECK(near(p.x,x)); CHECK(near(p.y,y)); }
static std::shared_ptr<HAnimHumanoid> humanoid(const std::shared_ptr<Coordinate> &c,
    const std::vector<std::shared_ptr<HAnimJoint>> &joints) {
  auto h=std::make_shared<HAnimHumanoid>();
  h->setSkinCoord(c);
  MFNode list; for (auto &j:joints) list.push_back(j);
  h->setJoints(list);
  if (!joints.empty()) h->setSkeleton({joints[0]});
  return h;
}
TEST_CASE("two joint arm, skeleton pose and unweighted vertex") {
  auto c=std::make_shared<Coordinate>();
  c->setPoint({{0,0,0},{2,0,0},{3,0,0}});
  auto shoulder=std::make_shared<HAnimJoint>(), elbow=std::make_shared<HAnimJoint>();
  shoulder->setChildren({elbow});
  elbow->setTranslation({2,0,0});
  elbow->setSkinCoordIndex({2}); elbow->setSkinCoordWeight({1});
  auto h=humanoid(c,{shoulder,elbow});
  h->setTranslation({100,0,0}); // excluded from the humanoid-local pose
  auto b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  CHECK(b.joints.size()==2);
  elbow->setRotation({0,0,1,std::numbers::pi_v<float>/2});
  auto pose=evaluatePose(b, x3d::runtime::geo::builtinProjection());
  std::vector<SFVec3f> p; deform(b,pose,p,nullptr);
  xy(p[0],0,0); xy(p[1],2,0); xy(p[2],2,3);
}
TEST_CASE("weight normalization, unbounded influences and inverse transpose normals") {
  auto c=std::make_shared<Coordinate>(); c->setPoint({{1,0,0}});
  auto normal=std::make_shared<Normal>(); normal->setVector({{1,1,0}});
  std::vector<std::shared_ptr<HAnimJoint>> joints;
  for (int i=0;i<5;++i) {
    auto j=std::make_shared<HAnimJoint>();
    j->setSkinCoordIndex({0}); j->setSkinCoordWeight({2});
    j->setTranslation({float(i),0,0});
    joints.push_back(j);
  }
  auto h=humanoid(c,joints); h->setSkinNormal(normal);
  h->setSkeleton({joints[0],joints[1],joints[2],joints[3],joints[4]});
  auto b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  CHECK(b.influences.size()==5);
  for (const auto &in:b.influences) CHECK(near(in.weight,.2f));
  auto pose=evaluatePose(b, x3d::runtime::geo::builtinProjection());
  std::vector<SFVec3f> p,n; deform(b,pose,p,&n);
  xy(p[0],3,0);
  joints[0]->setScale({2,1,1});
  pose=evaluatePose(b, x3d::runtime::geo::builtinProjection()); deform(b,pose,p,&n);
  // Blend of four identity normal maps and one inverse-scale map.
  CHECK(near(n[0].x, .9f/std::sqrt(.9f*.9f+1)));
  CHECK(near(n[0].y, 1/std::sqrt(.9f*.9f+1)));
}
TEST_CASE("weights below 1 leave the rest of a vertex at its bind position") {
  const auto &projection = x3d::runtime::geo::builtinProjection();
  // Per vertex: one joint at 0.5, two that add to 0.75, two that add to 2,
  // thirds that miss 1 by rounding alone, and one held by nothing.
  auto c=std::make_shared<Coordinate>();
  c->setPoint({{1,0,0},{1,0,0},{1,0,0},{1,0,0},{1,0,0}});
  auto normal=std::make_shared<Normal>(); normal->setVector({{1,0,0},{1,0,0},{1,0,0},{1,0,0},{1,0,0}});
  auto a=std::make_shared<HAnimJoint>(), d=std::make_shared<HAnimJoint>();
  a->setSkinCoordIndex({0,1,2,3}); a->setSkinCoordWeight({0.5f,0.5f,1,0.3333333f});
  d->setSkinCoordIndex({1,2,3}); d->setSkinCoordWeight({0.25f,1,0.6666666f});
  a->setTranslation({0,4,0}); d->setTranslation({0,0,8});
  auto h=humanoid(c,{a,d}); h->setSkinNormal(normal);
  h->setSkeleton({a,d});
  const auto b=compileBinding(*h, projection);
  CHECK(b.diagnostics.empty());
  CHECK(b.hasRest);
  REQUIRE(b.paletteSize()==3);
  // Every influenced vertex's weights add to 1, with the rest entry last.
  CHECK(b.influenceOffset==std::vector<std::uint32_t>{0,2,5,7,9,9});
  CHECK(b.influences[1].joint==2);
  CHECK(b.influences[4].joint==2);
  CHECK(near(b.influences[4].weight,.25f));
  auto pose=evaluatePose(b, projection);
  REQUIRE(pose.palette.size()==3);
  CHECK(pose.palette[2].m==x3d::runtime::Mat4::identity().m);
  std::vector<SFVec3f> p,n; deform(b,pose,p,&n);
  const auto at=[&](size_t i, float x, float y, float z) {
    CAPTURE(i);
    CHECK(near(p[i].x,x)); CHECK(near(p[i].y,y)); CHECK(near(p[i].z,z));
  };
  at(0,1,2,0); at(1,1,2,2); at(2,1,2,4); at(3,1,4/3.f,16/3.f); at(4,1,0,0);
  // A half-held normal turns half way.
  a->setRotation({0,0,1,std::numbers::pi_v<float>/2});
  pose=evaluatePose(b, projection); deform(b,pose,p,&n);
  CHECK(near(n[0].x,std::sqrt(.5f))); CHECK(near(n[0].y,std::sqrt(.5f)));
  // Without such a vertex the palette holds the joints alone.
  a->setSkinCoordWeight({1,0.75f,1,0.3333333f});
  CHECK_FALSE(compileBinding(*h, projection).hasRest);
}
TEST_CASE("the blend equals the scalar sums bit for bit, and a displacer at rest adds nothing") {
  std::vector<SFVec3f> bind, normals;
  for (int i=0;i<200;++i) {
    bind.push_back({std::sin(i*1.3f),i*.01f,std::cos(i*.7f)});
    normals.push_back({std::cos(i*.9f),std::sin(i*.4f),.3f});
  }
  auto c=std::make_shared<Coordinate>(); c->setPoint(bind);
  auto normal=std::make_shared<Normal>(); normal->setVector(normals);
  std::vector<std::shared_ptr<HAnimJoint>> joints;
  for (int j=0;j<7;++j) {
    auto joint=std::make_shared<HAnimJoint>();
    MFInt32 index; MFFloat weight;
    for (int i=j;i<200;i+=j+1) { index.push_back(i); weight.push_back(.1f+std::fabs(std::sin(i+j*2.f))); }
    joint->setSkinCoordIndex(index); joint->setSkinCoordWeight(weight);
    joint->setTranslation({.1f*j,.2f,-.05f*j});
    joint->setCenter({0,.3f*j,.1f}); joint->setScale({1.f+.1f*j,1,.9f});
    joint->setRotation({.3f,1,.2f*j,.4f*j});
    if (j) joints.back()->setChildren({joint});
    joints.push_back(joint);
  }
  auto rest=std::make_shared<HAnimDisplacer>();
  rest->setCoordIndex({5}); rest->setDisplacements({{1,1,1}}); rest->setWeight(0);
  joints[2]->setDisplacers({rest});
  auto h=humanoid(c,joints); h->setSkinNormal(normal); h->setDisplacers({rest});
  const auto b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  const auto pose=evaluatePose(b, x3d::runtime::geo::builtinProjection());
  std::vector<SFVec3f> p,n; deform(b,pose,p,&n);
  int differing=0;
  for (size_t i=0;i<bind.size();++i) {
    SFVec3f sp{},sn{};
    for (auto k=b.influenceOffset[i];k<b.influenceOffset[i+1];++k) {
      const auto &in=b.influences[k];
      const auto q=pose.palette[in.joint].transformPoint(bind[i]);
      const auto v=pose.palette[in.joint].inverse().m;
      const auto &a=normals[i];
      sp={sp.x+q.x*in.weight,sp.y+q.y*in.weight,sp.z+q.z*in.weight};
      sn={sn.x+(v[0]*a.x+v[1]*a.y+v[2]*a.z)*in.weight,
          sn.y+(v[4]*a.x+v[5]*a.y+v[6]*a.z)*in.weight,
          sn.z+(v[8]*a.x+v[9]*a.y+v[10]*a.z)*in.weight};
    }
    const float inverse=1/std::sqrt(sn.x*sn.x+sn.y*sn.y+sn.z*sn.z);
    differing+=!(p[i]==sp) || !(n[i]==SFVec3f{sn.x*inverse,sn.y*inverse,sn.z*inverse});
  }
  CHECK(differing==0);
}
TEST_CASE("v2 bind fields use joint-list positions and single-value rule") {
  auto c=std::make_shared<Coordinate>(); c->setPoint({{9,0,0}});
  auto bind=std::make_shared<CoordinateDouble>(); bind->setPoint({{2,0,0}});
  auto currentNormal=std::make_shared<Normal>(); currentNormal->setVector({{0,1,0}});
  auto bindNormal=std::make_shared<Normal>(); bindNormal->setVector({{1,0,0}});
  auto a=std::make_shared<HAnimJoint>(), bJoint=std::make_shared<HAnimJoint>();
  bJoint->setSkinCoordIndex({0}); bJoint->setSkinCoordWeight({1});
  bJoint->setTranslation({4,0,0});
  auto h=humanoid(c,{a,bJoint}); h->setSkeleton({a,bJoint});
  h->setSkinBindingCoords(bind);
  h->setSkinNormal(currentNormal); h->setSkinBindingNormals(bindNormal);
  h->setJointBindingPositions({{1,0,0},{4,0,0}});
  auto b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  std::vector<SFVec3f> p,n; deform(b,evaluatePose(b, x3d::runtime::geo::builtinProjection()),p,&n);
  xy(p[0],2,0);
  xy(n[0],1,0);
  h->setJointBindingPositions({{4,0,0}});
  bJoint->setTranslation({5,0,0});
  b=compileBinding(*h, x3d::runtime::geo::builtinProjection()); deform(b,evaluatePose(b, x3d::runtime::geo::builtinProjection()),p,nullptr);
  xy(p[0],3,0); // the single authored value also applies to the second joint
  bJoint->setTranslation({4,0,0});
  bJoint->setRotation({0,0,1,std::numbers::pi_v<float>/2});
  bJoint->setScale({2,1,1});
  h->setJointBindingRotations({{0,0,1,std::numbers::pi_v<float>/2}});
  h->setJointBindingScales({{2,1,1}});
  b=compileBinding(*h, x3d::runtime::geo::builtinProjection()); deform(b,evaluatePose(b, x3d::runtime::geo::builtinProjection()),p,nullptr);
  xy(p[0],2,0);
}
TEST_CASE("child joint binding matrix composes with its parent binding") {
  auto c=std::make_shared<Coordinate>(); c->setPoint({{3,0,0}});
  auto parent=std::make_shared<HAnimJoint>(), child=std::make_shared<HAnimJoint>();
  parent->setName("humanoid_root"); child->setName("child");
  parent->setChildren({child});
  parent->setTranslation({2,0,0});
  child->setTranslation({1,0,0});
  child->setSkinCoordIndex({0}); child->setSkinCoordWeight({1});
  auto h=humanoid(c,{parent,child});
  h->setName("audit_humanoid");
  h->setSkeletalConfiguration("CUSTOM");
  h->setJointBindingPositions({{2,0,0},{1,0,0}});
  auto binding=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  std::vector<SFVec3f> p;
  deform(binding,evaluatePose(binding, x3d::runtime::geo::builtinProjection()),p,nullptr);
  REQUIRE(p.size()==1);
  CHECK(p[0].x==doctest::Approx(3)); // current skeleton equals binding pose
}
TEST_CASE("CoordinateDouble is accepted as a legacy skinCoord source") {
  auto h=std::make_shared<HAnimHumanoid>();
  auto c=std::make_shared<CoordinateDouble>(); c->setPoint({{1.25,2.5,3.75}});
  h->setSkinCoord(c);
  auto b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  CHECK(b.bindPositions.size()==1);
  CHECK(near(b.bindPositions[0].x,1.25f));
  CHECK(b.influenceOffset.size()==2);
  CHECK(b.influenceOffset[1]==0);
}
TEST_CASE("joint and segment displacers read live weights") {
  auto c=std::make_shared<Coordinate>(); c->setPoint({{1,0,0}});
  auto j=std::make_shared<HAnimJoint>();
  j->setSkinCoordIndex({0}); j->setSkinCoordWeight({1});
  j->setRotation({0,0,1,std::numbers::pi_v<float>/2});
  auto d=std::make_shared<HAnimDisplacer>();
  d->setCoordIndex({0}); d->setDisplacements({{1,0,0}}); d->setWeight(2);
  j->setDisplacers({d});
  auto h=humanoid(c,{j});
  auto b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  std::vector<SFVec3f> p; deform(b,evaluatePose(b, x3d::runtime::geo::builtinProjection()),p,nullptr); xy(p[0],0,3);
  d->setWeight(-1); deform(b,evaluatePose(b, x3d::runtime::geo::builtinProjection()),p,nullptr); xy(p[0],0,0);
  auto segment=std::make_shared<HAnimSegment>();
  auto shape=std::make_shared<Shape>();
  auto reusedShape=std::make_shared<Shape>();
  auto geo=std::make_shared<IndexedFaceSet>();
  geo->setCoord(c); shape->setGeometry(geo); reusedShape->setGeometry(geo);
  segment->setChildren({shape,reusedShape}); // USE of the same geometry/Coordinate
  segment->setDisplacers({d}); h->setSegments({segment});
  p=c->getPoint();
  // Displacer coordIndex refers to the Segment's own coord (§26.3.4).
  CHECK_FALSE(displaceCoordOwnerPoints(*segment,*c,p)); xy(p[0],1,0);
  segment->setCoord(c);
  CHECK(displaceCoordOwnerPoints(*segment,*c,p)); xy(p[0],0,0);
  CHECK(c->getPoint()[0].x==1); // authored Coordinate untouched
}
// X3D 4.1 HAnimSite.coord/displacers: the same rule as a Segment's.
TEST_CASE("Site displacers offset the Site's own coord") {
  auto c=std::make_shared<Coordinate>(); c->setPoint({{1,0,0},{2,0,0}});
  auto d=std::make_shared<HAnimDisplacer>();
  d->setCoordIndex({1}); d->setDisplacements({{0,1,0}}); d->setWeight(0.5f);
  auto site=std::make_shared<HAnimSite>();
  site->setDisplacers({d});
  std::vector<SFVec3f> p=c->getPoint();
  CHECK_FALSE(displaceCoordOwnerPoints(*site,*c,p)); // no coord yet
  site->setCoord(c);
  CHECK(displaceCoordOwnerPoints(*site,*c,p)); xy(p[1],2,0.5f);
  CHECK_FALSE(displaceCoordOwnerPoints(*std::make_shared<HAnimJoint>(),*c,p)); // not an owner
}
// X3D 4.1 HAnimHumanoid.displacers: offsets in skinCoord's bind space, applied
// before skinning, so the joint rotation turns them with the vertex.
TEST_CASE("humanoid displacers reshape the bind mesh before skinning") {
  auto c=std::make_shared<Coordinate>(); c->setPoint({{1,0,0},{5,0,0}});
  auto j=std::make_shared<HAnimJoint>();
  j->setSkinCoordIndex({0}); j->setSkinCoordWeight({1});
  j->setRotation({0,0,1,std::numbers::pi_v<float>/2});
  auto d=std::make_shared<HAnimDisplacer>();
  d->setCoordIndex({0,1}); d->setDisplacements({{1,0,0},{0,1,0}}); d->setWeight(1);
  auto h=humanoid(c,{j});
  h->setDisplacers({d});
  auto b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  REQUIRE(b.displacers.size()==1);
  CHECK(b.displacers[0].joint==JointDisplacer::kHumanoid);
  std::vector<SFVec3f> p; deform(b,evaluatePose(b, x3d::runtime::geo::builtinProjection()),p,nullptr);
  xy(p[0],0,2); // (1,0,0)+(1,0,0) then rotated 90 degrees by the joint
  xy(p[1],5,1); // unweighted vertex: displaced, not skinned
  d->setWeight(0); deform(b,evaluatePose(b, x3d::runtime::geo::builtinProjection()),p,nullptr);
  xy(p[0],0,1); xy(p[1],5,0);
}
TEST_CASE("bad input diagnostics and weighted skeleton-only joints") {
  auto c=std::make_shared<Coordinate>(); c->setPoint({{1,0,0}});
  auto a=std::make_shared<HAnimJoint>(), extra=std::make_shared<HAnimJoint>();
  a->setChildren({extra});
  extra->setSkinCoordIndex({0,4}); extra->setSkinCoordWeight({-1,1});
  auto h=humanoid(c,{a,a});
  auto b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  CHECK(b.joints.size()==2);
  CHECK(b.influences.empty());
  CHECK(b.diagnostics.size()>=2);
  extra->setSkinCoordIndex({0,1,2});
  b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  CHECK(b.diagnostics.size()>=2);
}

TEST_CASE("a negative skin weight is reported and left out") {
  auto c=std::make_shared<Coordinate>(); c->setPoint({{1,0,0}});
  auto a=std::make_shared<HAnimJoint>(), b2=std::make_shared<HAnimJoint>();
  a->setSkinCoordIndex({0}); a->setSkinCoordWeight({-1});
  b2->setSkinCoordIndex({0}); b2->setSkinCoordWeight({1});
  auto h=humanoid(c,{a,b2});
  h->setSkeleton({a,b2});
  auto b=compileBinding(*h, x3d::runtime::geo::builtinProjection());
  REQUIRE(b.influences.size()==1);
  CHECK(b.influences[0].joint==1);
  CHECK(near(b.influences[0].weight,1.0f));
  CHECK(b.diagnostics.size()==1);
}

TEST_CASE("generated skin normals follow pose changes and newly split corners") {
  auto coord = std::make_shared<Coordinate>();
  coord->setPoint({{0,0,0}, {1,0,0}, {1,1,0}, {0,1,0}});
  auto faces = std::make_shared<IndexedFaceSet>();
  faces->setCoord(coord);
  faces->setCoordIndexUnchecked({0,1,2,-1,0,2,3,-1});
  auto shape = std::make_shared<Shape>();
  shape->setGeometry(faces);
  auto joint = std::make_shared<HAnimJoint>();
  joint->setSkinCoordIndex({0});
  joint->setSkinCoordWeight({1});
  auto skin = humanoid(coord, {joint});
  skin->setSkin({shape});
  x3d::runtime::Scene scene;
  scene.addRootNode(skin);
  x3d::runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  x3d::runtime::extract::SceneExtractor extractor(ctx, scene);
  const auto snapshot = extractor.fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto id = snapshot.added.front();
  const auto rest = extractor.deformedMesh(id);
  REQUIRE(rest.normals.size() == 6);
  CHECK(rest.normals[0] == rest.normals[3]);

  ctx.postEvent(joint.get(), "rotation", SFRotation{0,1,0,std::numbers::pi_v<float>/2});
  ctx.tick(1);
  extractor.delta();
  const auto posed = extractor.deformedMesh(id);
  REQUIRE(posed.normals.size() == 6);
  CHECK(near(posed.normals[0].x, 1));
  CHECK(posed.normals[0] == posed.normals[3]);
  CHECK(posed.normals[1] == rest.normals[1]);

  // Bend only the second face. Coordinate 0 now has two distinct normals.
  ctx.postEvent(coord.get(), "point", MFVec3f{{0,0,0}, {1,0,0}, {1,1,0}, {0,0,1}});
  ctx.tick(2);
  extractor.delta();
  const auto bent = extractor.deformedMesh(id);
  REQUIRE(bent.normals.size() == 6);
  CHECK(bent.normals[0] == posed.normals[0]);
  CHECK(near(bent.normals[3].z, -std::sqrt(0.5f)));
}

TEST_CASE("optional archive skin smoke and timing") {
  const char *root=std::getenv("X3D_ARCHIVE_DIR");
  if (!root) { MESSAGE("X3D_ARCHIVE_DIR unset; archive smoke skipped"); return; }
  namespace fs=std::filesystem;
  const auto base=fs::path(root)/"HumanoidAnimation";
  struct Fixture { const char *file; size_t influences; bool rest; };
  for (const auto &fixture : {
         Fixture{"Skin/BoxMan2.x3d",240,true},
         Fixture{"WinterAndSpring/Leif.x3d",86492,true},
         Fixture{"WinterAndSpring/GrampsAnimations.x3d",321453,false}}) {
    auto doc=x3d::codec::parseFile((base/fixture.file).string());
    std::shared_ptr<X3DNode> found;
    std::unordered_set<const X3DNode *> seen;
    auto search=[&](auto &&self,const std::shared_ptr<X3DNode> &n)->void {
      if (!n || found || !seen.insert(n.get()).second) return;
      if (dynamic_cast<HAnimHumanoid *>(n.get())) { found=n; return; }
      for (const auto &f:n->fields()) {
        if (!f.get) continue;
        if (f.type==X3DFieldType::SFNode)
          self(self,std::any_cast<std::shared_ptr<X3DNode>>(f.get(*n)));
        else if (f.type==X3DFieldType::MFNode)
          for (const auto &c:std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(f.get(*n))) self(self,c);
      }
    };
    for (const auto &n:doc.scene.rootNodes) search(search,n);
    REQUIRE(found);
    auto t0=std::chrono::steady_clock::now();
    auto b=compileBinding(*found, x3d::runtime::geo::builtinProjection());
    auto t1=std::chrono::steady_clock::now();
    CHECK(b.influences.size()==fixture.influences);
    auto pose=evaluatePose(b, x3d::runtime::geo::builtinProjection());
    std::vector<SFVec3f> p;
    deform(b,pose,p,nullptr);
    auto t2=std::chrono::steady_clock::now();
    if (fixture.rest) {
      REQUIRE(p.size()==b.bindPositions.size());
      for (size_t i=0;i<p.size();++i) {
        CHECK(near(p[i].x,b.bindPositions[i].x));
        CHECK(near(p[i].y,b.bindPositions[i].y));
        CHECK(near(p[i].z,b.bindPositions[i].z));
      }
    }
    std::cout << fixture.file << " compile="
      << std::chrono::duration<double,std::milli>(t1-t0).count() << "ms pose+deform="
      << std::chrono::duration<double,std::milli>(t2-t1).count() << "ms\n";
  }
}

// skinStream + skinFrame evaluated the way a GPU skinning shader does must
// give deformedMesh: generated (gathered and split) normals, authored
// normals, humanoid and joint displacers, an unweighted vertex.
namespace {
using x3d::runtime::extract::MeshData;
using x3d::runtime::extract::SceneExtractor;
SFVec3f gpuUnit(SFVec3f v, SFVec3f fallback) {
  const float length = std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);
  return length > 0 && std::isfinite(length) ? SFVec3f{v.x/length,v.y/length,v.z/length} : fallback;
}
MeshData gpuDeform(const SceneExtractor &extractor, x3d::runtime::extract::RenderItemId id) {
  const auto &base = *extractor.item(id).mesh;
  const auto stream = extractor.skinStream(id);
  const auto frame = extractor.skinFrame(id);
  MeshData out = base;
  REQUIRE(stream.binding);
  const auto &b = *stream.binding;
  REQUIRE(stream.cornerSource.size() == base.positions.size());
  for (std::size_t i = 0; i < base.positions.size(); ++i) {
    const auto s = stream.cornerSource[i];
    if (s == SceneExtractor::kKeepCorner) continue;
    SFVec3f q = b.bindPositions[s];
    if (!frame.preOffset.empty()) q = {q.x+frame.preOffset[s].x, q.y+frame.preOffset[s].y, q.z+frame.preOffset[s].z};
    const auto first = b.influenceOffset[s], last = b.influenceOffset[s+1];
    SFVec3f p = q, n{0,0,0};
    const SFVec3f n0 = stream.cornerNormal.empty() ? SFVec3f{} : stream.cornerNormal[i];
    if (first < last) {
      p = {0,0,0};
      for (auto k = first; k < last; ++k) {
        const auto &in = b.influences[k];
        if (in.joint >= frame.palette.size()) continue;
        const auto t = frame.palette[in.joint].transformPoint(q);
        p = {p.x+in.weight*t.x, p.y+in.weight*t.y, p.z+in.weight*t.z};
        const auto m = frame.normalPalette[in.joint].transformDirection(n0);
        n = {n.x+in.weight*m.x, n.y+in.weight*m.y, n.z+in.weight*m.z};
      }
    }
    if (!frame.postOffset.empty()) p = {p.x+frame.postOffset[s].x, p.y+frame.postOffset[s].y, p.z+frame.postOffset[s].z};
    out.positions[i] = p;
    if (!stream.cornerNormal.empty()) out.normals[i] = first < last ? gpuUnit(n, n0) : n0;
  }
  return out;
}
void checkGpuMatchesCpu(const SceneExtractor &extractor, x3d::runtime::extract::RenderItemId id) {
  const auto cpu = extractor.deformedMesh(id);
  const auto gpu = gpuDeform(extractor, id);
  REQUIRE(cpu.positions.size() == gpu.positions.size());
  REQUIRE(cpu.normals.size() == gpu.normals.size());
  const auto close = [](SFVec3f a, SFVec3f b) {
    return std::fabs(a.x-b.x) < 1e-5f && std::fabs(a.y-b.y) < 1e-5f && std::fabs(a.z-b.z) < 1e-5f;
  };
  for (std::size_t i = 0; i < cpu.positions.size(); ++i) CHECK(close(cpu.positions[i], gpu.positions[i]));
  for (std::size_t i = 0; i < cpu.normals.size(); ++i) CHECK(close(cpu.normals[i], gpu.normals[i]));
  const auto frame = extractor.skinFrame(id);
  const auto &stream = extractor.skinStream(id);
  for (std::size_t i = 0; i < cpu.positions.size(); ++i)
    if (stream.cornerSource[i] != SceneExtractor::kKeepCorner)
      CHECK(close(frame.posedPositions[stream.cornerSource[i]], cpu.positions[i]));
}
} // namespace

TEST_CASE("GPU skinning input reproduces the CPU deformed mesh") {
  auto coord = std::make_shared<Coordinate>();
  coord->setPoint({{0,0,0}, {1,0,0}, {1,1,0}, {0,1,0}, {2,2,0}});
  auto faces = std::make_shared<IndexedFaceSet>();
  faces->setCoord(coord);
  faces->setCoordIndexUnchecked({0,1,2,-1,0,2,3,-1,2,4,3,-1});
  auto shape = std::make_shared<Shape>();
  shape->setGeometry(faces);
  auto root = std::make_shared<HAnimJoint>();
  root->setSkinCoordIndex({0, 1, 2, 3});
  root->setSkinCoordWeight({1, 0.5f, 1, 0.25f}); // point 3 is half held
  auto arm = std::make_shared<HAnimJoint>();
  arm->setCenter({1,0,0});
  arm->setSkinCoordIndex({1, 3});
  arm->setSkinCoordWeight({0.5f, 0.25f});
  root->setChildren({arm});
  auto jointDisplacer = std::make_shared<HAnimDisplacer>();
  jointDisplacer->setCoordIndex({1, 2}); jointDisplacer->setDisplacements({{0,0,0.25f}, {0.1f,0,0}});
  jointDisplacer->setWeight(0.5f);
  arm->setDisplacers({jointDisplacer});
  auto skin = humanoid(coord, {root, arm});
  auto bodyDisplacer = std::make_shared<HAnimDisplacer>();
  bodyDisplacer->setCoordIndex({2, 4}); bodyDisplacer->setDisplacements({{0,0.5f,0}, {0,0,1}});
  bodyDisplacer->setWeight(1);
  skin->setDisplacers({bodyDisplacer});
  skin->setSkin({shape});
  x3d::runtime::Scene scene;
  scene.addRootNode(skin);
  x3d::runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor extractor(ctx, scene);
  const auto snapshot = extractor.fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto id = snapshot.added.front();
  CHECK(extractor.skinStream(id).cornerSource.size() == extractor.item(id).mesh->positions.size());
  CHECK(extractor.skinFrame(id).preOffset.size() == 5);
  checkGpuMatchesCpu(extractor, id);

  ctx.postEvent(root.get(), "rotation", SFRotation{0,1,0,0.7f});
  ctx.postEvent(arm.get(), "rotation", SFRotation{0,0,1,1.1f});
  ctx.tick(1);
  extractor.delta();
  checkGpuMatchesCpu(extractor, id);

  // Split the corners of coordinate 0: each corner now skins its own normal.
  ctx.postEvent(coord.get(), "point", MFVec3f{{0,0,0}, {1,0,0}, {1,1,0}, {0,0,1}, {2,2,0}});
  ctx.tick(2);
  extractor.delta();
  checkGpuMatchesCpu(extractor, id);

  // Authored per-vertex normals.
  auto normal = std::make_shared<Normal>();
  normal->setVector({{0,0,1}, {0,0.6f,0.8f}, {0.6f,0,0.8f}, {0,0,1}, {0,0,1}});
  skin->setSkinNormal(normal);
  faces->setNormal(normal);
  x3d::runtime::Scene authoredScene;
  authoredScene.addRootNode(skin);
  x3d::runtime::X3DExecutionContext authoredCtx;
  authoredCtx.buildSceneGraph(authoredScene);
  SceneExtractor authored(authoredCtx, authoredScene);
  const auto authoredSnapshot = authored.fullSnapshot();
  REQUIRE(authoredSnapshot.added.size() == 1);
  CHECK_FALSE(authored.skinStream(authoredSnapshot.added.front()).cornerNormal.empty());
  checkGpuMatchesCpu(authored, authoredSnapshot.added.front());
}
