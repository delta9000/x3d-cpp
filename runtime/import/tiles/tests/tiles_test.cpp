#include "x3d/tiles.hpp"
#include "../Metadata.hpp"
#include "AssetImport.hpp"
#include "ManagedChildren.hpp"
#include "RuntimeSession.hpp"
#include "math/GeoFrame.hpp"
#include "X3DDocument.hpp"
#include "ShaderExtract.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/PointSet.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/nodes/MetadataBoolean.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/nodes/MetadataString.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Transform.hpp"
#include "doctest/doctest.h"

#include <bit>
#include <filesystem>
#include <fstream>
#include <map>
#include <numbers>
#include <sstream>

namespace {
using namespace x3d::tiles;
using Bytes = std::vector<std::uint8_t>;
using x3d::runtime::extract::AssetKind;
using x3d::runtime::extract::AssetResult;
using x3d::runtime::Scene;
namespace fs = std::filesystem;

Bytes bytes(std::string_view s) { return {s.begin(),s.end()}; }
Bytes file(const fs::path &path) {
  std::ifstream in(path,std::ios::binary);
  if (!in) throw std::runtime_error("missing fixture " + path.string());
  return {std::istreambuf_iterator<char>(in),{}};
}
void word(Bytes &out, std::uint32_t n) {
  for (int i=0; i<4; ++i) out.push_back(static_cast<std::uint8_t>(n>>(i*8)));
}
void floats(Bytes &out, std::initializer_list<float> values) {
  for (float v : values) word(out,std::bit_cast<std::uint32_t>(v));
}
void append(Bytes &out, const Bytes &part) { out.insert(out.end(),part.begin(),part.end()); }
Bytes container(std::string kind, std::string ft, Bytes bin, Bytes payload={}, unsigned format=1) {
  const unsigned h = kind=="i3dm"?32:28;
  while ((h+ft.size())%8) ft += ' ';
  while (bin.size()%8) bin.push_back(0);
  while (payload.size()%8) payload.push_back(0);
  Bytes out = bytes(kind);
  for (std::uint32_t n : {1u,static_cast<unsigned>(h+ft.size()+bin.size()+payload.size()),
       static_cast<unsigned>(ft.size()),static_cast<unsigned>(bin.size()),0u,0u}) word(out,n);
  if (kind=="i3dm") word(out,format);
  append(out,bytes(ft)); append(out,bin); append(out,payload);
  return out;
}
Bytes composite(Bytes a, Bytes b) {
  auto out = bytes("cmpt"); word(out,1); word(out,static_cast<std::uint32_t>(16+a.size()+b.size())); word(out,2);
  append(out,a); append(out,b);
  return out;
}
Bytes cloud() {
  Bytes bin;
  floats(bin,{1,2,3,0,1,0});
  bin.insert(bin.end(),{255,128,0,64});
  return container("pnts",R"({"POINTS_LENGTH":1,"POSITION":{"byteOffset":0},"NORMAL":{"byteOffset":12},"RGBA":{"byteOffset":24},"RTC_CENTER":[5,6,7]})",bin);
}
constexpr auto bound = R"("boundingVolume":{"sphere":[0,0,0,2]})";
std::string tile(std::string uri, double error=0, std::string fields={}) {
  return "{"+std::string(bound)+",\"geometricError\":"+std::to_string(error)+
      (uri.empty()?"":",\"content\":{\"uri\":\""+uri+"\"}")+fields+"}";
}
Bytes document(std::string root, std::string extra={}) {
  return bytes("{\"asset\":{\"version\":\"1.1\"},\"geometricError\":100,"+extra+"\"root\":"+root+"}");
}
Selection settle(Tileset &set, const View &v={}, double error=16) {
  for (int i=0; i<48; ++i) {
    auto s=set.tick(std::span(&v,1),error);
    if (!s.pending) return s;
  }
  throw std::runtime_error("tileset did not settle");
}
std::vector<std::string> urls(const Selection &s) {
  std::vector<std::string> result;
  for (const auto &c:s.contents) result.push_back(c->uri);
  std::ranges::sort(result);
  return result;
}
TEST_CASE("tiles: documentOf clones the graph, keeping sharing, DEF names and ROUTEs") {
  Scene source;
  auto group=std::make_shared<x3d::nodes::Group>();
  auto shape=std::make_shared<x3d::nodes::Shape>();
  group->setChildren({shape,shape});
  source.rootNodes.push_back(group);
  source.define("G",group);
  source.define("S",shape);
  source.routes.emplace_back("G","bboxSize","S","bboxSize");

  const x3d::runtime::X3DDocument doc=documentOf(source);
  REQUIRE(doc.scene.rootNodes.size()==1);
  const auto copy=std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[0]);
  REQUIRE(copy);
  CHECK(copy!=group);
  const auto children=copy->getChildren();
  REQUIRE(children.size()==2);
  CHECK(children[0]==children[1]);
  CHECK(children[0]!=std::static_pointer_cast<x3d::nodes::X3DNode>(shape));
  CHECK(doc.scene.defs.at("G")==doc.scene.rootNodes[0]);
  CHECK(doc.scene.defs.at("S")==children[0]);
  REQUIRE(doc.scene.routes.size()==1);
  CHECK(doc.scene.routes[0].fromNode=="G");
  CHECK(doc.scene.routes[0].toField=="bboxSize");
}

TEST_CASE("tiles: placed contents follow the selection as children of a running scene") {
  using namespace x3d::runtime;
  const auto content=[](std::vector<Matrix> placements) {
    auto scene=std::make_shared<Scene>();
    scene->rootNodes.push_back(std::make_shared<x3d::nodes::Shape>());
    Content made;
    made.scene=std::move(scene);
    made.placements=std::move(placements);
    return std::make_shared<const Content>(std::move(made));
  };
  const Matrix shifted{0,0,-2,0, 0,3,0,0, 1,0,0,0, 5,6,7,1};
  const auto one=content({shifted}), two=content({identity,shifted});

  X3DDocument world;
  auto parent=std::make_shared<x3d::nodes::Group>();
  const auto own=std::make_shared<x3d::nodes::Shape>();
  parent->setChildren({own});
  world.scene.rootNodes.push_back(parent);
  auto session=RuntimeSession::create(std::move(world));
  ManagedChildren tiles;
  const auto show=[&](std::vector<std::shared_ptr<const Content>> contents) {
    std::vector<ManagedChildren::Entry> entries;
    for (const auto &c:contents) entries.push_back({c,[&c] { return placedDocumentOf(*c); }});
    tiles.show(*session,*parent,entries);
    return parent->getChildren();
  };

  auto children=show({one,two});
  REQUIRE(children.size()==3);
  CHECK(children[0]==own);
  const auto single=std::dynamic_pointer_cast<x3d::nodes::Transform>(children[1]);
  REQUIRE(single);
  CHECK(single->getTranslation().y==6);
  CHECK(single->getScale().y==doctest::Approx(3));
  const auto pair=std::dynamic_pointer_cast<x3d::nodes::Group>(children[2]);
  REQUIRE(pair);
  REQUIRE(pair->getChildren().size()==2);
  const auto model=[&](int i) {
    return std::dynamic_pointer_cast<x3d::nodes::Transform>(pair->getChildren()[i])->getChildren().at(0);
  };
  CHECK(model(0)==model(1));

  const auto kept=children[2];
  children=show({two});
  REQUIRE(children.size()==2);
  CHECK(children[1]==kept);
  session->removeNode(parent.get(),"children",1); // by the host
  CHECK(show({}).size()==1);
  CHECK(show({one}).size()==2);
}

TEST_CASE("tiles: frameOf centres an earth-fixed root and keeps a local origin") {
  using namespace x3d::runtime;
  using x3d::core::SFVec3d;
  const auto frame=[](std::string volume,std::string transform={}) {
    return frameOf(document("{"+(transform.empty()?"":"\"transform\":["+transform+"],")+
                            "\"boundingVolume\":{"+volume+"},\"geometricError\":1}"));
  };
  const auto earth=[](double lon,double lat,double height) {
    constexpr double degree=std::numbers::pi/180;
    SFVec3d p;
    REQUIRE(geo::builtinProjection().geodeticToGeocentric(geo::Ellipsoid{},lat*degree,lon*degree,height,p));
    return p;
  };
  const auto same=[](const SFVec3d &a,const SFVec3d &b,double tolerance) {
    CHECK(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<=tolerance);
  };
  const auto degrees=[](std::initializer_list<double> corners,std::string heights) {
    std::ostringstream out;
    out.precision(17);
    out<<"\"region\":[";
    for (double d:corners) out<<d*std::numbers::pi/180<<',';
    return out.str()+heights+"]";
  };

  const auto region=degrees({7.7,46,7.8,46.05},"1500,4500");
  const auto alps=frame(region);
  same(alps.origin.origin,earth(7.75,46.025,3000),1e-6);
  const auto up=alps.origin.basis.up, higher=earth(7.75,46.025,3001);
  same(up,{higher.x-alps.origin.origin.x,higher.y-alps.origin.origin.y,higher.z-alps.origin.origin.z},1e-8);
  CHECK(std::hypot(alps.center.x,alps.center.y,alps.center.z)<1e-6);
  // A region is geographic whatever the transform.
  same(frame(region,"1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1").origin.origin,alps.origin.origin,1e-6);

  // 0.2 degrees of longitude across the antimeridian, 21.3 km by 11.1 km.
  const auto pacific=frame(degrees({179.9,-17,-179.9,-16.9},"0,100"));
  same(pacific.origin.origin,earth(180,-16.95,50),1e-3);
  CHECK(pacific.radius==doctest::Approx(12010).epsilon(.002));

  const auto city=earth(-75.6,40,100);
  std::ostringstream placed;
  placed.precision(17);
  placed<<"1,0,0,0, 0,1,0,0, 0,0,1,0, "<<city.x<<','<<city.y<<','<<city.z<<",1";
  const auto box=frame("\"box\":[0,0,0,50,0,0,0,50,0,0,0,20]",placed.str());
  same(box.origin.origin,city,1e-6);
  CHECK(box.radius==doctest::Approx(std::sqrt(5400.)));

  const auto local=frame("\"sphere\":[1,2,3,10]","2,0,0,0, 0,2,0,0, 0,0,2,0, 0,0,0,1");
  same(local.origin.origin,{0,0,0},0);
  CHECK(local.center==x3d::core::SFVec3f{2,6,-4});
  CHECK(local.radius==doctest::Approx(20));

  CHECK_THROWS(frameOf(bytes("{}")));
  CHECK_THROWS(frameOf(bytes("not json")));
}

TEST_CASE("tiles: screen-space error, REPLACE fallback and ADD selection") {
  for (bool add : {false,true}) {
    bool pending=true;
    auto assets=[&](const std::string &url,AssetKind k) {
      CHECK(k==AssetKind::Inline);
      if (url=="city/b" && pending) return AssetResult::makePending();
      return AssetResult::makeReady(cloud());
    };
    const auto root=tile("coarse",4,",\"refine\":\""+std::string(add?"ADD":"REPLACE")+
                         "\",\"children\":["+tile("a")+","+tile("b")+"]");
    Tileset set(document(root),"city/root.json",assets,{});
    View v{{0,0,103},std::numbers::pi/2,1000,{}};
    // f=500 px. D=101 gives 19.802 px, D=99 gives 20.202 px.
    CHECK(urls(settle(set,v,20))==std::vector<std::string>{"city/coarse"});
    v.eye.z=102; // D=100, exactly 20 pixels
    CHECK(urls(settle(set,v,20))==std::vector<std::string>{"city/coarse"});
    v.eye.z=101;
    Selection waiting;
    for (int n=0;n<3;++n) waiting=set.tick(std::span(&v,1),20);
    CHECK(waiting.pending);
    CHECK(urls(waiting)==(add?std::vector<std::string>{"city/a","city/coarse"}:
                               std::vector<std::string>{"city/coarse"}));
    pending=false;
    const auto fine=settle(set,v,20);
    CHECK(fine.errors.empty());
    CHECK(urls(fine)==(add?std::vector<std::string>{"city/a","city/b","city/coarse"}:
                           std::vector<std::string>{"city/a","city/b"}));
    std::weak_ptr<const Content> weak;
    { auto snapshot=settle(set,v,20); weak=snapshot.contents[0]; }
    CHECK(set.tick({}).contents.empty());
    CHECK_FALSE(weak.expired()); // fine still owns that snapshot
    v.eye.z=103;
    CHECK(urls(settle(set,v,20))==std::vector<std::string>{"city/coarse"});
  }
}

TEST_CASE("tiles: composite point attributes, RTC precision, glTF instances and groups") {
  const auto glb=file(fs::path(X3D_IMPORT_FIXTURES)/"twobox.glb");
  auto batched=container("b3dm",R"({"BATCH_LENGTH":0,"RTC_CENTER":[0.125,0,0]})",{},glb);
  Bytes transforms;
  floats(transforms,{1,2,3,4,5,6, 2,3});
  auto instanced=container("i3dm",R"({"INSTANCES_LENGTH":2,"POSITION":{"byteOffset":0},"SCALE":{"byteOffset":24}})",transforms,bytes("twobox.glb"),0);
  const auto cmpt=composite(batched,composite(instanced,cloud()));
  auto root=tile("",0,R"(,"transform":[1,0,0,0,0,1,0,0,0,0,1,0,6378137,0,0,1],"contents":[{"uri":"x.cmpt","group":0},{"uri":"model.glb","group":1}])");
  x3d::runtime::geo::OriginFrame origin;
  origin.origin={6378137,0,0};
  int decoded=0;
  auto models=[&](const std::vector<std::string> &u,const std::string &base) {
    CHECK(base=="site");
    if (u.front().starts_with("data:")) {
      auto payload=x3d::runtime::extract::shader_detail::decodeDataUrl(u.front());
      REQUIRE(payload);
      CHECK(bytes(*payload)==glb);
    } else CHECK((u.front()=="twobox.glb" || u.front()=="model.glb"));
    ++decoded;
    x3d::runtime::importer::ImportOptions options;
    options.textures=false;
    return std::make_shared<Scene>(x3d::runtime::importer::importFile(
        (fs::path(X3D_IMPORT_FIXTURES)/"twobox.glb").string(),options).document.scene);
  };
  Tileset set(document(root,"\"groups\":[{},{}],"),"site/tileset.json",
      [&](const std::string &u,AssetKind){return AssetResult::makeReady(u.ends_with(".cmpt")?cmpt:glb);},
      models,{},origin);
  const auto s=settle(set);
  REQUIRE(s.errors.empty());
  REQUIRE(s.contents.size()==4);
  CHECK(decoded==3);
  CHECK(s.contents[0]->group==0);
  CHECK(s.contents[0]->placements.at(0)[12]==0.125);
  CHECK(s.contents[0]->placements.at(0)[6]==1); // model Y -> world Z
  CHECK_FALSE(s.contents[0]->scene->rootNodes.empty());
  REQUIRE(s.contents[1]->placements.size()==2);
  CHECK(s.contents[1]->placements[1][12]==4);
  CHECK(s.contents[1]->placements[1][6]==3);
  CHECK(s.contents[2]->placements.at(0)[12]==5);
  auto shape=std::dynamic_pointer_cast<x3d::nodes::Shape>(s.contents[2]->scene->rootNodes.at(0));
  REQUIRE(shape);
  auto ps=std::dynamic_pointer_cast<x3d::nodes::PointSet>(shape->getGeometry());
  REQUIRE(ps);
  CHECK(std::dynamic_pointer_cast<x3d::nodes::Coordinate>(ps->getCoord())->getPoint().at(0).z==3);
  CHECK(std::dynamic_pointer_cast<x3d::nodes::Normal>(ps->getNormal())->getVector().at(0).y==1);
  CHECK(std::dynamic_pointer_cast<x3d::nodes::ColorRGBA>(ps->getColor())->getColor().at(0).a==doctest::Approx(64./255));
  CHECK(s.contents[3]->group==1);
}

TEST_CASE("tiles: external document base, cycles, scaled bounds and request fairness") {
  auto leaf=document(tile("points"));
  auto root=document(tile("",1,",\"children\":["+tile("sub/child")+","+tile("pending")+"]"));
  Limits limits;
  limits.requestsPerTick=1;
  std::vector<std::string> requests;
  auto assets=[&](const std::string &url,AssetKind){
    requests.push_back(url);
    if (url=="geo/pending") return AssetResult::makePending();
    return AssetResult::makeReady(url=="geo/sub/points"?cloud():leaf);
  };
  Tileset set(root,"geo/set",assets,{},limits);
  View v;
  std::array views{v};
  for (int i=0;i<9;++i) {
    auto old=requests.size();
    set.tick(views);
    CHECK(requests.size()-old<=1);
  }
  CHECK(urls(set.tick(views))==std::vector<std::string>{"geo/sub/points"});
  auto cycle=document(tile("sub/../set"));
  Tileset loop(cycle,"geo/set",[&](const auto &,auto){return AssetResult::makeReady(cycle);},{});
  auto failed=settle(loop);
  REQUIRE(failed.errors.size()==1);
  CHECK(failed.errors[0].find("cycle")!=std::string::npos);

  auto scaled=document(tile("large",4,R"(,"transform":[2,0,0,0,0,2,0,0,0,0,2,0,8,0,0,1],"children":[)"+tile("small")+"]"));
  Tileset ext(scaled,"set",[](auto &,auto){return AssetResult::makeReady(cloud());},{});
  v={{8,0,205},std::numbers::pi/2,1000,{}};
  CHECK(urls(settle(ext,v,20))==std::vector<std::string>{"large"});
  v.eye.z=203;
  CHECK(urls(settle(ext,v,20))==std::vector<std::string>{"small"});
  // The Y row includes a principal-point offset. Its focal scale is 0.9.
  x3d::runtime::Mat4 p{{1,0,0,0, 0,0.9f,0,0, 0,0.8f,0,-1, 0,0,1,0}};
  v.depth = x3d::runtime::ClipDepth::ZeroToOne;
  v.worldToClip = p * x3d::runtime::Mat4::translation({-8,0,-203});
  CHECK(urls(settle(ext,v,20))==std::vector<std::string>{"large"});
  p.m[5] = 2;
  v.worldToClip = p * x3d::runtime::Mat4::translation({-8,0,-203});
  CHECK(urls(settle(ext,v,20))==std::vector<std::string>{"small"});
  p.m[10] = 0.125f;
  p.m[14] = 1.125f;
  v.worldToClip = p * x3d::runtime::Mat4::translation({-8,0,-203});
  CHECK(settle(ext,v,20).contents.empty());
  v.worldToClip=x3d::runtime::Mat4::identity();
  CHECK(settle(ext,v,20).contents.empty());
}

TEST_CASE("tiles: a redirected tileset resolves its content and cycles by the final url") {
  const auto root=document(tile("latest"));
  std::string child="points";
  std::vector<std::string> requests;
  auto assets=[&](const std::string &url,AssetKind){
    requests.push_back(url);
    if (url=="https://a.test/latest") return AssetResult::makeReady(document(tile(child)),"https://b.test/v2/set.json");
    return AssetResult::makeReady(url=="https://b.test/v2/set.json"?document(tile(child)):cloud());
  };
  Tileset set(root,"https://a.test/set.json",assets,{});
  CHECK(settle(set).errors.empty());
  CHECK(requests==std::vector<std::string>{"https://a.test/latest","https://b.test/v2/points"});
  child="set.json";
  Tileset loop(root,"https://a.test/set.json",assets,{});
  const auto failed=settle(loop);
  REQUIRE(failed.errors.size()==1);
  CHECK(failed.errors[0].find("cycle")!=std::string::npos);
}

TEST_CASE("tiles: malformed lengths and counts are rejected before expansion") {
  Limits l;
  auto valid=cloud();
  for (std::size_t n=0;n<valid.size();++n)
    CHECK_THROWS_AS(detail::readContainer(std::span(valid).first(n),l),std::runtime_error);
  l.points=0;
  CHECK_THROWS(detail::readContainer(valid,l));
  l.points=1;
  CHECK_THROWS(detail::readContainer(composite(valid,valid),l));
  CHECK_THROWS(detail::readContainer(container("pnts",R"({"POINTS_LENGTH":1,"POSITION":{"byteOffset":10}})",Bytes(12)),l));
  auto huge=container("i3dm",R"({"INSTANCES_LENGTH":4294967295,"POSITION":{"byteOffset":0}})",{},bytes("x"),0);
  CHECK_THROWS(detail::readContainer(huge,l));
  l.contentBytes=16;
  CHECK_THROWS(detail::readContainer(valid,l));
  l=Limits{};
  auto root=document(tile("",1,",\"children\":["+tile("x")+"]"));
  l.depth=1;
  CHECK_THROWS(Tileset(root,"set",{},{},l));
  l.depth=4; l.children=0;
  CHECK_THROWS(Tileset(root,"set",{},{},l));
  l.children=4; l.jsonBytes=12;
  CHECK_THROWS(Tileset(root,"set",{},{},l));
  l=Limits{}; l.residentBytes=300; // holds the content record alone
  Tileset small(document(tile("x")),"set",[&](auto &,auto){return AssetResult::makeReady(valid);},{},l);
  CHECK_FALSE(settle(small).errors.empty());
}
TEST_CASE("tiles: content records, implicit specs and long URIs count against the resident budget") {
  Limits l;
  l.residentBytes=100000;
  const auto contents=[](std::size_t n) {
    std::string list;
    for (std::size_t i=0;i<n;++i) list+=std::string(i?",":"")+"{\"uri\":\"a\"}";
    return document(tile("",0,",\"contents\":["+list+"]"));
  };
  CHECK_NOTHROW(Tileset(contents(10),"set",{},{},l));
  CHECK_THROWS_AS(Tileset(contents(1000),"set",{},{},l),std::runtime_error);

  const std::string implicit=R"({"boundingVolume":{"box":[0,0,0,1,0,0,0,1,0,0,0,1]},"geometricError":0,
    "implicitTiling":{"subdivisionScheme":"OCTREE","availableLevels":1,"subtreeLevels":1,"subtrees":{"uri":"a"}}})";
  std::string many;
  for (int i=0;i<10;++i) many+=std::string(i?",":"")+implicit;
  CHECK_THROWS_AS(Tileset(document(tile("",0,",\"children\":["+many+"]"),"\"schemaUri\":\""+std::string(16000,'s')+"\","),
                          "set",{},{},l),std::runtime_error);

  // Every URL resolves to more than 20,000 bytes.
  const auto base="https://a.test/"+std::string(20000,'d')+"/set";
  for (bool found : {false,true}) {
    Tileset set(contents(10),base,[&](auto &,auto){return found?AssetResult::makeReady(cloud()):AssetResult::makeFailed();},{},l);
    const auto selected=settle(set);
    CHECK(selected.contents.size()+selected.errors.size()==10);
    std::size_t held=0;
    for (const auto &e:selected.errors) held+=e.size();
    for (const auto &c:selected.contents) held+=c->uri.size()+c->tilesetUri.size();
    CHECK(held<=l.residentBytes);
    CHECK(selected.contents.empty()!=found);
  }
}
TEST_CASE("tiles: a model over a parse limit fails alone; the host's own stops end the tick") {
  // An i3dm may name an X3D document, whose load has limits of its own.
  const auto model=container("i3dm",R"({"INSTANCES_LENGTH":1,"POSITION":{"byteOffset":0}})",Bytes(12),bytes("m.x3d"),0);
  bool cancelled=false;
  const auto root=document(tile("",0,",\"children\":["+tile("model")+","+tile("points")+"]"));
  Tileset set(root,"set",[&](const std::string &u,AssetKind){return AssetResult::makeReady(u=="model"?model:cloud());},
              [&](auto &,auto &)->std::shared_ptr<Scene> {
                if (cancelled) throw x3d::OperationCancelled("stop");
                throw x3d::ParseResourceLimitError("decompressed size");
              });
  const auto selected=settle(set);
  CHECK(urls(selected)==std::vector<std::string>{"points"});
  REQUIRE(selected.errors.size()==1);
  CHECK(selected.errors[0].find("decompressed size")!=std::string::npos);

  set.tick({}); // forgets the failure
  {
    const x3d::parse_meter::MeterScope meter({});
    CHECK_THROWS_AS(settle(set),x3d::ParseResourceLimitError);
  }
  set.tick({});
  cancelled=true;
  CHECK_THROWS_AS(settle(set),x3d::OperationCancelled);
}
TEST_CASE("tiles: quantized positions, oct normals, RGB565 and binary feature counts") {
  Bytes bin;
  word(bin,1); // POINTS_LENGTH
  bin.insert(bin.end(),{0xff,0xff,0x00,0x00,0x00,0x80, 128,128, 0x00,0xf8});
  const auto payload=container("pnts",R"({
    "POINTS_LENGTH":{"byteOffset":0},
    "POSITION_QUANTIZED":{"byteOffset":4},
    "QUANTIZED_VOLUME_OFFSET":[-1,3,5],"QUANTIZED_VOLUME_SCALE":[10,4,2],
    "NORMAL_OCT16P":{"byteOffset":10},"RGB565":{"byteOffset":12}
  })",bin);
  auto parts=detail::readContainer(payload,{});
  REQUIRE(parts.size()==1);
  auto &p=parts[0];
  CHECK(p.positions.at(0).x==9);
  CHECK(p.positions.at(0).y==3);
  CHECK(p.positions.at(0).z==doctest::Approx(5+2*32768./65535.));
  CHECK(p.normals.at(0).z>0.999f);
  CHECK(p.colors.at(0)==x3d::core::SFColorRGBA{1,0,0,1});
  auto tooMany=payload;
  tooMany[tooMany.size()-16]=3;
  CHECK_THROWS(detail::readContainer(tooMany,{}));
}

TEST_CASE("tiles: request slots persist across ticks and unload drops scene ownership") {
  auto root=document(tile("",0,",\"children\":["+tile("a")+","+tile("b")+"]"));
  Limits limits;
  limits.inFlightRequests=1;
  int polls=0;
  bool aReady=false;
  auto assets=[&](const std::string &u,AssetKind){
    ++polls;
    if (u=="a" && !aReady) return AssetResult::makePending();
    return AssetResult::makeReady(cloud());
  };
  Tileset set(root,"set",assets,{},limits);
  std::array views{View{}};
  for (int i=0;i<3;++i) {
    CHECK(set.tick(views).pending);
    CHECK(polls==i+1);
  }
  aReady=true;
  std::weak_ptr<Scene> weak;
  {
    auto selection=settle(set);
    REQUIRE(selection.contents.size()==2);
    weak=selection.contents[0]->scene;
  }
  CHECK_FALSE(weak.expired());
  CHECK(set.tick({}).contents.empty());
  CHECK(weak.expired());
}

TEST_CASE("tiles: properties that real exporters leave out or empty") {
  auto assets=[](const std::string &,AssetKind){return AssetResult::makeReady(cloud());};
  // No tileset or tile error, null content and transform, and a content bound with extensions alone.
  const auto child=R"({"boundingVolume":{"sphere":[0,0,0,2]},"transform":null,
    "content":{"uri":"a","boundingVolume":{"extensions":{}}}})";
  Tileset set(bytes(R"({"asset":{"version":"1.0"},"extensionsRequired":["3DTILES_content_gltf"],"root":{
    "boundingVolume":{"sphere":[0,0,0,2]},"content":null,"children":[)"+std::string(child)+"]}}"),"set",assets,{});
  const auto selected=settle(set);
  CHECK(selected.errors.empty());
  CHECK(urls(selected)==std::vector<std::string>{"a"});

  // A tile without an error takes its parent's, and the root the tileset's.
  const std::string inherited="{"+std::string(bound)+R"(,"content":{"uri":"p"},"children":[{)"+bound+
      R"(,"content":{"uri":"q"},"children":[)"+tile("r")+"]}]}";
  Tileset errors(document(inherited),"set",assets,{});
  View v;
  v.eye={0,0,102};
  v.verticalFov=std::numbers::pi/2;
  v.heightPixels=1000; // 100 m of error at 100 m is 500 pixels
  CHECK(urls(settle(errors,v,499))==std::vector<std::string>{"r"});
  CHECK(urls(settle(errors,v,501))==std::vector<std::string>{"p"});
}

TEST_CASE("tiles: feature IDs leave the metadata value budget to properties") {
  detail::MetadataBudget budget{1,1000};
  budget.chargeIds(200);
  CHECK(budget.values==1);
  CHECK(budget.bytes==200);
  CHECK_THROWS(budget.chargeIds(51));

  Bytes bin;
  for (int i=0;i<8;++i) floats(bin,{0,0,0});
  bin.insert(bin.end(),8,0);
  Limits l;
  l.metadataValues=4;
  const auto parts=detail::readContainer(container("pnts",R"({"POINTS_LENGTH":8,"BATCH_LENGTH":1,
    "POSITION":{"byteOffset":0},"BATCH_ID":{"byteOffset":96,"componentType":"UNSIGNED_BYTE"}})",bin),l);
  CHECK(parts.at(0).batchIds.size()==8);
}

TEST_CASE("tiles: gltfUpAxis turns models and leaves points alone") {
  auto model=[](const auto &,const auto &){return std::make_shared<Scene>();};
  const auto glb=file(fs::path(X3D_IMPORT_FIXTURES)/"twobox.glb");
  const auto axes=[&](std::string axis) {
    const std::string asset="{\"asset\":{\"version\":\"1.0\""+axis+"},\"root\":";
    Tileset set(bytes(asset+tile("",0,",\"contents\":[{\"uri\":\"m.glb\"},{\"uri\":\"p.pnts\"}]")+"}"),"set",
                [&](const std::string &u,AssetKind){return AssetResult::makeReady(u=="m.glb"?glb:cloud());},model);
    const auto selected=settle(set);
    REQUIRE(selected.contents.size()==2);
    CHECK(selected.contents[1]->placements[0][0]==1);
    CHECK(selected.contents[1]->placements[0][5]==1);
    return selected.contents[0]->placements[0];
  };
  // The images of the model's x, y and z axes are the matrix columns.
  CHECK(axes("")==Matrix{1,0,0,0, 0,0,1,0, 0,-1,0,0, 0,0,0,1});
  CHECK(axes(R"(,"gltfUpAxis":"Y")")==axes(""));
  CHECK(axes(R"(,"gltfUpAxis":"z")")==identity);
  CHECK(axes(R"(,"gltfUpAxis":"X")")==Matrix{0,0,1,0, 0,1,0,0, -1,0,0,0, 0,0,0,1});
}

TEST_CASE("tiles: content that left the view is kept, and yields to content in view") {
  // Two tiles 1 km apart, seen one at a time.
  const auto at=[](std::string uri,int x) {
    return R"({"boundingVolume":{"sphere":[)"+std::to_string(x)+R"(,0,0,2]},"viewerRequestVolume":{"sphere":[)"+
        std::to_string(x)+R"(,0,0,9]},"geometricError":0,"content":{"uri":")"+uri+"\"}}";
  };
  const auto root=document(R"({"boundingVolume":{"sphere":[0,0,0,9999]},"geometricError":0,"children":[)"+
                           at("a",0)+","+at("b",1000)+"]}");
  std::map<std::string,int> fetched;
  auto assets=[&](const std::string &u,AssetKind){++fetched[u]; return AssetResult::makeReady(cloud());};
  View near, far;
  far.eye={1000,0,0};
  Tileset set(root,"set",assets,{});
  for (int i=0;i<3;++i) {
    CHECK(urls(settle(set,near))==std::vector<std::string>{"a"});
    CHECK(urls(settle(set,far))==std::vector<std::string>{"b"});
  }
  CHECK(fetched["a"]==1);
  CHECK(fetched["b"]==1);
  set.tick({});
  settle(set,near);
  CHECK(fetched["a"]==2);

  // With room for one tile only, each view still gets its content.
  std::size_t one=0;
  for (Limits l;;l.residentBytes=one) {
    one+=100;
    l.residentBytes=one;
    try {
      Tileset tight(root,"set",assets,{},l);
      if (!settle(tight,near).errors.empty()) continue;
      for (int i=0;i<3;++i) {
        CHECK(urls(settle(tight,far))==std::vector<std::string>{"b"});
        CHECK(urls(settle(tight,near))==std::vector<std::string>{"a"});
      }
      break;
    } catch (const std::runtime_error &) { REQUIRE(one<100000); }
  }
}

TEST_CASE("tiles: a tile without content refines by its error unless it replaces content") {
  auto assets=[](const std::string &,AssetKind){return AssetResult::makeReady(cloud());};
  View v;
  v.eye={0,0,102};
  v.verticalFov=std::numbers::pi/2;
  v.heightPixels=1000; // 4 m of error at 100 m is 20 pixels
  const auto group=tile("",4,",\"children\":["+tile("leaf")+"]");
  Tileset plain(document(group),"set",assets,{});
  CHECK(settle(plain,v,21).contents.empty());
  CHECK(urls(settle(plain,v,19))==std::vector<std::string>{"leaf"});
  const auto under=[&](std::string refine) {
    Tileset set(document(tile("parent",99,",\"refine\":\""+refine+"\",\"children\":["+group+"]")),"set",assets,{});
    return urls(settle(set,v,21));
  };
  CHECK(under("ADD")==std::vector<std::string>{"parent"});
  CHECK(under("REPLACE")==std::vector<std::string>{"leaf"});
}

TEST_CASE("tiles: moving away shows loaded children until the REPLACE parent arrives") {
  bool parent=false;
  auto root=document(tile("parent",4,",\"children\":["+tile("c")+","+tile("d")+"]"));
  Tileset set(root,"root",[&](const std::string &u,AssetKind){
    return u=="parent" && !parent ? AssetResult::makePending() : AssetResult::makeReady(cloud());
  },{});
  std::array views{View{{0,0,3},std::numbers::pi/2,1000,{}}};
  Selection s;
  for (int i=0;i<4;++i) s=set.tick(views,20);
  CHECK(urls(s)==std::vector<std::string>{"c","d"});
  views[0].eye={0,0,5000};
  for (int i=0;i<4;++i) {
    s=set.tick(views,20);
    CHECK(s.pending);
    CHECK(urls(s)==std::vector<std::string>{"c","d"});
  }
  parent=true;
  CHECK(urls(settle(set,views[0],20))==std::vector<std::string>{"parent"});
}

TEST_CASE("tiles: a view larger than the budget settles without fetching in circles") {
  std::string many;
  for (int i=0;i<40;++i) many+=std::string(i?",":"")+tile("t"+std::to_string(i)+".glb");
  auto glb=file(fs::path(X3D_IMPORT_FIXTURES)/"twobox.glb");
  const auto root=document(tile("",0,",\"children\":["+many+"]"));
  // Embedded models also hold a data URI while they load.
  const auto b3dm=container("b3dm",R"({"BATCH_LENGTH":0})",{},glb);
  Limits l;
  l.residentBytes=60000+10*b3dm.size();
  int fetched=0;
  Tileset set(root,"set",[&](const std::string &,AssetKind){++fetched; return AssetResult::makeReady(b3dm);},
              [](const auto &,const auto &){return std::make_shared<Scene>();},l);
  const auto selected=settle(set);
  CHECK_FALSE(selected.contents.empty());
  CHECK_FALSE(selected.errors.empty());
  CHECK(selected.contents.size()+selected.errors.size()==40);
  CHECK(fetched<=80);
  const auto before=fetched;
  settle(set);
  CHECK(fetched==before);
}

TEST_CASE("tiles: a tick from a resolver callback is refused and the outer tick completes") {
  auto root=document(tile("",0,",\"children\":["+tile("a")+","+tile("b")+"]"));
  Tileset *self=nullptr;
  int refused=0;
  bool escape=false;
  auto assets=[&](const std::string &,AssetKind){
    if (escape) self->tick({});
    // No views: a tick that ran would release the tile being fetched.
    try { self->tick({}); } catch (const std::logic_error &) { ++refused; }
    return AssetResult::makeReady(cloud());
  };
  Tileset set(root,"set",assets,{});
  self=&set;
  std::array views{View{}};
  CHECK(settle(set).contents.size()==2);
  CHECK(refused==2);
  // The refusal ends the outer tick when the callback lets it out, and the
  // tileset works again afterwards.
  CHECK(set.tick({}).contents.empty());
  escape=true;
  CHECK_THROWS_AS(set.tick(views),std::logic_error);
  escape=false;
  CHECK(settle(set).contents.size()==2);
}

TEST_CASE("tiles: external group provenance, origin rotation, and bounded recursion") {
  auto child=document(tile("",0,R"(,"transform":[1,0,0,0,0,1,0,0,0,0,1,0,0.25,2,3,1],"contents":[{"uri":"p","group":0}])"),
                      "\"groups\":[{}],");
  auto root=document(tile("nested/manifest",0,R"(,"transform":[1,0,0,0,0,1,0,0,0,0,1,0,6378137,0,0,1])"));
  x3d::runtime::geo::OriginFrame origin;
  origin.origin={6378137,0,0};
  origin.rotateYUp=true;
  origin.basis=x3d::runtime::geo::localBasis(0,0);
  auto assets=[&](const std::string &u,AssetKind){
    return AssetResult::makeReady(u.ends_with("manifest")?child:cloud());
  };
  Tileset set(root,"geo/top",assets,{}, {},origin);
  auto result=settle(set);
  REQUIRE(result.contents.size()==1);
  auto &c=*result.contents[0];
  CHECK(c.tilesetUri=="geo/nested/manifest");
  CHECK(c.uri=="geo/nested/p");
  CHECK(c.group==0);
  CHECK(c.placements[0][12]==8);     // east = ECEF Y + RTC Y
  CHECK(c.placements[0][13]==5.25);  // up = ECEF X + RTC X - origin
  CHECK(c.placements[0][14]==-10);   // south = -ECEF Z
  Limits limited;
  limited.tiles=1;
  Tileset capped(root,"geo/top",assets,{},limited,origin);
  CHECK_FALSE(settle(capped).errors.empty());
  limited.tiles=100;
  limited.depth=1;
  Tileset shallow(root,"geo/top",assets,{},limited,origin);
  CHECK_FALSE(settle(shallow).errors.empty());
}

TEST_CASE("tiles: the most demanding visible eye selects detail") {
  auto root=document(tile("parent",4,",\"children\":["+tile("child")+"]"));
  Tileset set(root,"root",[](const auto &,auto){return AssetResult::makeReady(cloud());},{});
  std::array views{View{{0,0,103},std::numbers::pi/2,1000,{}},
                   View{{0,0,101},std::numbers::pi/2,1000,{}}};
  Selection s;
  for (int i=0;i<4;++i) s=set.tick(views,20);
  CHECK(urls(s)==std::vector<std::string>{"child"});
  views[1].heightPixels=500;
  for (int i=0;i<4;++i) s=set.tick(views,20);
  CHECK(urls(s)==std::vector<std::string>{"parent"});
}

detail::Bound testBound(const std::string &volume, const Matrix &transform=identity,
                        const x3d::runtime::geo::OriginFrame &origin={}) {
  Limits limits;
  auto remaining=limits.tiles;
  auto doc=detail::readJson(document(R"({"geometricError":0,"boundingVolume":)"+volume+"}"),limits);
  return detail::readTree(*doc,limits,0,remaining,transform,origin).bound;
}

TEST_CASE("tiles: distance to sheared box faces, edges and collapsed axes") {
  const auto skew=testBound(R"({"box":[0,0,0,1,0,0,1,1,0,0,0,1]})");
  CHECK(skew.distance({0.5,0.75,0})==0);
  CHECK(skew.distance({2,0,0})==doctest::Approx(std::sqrt(0.5))); // projects to (1.5,0.5,0)
  CHECK(skew.distance({2,0,2})==doctest::Approx(std::sqrt(1.5)));
  CHECK(skew.distance({4,2,3})==doctest::Approx(3));
  const auto sheet=testBound(R"({"box":[0,0,0,1,1,0,0,0,1,0,0,0]})");
  CHECK(sheet.distance({1,0,0})==doctest::Approx(std::sqrt(0.5)));
  // All generators are nonzero but coplanar. Their sum spans a hexagon.
  const auto hexagon=testBound(R"({"box":[0,0,0,1,0,0,0,1,0,1,1,0]})");
  CHECK(hexagon.distance({1.5,1,0})==0);
  CHECK(hexagon.distance({2,-2,0})==doctest::Approx(std::sqrt(2.)));
  const auto line=testBound(R"({"box":[0,0,0,1,1,0,2,2,0,0,0,0]})");
  CHECK(line.distance({2,-2,0})==doctest::Approx(std::sqrt(8.)));
  CHECK(line.distance({4,4,0})==doctest::Approx(std::sqrt(2.)));
  CHECK(testBound(R"({"box":[1,2,3,0,0,0,0,0,0,0,0,0]})").distance({1,5,7})==5);
}

TEST_CASE("tiles: affine sphere distance follows the ellipsoid normal") {
  const auto ball=R"({"sphere":[0,0,0,1]})";
  CHECK(testBound(ball).distance({3,4,0})==4);
  Matrix m{3,0,0,0, 0,2,0,0, 0,0,1,0, 10,0,0,1};
  const auto oval=testBound(ball,m);
  CHECK(oval.distance({10,0,2})==doctest::Approx(1));
  CHECK(oval.distance({11,1,0})==0);
  // (1.8,1.6,0) is on the surface relative to the centre, with normal (1,2,0).
  CHECK(oval.distance({12.8,3.6,0})==doctest::Approx(std::sqrt(5.)).epsilon(1e-12));
  m[10]=0;
  const auto disk=testBound(ball,m);
  CHECK(disk.distance({11,1,2})==doctest::Approx(2));
  CHECK(disk.distance({12.8,3.6,2})==doctest::Approx(3));
  // Shear sends (1,0,0) to itself and its normal to (1,-1,0).
  m={1,0,0,0, 1,1,0,0, 0,0,1,0, 0,0,0,1};
  const auto shear=testBound(ball,m);
  CHECK(shear.distance({2,-1,0})==doctest::Approx(std::sqrt(2.)).epsilon(1e-12));
  CHECK(shear.distance({1,0,0})==0);
  // The face of the sheared cube has the same normal here. Squaring the
  // unscaled half axes would overflow or underflow at these scales.
  for (double scale : {1e-180,1e180}) {
    auto transform=m;
    for (int i : {0,4,5,10}) transform[i]*=scale;
    for (const auto *volume : {ball,R"({"box":[0,0,0,1,0,0,0,1,0,0,0,1]})"}) {
      auto shape=testBound(volume,transform);
      CHECK(shape.distance({scale,0,0})==0);
      CHECK(shape.distance({2*scale,-scale,0})/scale==doctest::Approx(std::sqrt(2.)).epsilon(1e-12));
    }
  }
  m[5]=m[10]=0;
  CHECK(testBound(ball,m).distance({0,0,1})==doctest::Approx(1));
  CHECK(testBound(ball,m).distance({2,0,0})==doctest::Approx(2-std::sqrt(2.)));
}

TEST_CASE("tiles: WGS84 solid uses longitude, latitude and height boundaries") {
  namespace geo=x3d::runtime::geo;
  const geo::Ellipsoid earth;
  const double a=earth.a;
  const auto patch=testBound(R"({"region":[0,0,0.5,0.5,0,100]})");
  CHECK(patch.distance({a+50,-30,-40})==doctest::Approx(50));
  CHECK(patch.distance({a+103,-4,-12})==doctest::Approx(13));
  CHECK(patch.distance({a+50,20,-40})==doctest::Approx(40));
  CHECK(patch.distance({a+50,-30,20})==doctest::Approx(30));
  // An almost global interval leaves a narrow gap around longitude zero.
  // The perpendicular foot lies on the eastern meridian, within the height range.
  const auto wrapped=testBound(R"({"region":[1e-9,-0.5,-1e-9,0.5,0,100]})");
  CHECK(wrapped.distance({a+50,-(a+50)*5e-10,0})==
        doctest::Approx((a+50)*std::sin(5e-10)).epsilon(1e-12));
  geo::OriginFrame origin;
  REQUIRE(geo::builtinProjection().geodeticToGeocentric(earth,0.3,0.2,0,origin.origin));
  origin.rotateYUp=true;
  origin.basis=geo::localBasis(0.3,0.2);
  const auto local=testBound(R"({"region":[0,0,0.5,0.5,0,100]})",identity,origin);
  CHECK(local.distance({0,0,0})==0);
  CHECK(local.distance({0,50,0})==0);
  CHECK(local.distance({0,-25,0})==doctest::Approx(25).epsilon(1e-9));
  CHECK(local.distance({0,145,0})==doctest::Approx(45).epsilon(1e-9));

  const auto shell=testBound(R"({"region":[-3.141592653589793,-1.5707963267948966,
                                          3.141592653589793,1.5707963267948966,0,100]})");
  CHECK(shell.distance({0,0,0})==doctest::Approx(earth.b()).epsilon(1e-12));
  CHECK(shell.distance({0,0,earth.b()+120})==doctest::Approx(20));
  // The normals at +/-45 degrees meet on the equator inside the evolute.
  const double n=a/std::sqrt(1-earth.e2()/2);
  CHECK(shell.distance({earth.e2()*n/std::sqrt(2.),0,0})==
        doctest::Approx(n*(1-earth.e2())).epsilon(1e-12));
}

TEST_CASE("tiles: exact viewer request volumes exclude eyes inside former enclosures") {
  auto check=[](std::string volume, detail::SFVec3d outside, detail::SFVec3d boundary,
                std::string transform="") {
    unsigned calls=0;
    auto assets=[&](const auto &,auto) { ++calls; return AssetResult::makeReady(cloud()); };
    Tileset set(document(tile("leaf",0,R"(,"viewerRequestVolume":)"+volume+transform)),"root",assets,{});
    View view;
    view.eye=outside;
    CHECK(settle(set,view).contents.empty());
    CHECK(calls==0);
    view.eye=boundary;
    CHECK(urls(settle(set,view))==std::vector<std::string>{"leaf"});
  };
  check(R"({"box":[0,0,0,1,0,0,1,1,0,0,0,1]})",{2,0,0},{1,0,0});
  check(R"({"box":[0,0,0,1,1,0,0,0,1,0,0,0]})",{1,0,0},{0.5,0.5,0});
  check(R"({"sphere":[0,0,0,1]})",{0,2,0},{0,1,0},
        R"(,"transform":[4,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1])");
  check(R"({"region":[-0.2,-0.2,0.2,0.2,0,100]})",{6378136,0,0},{6378137,0,0});
}

TEST_CASE("tiles: transformed radius and geometric error set the refinement threshold") {
  auto assets=[](const auto &,auto){return AssetResult::makeReady(cloud());};
  auto root=document(tile("parent",1,R"(,"transform":[4,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1],"children":[)"+
                          tile("child")+"]"));
  Tileset set(root,"root",assets,{});
  View v{{0,0,102},std::numbers::pi/2,1000,{}};
  CHECK(urls(settle(set,v,20))==std::vector<std::string>{"parent"}); // D=100, f=500, error=4
  v.eye.z=101;
  CHECK(urls(settle(set,v,20))==std::vector<std::string>{"child"});

  // Unit shear has maximum stretch (1+sqrt(5))/2. At D=50 this gives
  // 16.18 pixels, below 17 even though the matrix row bound gave 17.32.
  Tileset skew(document(tile("parent",1,R"(,"transform":[1,0,0,0,1,1,0,0,0,0,1,0,0,0,0,1],"children":[)"+
                             tile("child")+"]")),"root",assets,{});
  v.eye.z=52;
  CHECK(urls(settle(skew,v,17))==std::vector<std::string>{"parent"});
  CHECK(urls(settle(skew,v,16))==std::vector<std::string>{"child"});
}

TEST_CASE("tiles: exact refinement distance inside box and region enclosures") {
  auto check=[](const std::string &volume, detail::SFVec3d eye, double threshold) {
    auto root=document(R"({"geometricError":1,"boundingVolume":)"+volume+
                       R"(,"content":{"uri":"parent"},"children":[)"+tile("child")+"]}");
    Tileset set(root,"root",[](const auto &,auto){return AssetResult::makeReady(cloud());},{});
    View v{eye,std::numbers::pi/2,1000,{}};
    // At equality the parent covers the view. One pixel below, refine.
    CHECK(urls(settle(set,v,threshold))==std::vector<std::string>{"parent"});
    CHECK(urls(settle(set,v,threshold-1))==std::vector<std::string>{"child"});
  };
  // The closest points are on the sloped box faces and at (a,0,0)
  // on the lower height surface at the equator.
  check(R"({"box":[0,0,0,100,0,0,60,80,0,0,0,1]})",{140,-30,0},10);
  check(R"({"region":[-0.2,-0.2,0.2,0.2,0,100]})",{6378137-50,0,0},10);
  check(R"({"box":[0,0,0,50,0,0,40,30,0,0,0,1]})",{65,-20,0},20);
  check(R"({"region":[-0.2,-0.2,0.2,0.2,0,100]})",{6378137-25,0,0},20);
}

TEST_CASE("tiles: exact request membership on a tilted line after a singular transform") {
  // Both unit volumes collapse onto (1,2,3). The second eye is displaced
  // perpendicular to that line, well within either former enclosure.
  for (const auto *volume : {R"({"sphere":[0,0,0,1]})", R"({"box":[0,0,0,1,0,0,0,1,0,0,0,1]})"}) {
    CAPTURE(volume);
    auto json = document(tile("line",0,std::string(
        R"(,"transform":[1,2,3,0,2,4,6,0,0,0,0,0,0,0,0,1],"viewerRequestVolume":)")+volume));
    Limits limits;
    auto left = limits.tiles;
    auto doc = detail::readJson(json,limits);
    auto root = detail::readTree(*doc,limits,0,left,identity,{});
    REQUIRE(root.requestVolume);
    View on, off;
    on.eye = {0.25,0.5,0.75};
    off.eye = {0.5,0.375,0.75};
    CHECK(root.requestVolume->distance(on.eye) == 0);
    CHECK(root.requestVolume->distance(off.eye) == doctest::Approx(std::sqrt(5.)/8));
    int requests = 0;
    Tileset set(json,"root",[&](const auto &,auto) {
      ++requests;
      return AssetResult::makeReady(cloud());
    },{});
    CHECK(settle(set,off).contents.empty());
    CHECK(requests == 0);
    CHECK(urls(settle(set,on)) == std::vector<std::string>{"line"});
    CHECK(requests == 1);
  }
}

TEST_CASE("tiles: clip planes use the directional extent of ellipsoids and regions") {
  const auto clip=x3d::runtime::Mat4::identity();
  Matrix m{5,0,0,0, 0,1,0,0, 0,0,1,0, 0,3,0,1};
  CHECK_FALSE(testBound(R"({"sphere":[0,0,0,1]})",m).visible(clip));
  m[13]=2;
  CHECK(testBound(R"({"sphere":[0,0,0,1]})",m).visible(clip));
  // The oblique plane x+y >= 9,100,000 misses the entire equatorial arc.
  auto plane=x3d::runtime::Mat4{};
  plane.m[0]=plane.m[4]=1;
  plane.m[12]=-9100000;
  plane.m[15]=1;
  const auto arc=testBound(R"({"region":[0,0,1.5707963267948966,0,0,0]})");
  CHECK_FALSE(arc.visible(plane));
  plane.m[12]=-9000000;
  CHECK(arc.visible(plane));
}

TEST_CASE("tiles: a geographic region crosses the antimeridian independently of tile translation") {
  auto json=document(R"({"geometricError":0,"boundingVolume":{"region":[3.13,-0.01,-3.13,0.01,0,100]},
      "transform":[1,0,0,0,0,1,0,0,0,0,1,0,10000000000,0,0,1]})");
  Limits limits;
  auto remaining=limits.tiles;
  auto parsed=detail::readJson(json,limits);
  auto root=detail::readTree(*parsed,limits,0,remaining,identity,{});
  CHECK(root.bound.distance({-6378187,0,0})==0);
  CHECK(root.bound.distance({6378187,0,0})>12700000);
  auto rotated=detail::readJson(document(R"({"geometricError":0,
      "boundingVolume":{"box":[0,0,0,4,4,0,-1,1,0,0,0,1]}})"),limits);
  auto box=detail::readTree(*rotated,limits,0,remaining,identity,{});
  CHECK(box.bound.distance({4,4,0})==doctest::Approx(0));
  CHECK(box.bound.distance({4,-4,0})==doctest::Approx(3*std::sqrt(2.)));
}

TEST_CASE("tiles: pending embedded models resume inside a composite without decoding earlier parts again") {
  const auto glb=file(fs::path(X3D_IMPORT_FIXTURES)/"twobox.glb");
  const auto payload=container("b3dm",R"({"BATCH_LENGTH":0})",{},glb);
  int requests=0, models=0;
  auto asset=[&](const auto &,auto) { ++requests; return AssetResult::makeReady(composite(payload,payload)); };
  auto model=[&](const std::vector<std::string> &,const std::string &) {
    if (++models==2) throw x3d::runtime::InlinePendingError("embedded");
    return std::make_shared<Scene>();
  };
  Tileset set(document(tile("parts")),"tileset",asset,model);
  std::array views{View{}};
  for (int i=0;i<3;++i) {
    auto pending=set.tick(views);
    CHECK(pending.contents.empty());
    CHECK(pending.pending);
  }
  auto s=set.tick(views);
  CHECK_FALSE(s.pending);
  CHECK(s.contents.size()==2);
  CHECK(models==3);
  CHECK(requests==1);
}
} // namespace

namespace xn = x3d::nodes;
template<class T>
std::shared_ptr<T> member(const x3d::core::SFNode &parent,std::string_view name) {
  auto set=std::dynamic_pointer_cast<xn::MetadataSet>(parent);
  REQUIRE(set);
  for (const auto &node:set->getValue()) {
    auto meta=std::dynamic_pointer_cast<xn::X3DMetadataObject>(node);
    if (meta && meta->getName()==name) {
      auto typed=std::dynamic_pointer_cast<T>(node);
      REQUIRE(typed);
      return typed;
    }
  }
  FAIL("missing metadata " << name);
  return {};
}

Bytes implicitDocument() {
  return document(R"({"boundingVolume":{"box":[0,0,0,4,0,0,0,4,0,0,0,2]},
    "refine":"ADD","geometricError":8,"contents":[{"uri":"a/{level}.{x}.{y}"},{"uri":"b/{level}.{x}.{y}"}],
    "implicitTiling":{"subdivisionScheme":"QUADTREE","subtreeLevels":2,"availableLevels":3,
    "subtrees":{"uri":"trees/{level}.{x}.{y}.json"}}})");
}
TEST_CASE("tiles: JSON subtree, relative external buffer, multiple contents and child subtree") {
  auto root=bytes(R"({"buffers":[{"byteLength":5,"uri":"availability.bin"}],"bufferViews":[
    {"buffer":0,"byteLength":1},{"buffer":0,"byteOffset":1,"byteLength":1},
    {"buffer":0,"byteOffset":2,"byteLength":1},{"buffer":0,"byteOffset":3,"byteLength":2}],
    "tileAvailability":{"bitstream":0,"availableCount":3},"contentAvailability":[
    {"bitstream":1},{"bitstream":2}],"childSubtreeAvailability":{"bitstream":3,"availableCount":1}})");
  bool pending=true;
  std::map<std::string,int> calls;
  auto resolver=[&](const std::string &url,AssetKind) {
    ++calls[url];
    if (url=="s/trees/0.0.0.json") return AssetResult::makeReady(root);
    if (url=="s/trees/availability.bin") {
      if (pending) { pending=false; return AssetResult::makePending(); }
      return AssetResult::makeReady(Bytes{0x13,3,0x10,0,0x20});
    }
    if (url=="s/trees/2.3.2.json")
      return AssetResult::makeReady(bytes(R"({"tileAvailability":{"constant":1},"contentAvailability":[
        {"constant":1},{"constant":0}],"childSubtreeAvailability":{"constant":0}})"));
    return AssetResult::makeReady(cloud());
  };
  Limits l;
  l.requestsPerTick=1;
  Tileset set(implicitDocument(),"s/tileset.json",resolver,{},l);
  auto result=settle(set,{},0);
  REQUIRE(result.errors.empty());
  CHECK(urls(result)==std::vector<std::string>{"s/a/0.0.0","s/a/1.0.0","s/a/2.3.2","s/b/1.1.1"});
  CHECK(calls["s/trees/availability.bin"]==2);
  CHECK(calls["s/trees/0.0.0.json"]==1);
  CHECK(calls["s/trees/2.3.2.json"]==1);
  CHECK(set.tick({}).contents.empty());
  CHECK(urls(settle(set,View{{0,0,100000},1,10,{}},16))==std::vector<std::string>{"s/a/0.0.0"});
  CHECK(calls["s/trees/0.0.0.json"]==2);
}

TEST_CASE("tiles: REPLACE retains the parent while a child subtree is pending") {
  auto root=document(R"({"boundingVolume":{"box":[0,0,0,4,0,0,0,4,0,0,0,2]},"geometricError":8,
    "refine":"REPLACE","content":{"uri":"m/{level}.{x}.{y}"},"implicitTiling":{
    "subdivisionScheme":"QUADTREE","subtreeLevels":1,"availableLevels":2,"subtrees":{"uri":"s/{level}.{x}.{y}"}}})");
  const auto coarse=bytes(R"({"buffers":[{"uri":"data:;base64,BA==","byteLength":1}],
    "bufferViews":[{"buffer":0,"byteLength":1}],"tileAvailability":{"constant":1},
    "contentAvailability":[{"constant":1}],"childSubtreeAvailability":{"bitstream":0}})");
  const auto fine=bytes(R"({"tileAvailability":{"constant":1},"contentAvailability":[{"constant":1}],
    "childSubtreeAvailability":{"constant":0}})");
  bool waiting=true;
  auto assets=[&](const std::string &url,AssetKind) {
    if (url=="s/0.0.0") return AssetResult::makeReady(coarse);
    if (url=="s/1.0.1") return waiting ? AssetResult::makePending() : AssetResult::makeReady(fine);
    return AssetResult::makeReady(cloud());
  };
  Tileset set(root,"set",assets,{});
  CHECK(urls(settle(set,View{{0,0,100000},1,10,{}},16))==std::vector<std::string>{"m/0.0.0"});
  const std::array views{View{}};
  auto pending=set.tick(views,0);
  CHECK(pending.pending);
  CHECK(urls(pending)==std::vector<std::string>{"m/0.0.0"});
  waiting=false;
  auto selected=settle(set,views[0],0);
  REQUIRE(selected.errors.empty());
  CHECK(urls(selected)==std::vector<std::string>{"m/1.0.1"});
}

TEST_CASE("tiles: implicit subdivision splits antimeridian regions and octree heights") {
  detail::Implicit spec{};
  spec.region={{3.,-.2,-3.,.2,10.,110.}};
  for (bool octree:{false,true}) {
    spec.branches=octree ? 8 : 4;
    auto derived=detail::implicitBound(spec,{1,1,0,octree ? 1u : 0u},{});
    auto explicitRegion=document("{\"geometricError\":0,\"boundingVolume\":{\"region\":["
        "3.141592653589793,-0.2,-3,0,"+std::string(octree ? "60" : "10")+",110]}}");
    Limits l;
    auto doc=detail::readJson(explicitRegion,l);
    auto left=l.tiles;
    auto expected=detail::readTree(*doc,l,0,left,identity,{}).bound;
    const auto &limits = std::get<detail::Region>(derived.shape).limits;
    CHECK(limits==std::get<detail::Region>(expected.shape).limits);
    CHECK(derived.distance({-6378187,0,0})==doctest::Approx(octree ? 10 : 0));
  }
}

TEST_CASE("tiles: ranked subtree metadata with an external schema and an inline buffer") {
  auto manifest=implicitDocument();
  std::string text(manifest.begin(),manifest.end());
  text.insert(1,R"("schemaUri":"classes/schema.json",)");
  const auto subtree=bytes(R"({"buffers":[{"uri":"data:application/octet-stream;base64,EwP/CA==","byteLength":4}],
    "bufferViews":[{"buffer":0,"byteLength":1},{"buffer":0,"byteOffset":1,"byteLength":3}],
    "tileAvailability":{"bitstream":0},"contentAvailability":[{"bitstream":0},{"constant":0}],
    "childSubtreeAvailability":{"constant":0},"tileMetadata":0,"contentMetadata":[0,null],
    "propertyTables":[{"class":"Reading","count":3,"properties":{"height":{"values":1}}}]})");
  const auto schema=bytes(R"({"classes":{"Reading":{"properties":{"height":{
    "type":"SCALAR","componentType":"UINT8","scale":2,"offset":1,"noData":255,"default":-3}}}}})");
  unsigned schemas=0;
  Tileset set(bytes(text),"s/set.json",[&](const std::string &url,AssetKind) {
    if (url=="s/trees/0.0.0.json") return AssetResult::makeReady(subtree);
    if (url=="s/classes/schema.json")
      return ++schemas==1 ? AssetResult::makePending() : AssetResult::makeReady(schema);
    return AssetResult::makeReady(cloud());
  },{});
  auto result=settle(set,{},0);
  REQUIRE_MESSAGE(result.errors.empty(),(result.errors.empty() ? "" : result.errors.front()));
  REQUIRE(result.contents.size()==3);
  for (const auto &c:result.contents) {
    auto shape=std::dynamic_pointer_cast<xn::Shape>(c->scene->rootNodes.at(0));
    for (auto scope:{"tile","content"}) {
      auto row=member<xn::MetadataSet>(shape->getMetadata(),scope);
      CHECK(row->getReference()=="Reading");
      if (c->uri=="s/a/1.0.0") CHECK(member<xn::MetadataInteger>(row,"height")->getValue()[0]==-3);
      else CHECK(member<xn::MetadataDouble>(row,"height")->getValue()[0]==(c->uri=="s/a/0.0.0" ? 7 : 17));
    }
  }
  CHECK(schemas==2);
}

TEST_CASE("tiles: wide schemas keep first-member lookup and absent cells spend the metadata budget") {
  std::string definitions;
  for (int i=0;i<40;++i)
    definitions+="\"p"+std::to_string(i)+"\":{\"default\":"+std::to_string(i)+"},";
  definitions+="\"p7\":{\"default\":-1}"; // repeats a name
  Tileset set(document(tile("p",0,",\"metadata\":{\"class\":\"c\",\"properties\":{\"p3\":99}}"),
              "\"schema\":{\"classes\":{\"c\":{\"properties\":{"+definitions+"}}}},"),
              "set",[](auto &,auto){return AssetResult::makeReady(cloud());},{});
  const auto selected=settle(set);
  REQUIRE(selected.contents.size()==1);
  auto shape=std::dynamic_pointer_cast<xn::Shape>(selected.contents[0]->scene->rootNodes.front());
  auto row=member<xn::MetadataSet>(shape->getMetadata(),"tile");
  CHECK(row->getValue().size()==41);
  CHECK(member<xn::MetadataInteger>(row,"p3")->getValue().at(0)==99);
  CHECK(member<xn::MetadataInteger>(row,"p7")->getValue().at(0)==7);
  CHECK(member<xn::MetadataInteger>(row,"p39")->getValue().at(0)==39);

  // 64 columns share one buffer whose 1,000 rows all hold the noData value.
  std::string columns, cells;
  for (int i=0;i<64;++i) {
    const auto key=std::string(i?",\"c":"\"c")+std::to_string(i)+"\":";
    columns+=key+R"({"type":"SCALAR","componentType":"UINT8","noData":0})";
    cells+=key+"{}";
  }
  const auto schema=x3d::json::parseComplete("{\"classes\":{\"c\":{\"properties\":{"+columns+"}}}}");
  const auto table=x3d::json::parseComplete("{\"class\":\"c\",\"properties\":{"+cells+"}}");
  const Bytes zeros(1000);
  const auto read=[&](std::size_t budget) {
    detail::MetadataBudget b{budget,1u<<20};
    return detail::structuralRows(*table,*schema,1000,{},[&](auto &,auto &){return std::span(zeros);},b);
  };
  CHECK(read(140000)->getValue().size()==1000);
  CHECK_THROWS_AS(read(100000),std::runtime_error);
}

TEST_CASE("tiles: legacy metadata extension retains named group and entity scopes") {
  auto root=tile("",0,R"(,"extensions":{"3DTILES_metadata":{"class":"Block","properties":{"district":"East"}}},
    "content":{"uri":"p","extensions":{"3DTILES_metadata":{"group":"trees","class":"Survey","properties":{"valid":true}}}})");
  auto doc=document(root,R"("extensionsRequired":["3DTILES_metadata"],"extensions":{"3DTILES_metadata":{
    "tileset":{"class":"Inventory","properties":{"year":2024}},"groups":{"trees":{"class":"Species",
    "properties":{"name":"oak"}}}}},)");
  Tileset set(doc,"set",[](auto &,auto){return AssetResult::makeReady(cloud());},{});
  auto result=settle(set);
  REQUIRE(result.errors.empty());
  REQUIRE(result.contents.size()==1);
  auto shape=std::dynamic_pointer_cast<xn::Shape>(result.contents[0]->scene->rootNodes.at(0));
  auto meta=shape->getMetadata();
  CHECK(member<xn::MetadataInteger>(member<xn::MetadataSet>(meta,"tileset"),"year")->getValue()[0]==2024);
  CHECK(member<xn::MetadataString>(member<xn::MetadataSet>(meta,"group"),"name")->getValue()[0]=="oak");
  CHECK(member<xn::MetadataString>(member<xn::MetadataSet>(meta,"tile"),"district")->getValue()[0]=="East");
  CHECK(member<xn::MetadataBoolean>(member<xn::MetadataSet>(meta,"content"),"valid")->getValue()[0]);
}

TEST_CASE("tiles: invalid subtree counts, bitstream length, availability and templates") {
  Limits l;
  auto spec=std::make_shared<detail::Implicit>();
  spec->branches=4; spec->subtreeLevels=2; spec->levels=3;
  detail::Tile root;
  root.implicit=spec;
  auto expand=[&](std::string_view text) {
    auto bytesIn=bytes(text);
    auto s=detail::readSubtree(bytesIn,l);
    auto left=l.tiles, memory=l.residentBytes;
    return detail::expandSubtree(s,root,l,left,memory,{});
  };
  CHECK_THROWS(expand(R"({"tileAvailability":{"constant":1,"bitstream":0},"childSubtreeAvailability":{"constant":0}})"));
  CHECK_THROWS(expand(R"({"tileAvailability":{"constant":0},"childSubtreeAvailability":{"constant":0}})"));
  CHECK_THROWS(expand(R"({"tileAvailability":{"constant":1,"availableCount":4},"childSubtreeAvailability":{"constant":0}})"));
  CHECK_THROWS(expand(R"({"tileAvailability":{"bitstream":0},"childSubtreeAvailability":{"constant":0}})"));
  CHECK_THROWS(detail::expandUri("{z}",{},4));
  CHECK_THROWS(detail::expandUri("{level",{},8));
  CHECK_THROWS(detail::expandUri(std::string(16383,'a')+"{level}",{32},4));
  spec->subtreeLevels=2;
  auto invalidLength=bytes(R"({"buffers":[{"uri":"data:;base64,AQA=","byteLength":2}],
    "bufferViews":[{"buffer":0,"byteLength":2}],
    "tileAvailability":{"bitstream":0},"childSubtreeAvailability":{"constant":0}})");
  auto bad=detail::readSubtree(invalidLength,l);
  auto remaining=l.tiles, memory=l.residentBytes;
  CHECK_THROWS(detail::expandSubtree(bad,root,l,remaining,memory,{}));
  auto shortHeader=bytes("subt"); shortHeader.resize(24,255); shortHeader[4]=1;
  CHECK_THROWS(detail::readSubtree(shortHeader,l));
  l.tiles=2;
  CHECK_THROWS(expand(R"({"tileAvailability":{"constant":1},"childSubtreeAvailability":{"constant":0}})"));
  spec->subtreeLevels=40;
  CHECK_THROWS(expand(R"({"tileAvailability":{"constant":1},"childSubtreeAvailability":{"constant":0}})"));
}

TEST_CASE("tiles: picked point batch ID resolves typed JSON and binary batch properties") {
  Bytes positions;
  floats(positions,{1,2,3,4,5,6});
  positions.insert(positions.end(),{1,0});
  auto p=container("pnts",R"({"POINTS_LENGTH":2,"BATCH_LENGTH":2,"POSITION":{"byteOffset":0},
    "BATCH_ID":{"byteOffset":24,"componentType":"UNSIGNED_BYTE"}})",positions);
  auto j=bytes(R"({"name":["ash","oak"],"height":{"byteOffset":0,"componentType":"FLOAT","type":"SCALAR"}})");
  auto patch=[&](unsigned offset,std::size_t n) {
    for (unsigned i=0;i<4;++i) p[offset+i]=static_cast<std::uint8_t>(n>>(8*i));
  };
  patch(20,j.size()); patch(24,8); append(p,j); floats(p,{1.25,7.5}); patch(8,p.size());
  Tileset set(document(tile("p")),"tileset.json",[&](const auto &,auto){return AssetResult::makeReady(p);},{});
  auto result=settle(set);
  REQUIRE(result.errors.empty());
  REQUIRE(result.contents.size()==1);
  auto shape=std::dynamic_pointer_cast<xn::Shape>(result.contents[0]->scene->rootNodes.front());
  REQUIRE(shape);
  auto batch=member<xn::MetadataSet>(shape->getMetadata(),"batch");
  auto table=member<xn::MetadataSet>(batch,"propertyTable");
  auto id=member<xn::MetadataInteger>(batch,"featureIds")->getValue().at(0);
  REQUIRE(id==1);
  auto row=featureProperties(*table,id);
  CHECK(member<xn::MetadataString>(row,"name")->getValue().at(0)=="oak");
  CHECK(member<xn::MetadataDouble>(row,"height")->getValue().at(0)==7.5);
  CHECK_FALSE(featureProperties(*table,2));
  CHECK(row->getValue().size()==2);
  // A stray JSON column whose length is not BATCH_LENGTH is dropped; the rest of the row stays.
  {
    auto q=container("pnts",R"({"POINTS_LENGTH":2,"BATCH_LENGTH":2,"POSITION":{"byteOffset":0},
      "BATCH_ID":{"byteOffset":24,"componentType":"UNSIGNED_BYTE"}})",positions);
    auto k=bytes(R"({"name":["ash","oak"],"code":[7]})");
    for (unsigned i=0;i<4;++i) q[20+i]=static_cast<std::uint8_t>(k.size()>>(8*i));
    append(q,k);
    for (unsigned i=0;i<4;++i) q[8+i]=static_cast<std::uint8_t>(q.size()>>(8*i));
    Tileset stray(document(tile("p")),"tileset.json",[&](const auto &,auto){return AssetResult::makeReady(q);},{});
    auto loaded=settle(stray);
    REQUIRE(loaded.errors.empty());
    auto s=std::dynamic_pointer_cast<xn::Shape>(loaded.contents.at(0)->scene->rootNodes.front());
    REQUIRE(s);
    auto t=member<xn::MetadataSet>(member<xn::MetadataSet>(s->getMetadata(),"batch"),"propertyTable");
    auto r=featureProperties(*t,1);
    CHECK(member<xn::MetadataString>(r,"name")->getValue().at(0)=="oak");
    CHECK(r->getValue().size()==1);
  }
  Limits l;
  l.metadataValues=1;
  CHECK_THROWS(detail::readContainer(p,l));
}

TEST_CASE("tiles: batch rows inherit class instances in declared parent order") {
  const auto hierarchy=R"({"extensions":{"3DTILES_batch_table_hierarchy":{
    "instancesLength":5,"classIds":{"byteOffset":0,"componentType":"UNSIGNED_BYTE"},
    "parentIds":{"byteOffset":5,"componentType":"UNSIGNED_BYTE"},"parentCounts":[2,1,1,0,0],
    "classes":[{"name":"Door","length":2,"instances":{"width":[30,40]}},
               {"name":"Floor","length":2,"instances":{"label":["ground","upper"]}},
               {"name":"Building","length":1,"instances":{"height":{"type":"SCALAR",
                 "componentType":"UNSIGNED_BYTE","byteOffset":9}}}]
    }},"width":[35,45]})";
  const Bytes bin{0,0,1,1,2, 2,3,3,4, 120};
  auto run=[&](std::string_view json,const Bytes &binary,Limits limits={}) {
    Bytes positions;
    floats(positions,{1,2,3,4,5,6});
    auto payload=container("pnts",R"({"POINTS_LENGTH":2,"POSITION":{"byteOffset":0}})",positions);
    auto patch=[&](unsigned offset,std::size_t n) {
      for (unsigned i=0;i<4;++i) payload[offset+i]=static_cast<std::uint8_t>(n>>(8*i));
    };
    patch(20,json.size()); patch(24,binary.size());
    append(payload,bytes(json)); append(payload,binary); patch(8,payload.size());
    return detail::readContainer(payload,limits).at(0).batch;
  };
  auto table=run(hierarchy,bin);
  REQUIRE(table->getValue().size()==2);
  auto first=featureProperties(*table,0), second=featureProperties(*table,1);
  CHECK(first->getReference()=="Door");
  CHECK(member<xn::MetadataString>(first,"label")->getValue().at(0)=="ground");
  CHECK(member<xn::MetadataInteger>(first,"height")->getValue().at(0)==120);
  CHECK(member<xn::MetadataString>(second,"label")->getValue().at(0)=="upper");
  CHECK(member<xn::MetadataInteger>(second,"width")->getValue().at(0)==45);
  for (auto id:{0,5}) {
    auto bad=bin;
    bad[5]=id;
    CHECK_THROWS_AS(run(hierarchy,bad),std::runtime_error);
  }
  CHECK_THROWS_AS(run(hierarchy,Bytes{0}),std::runtime_error);
  Limits tiny;
  tiny.metadataValues=4;
  CHECK_THROWS_AS(run(hierarchy,bin,tiny),std::runtime_error);
  auto single=run(R"({"extensions":{"3DTILES_batch_table_hierarchy":{"instancesLength":3,
    "classIds":[0,0,1],"parentIds":[2,2,2],"classes":[{"name":"Part","length":2,"instances":{}},
    {"name":"Roof","length":1,"instances":{"area":[50]}}]}}})",{});
  CHECK(member<xn::MetadataInteger>(featureProperties(*single,1),"area")->getValue().at(0)==50);
}

TEST_CASE("tiles: JSON entities resolve defaults before component transforms") {
  const std::string schema=R"({"classes":{"Reading":{"properties":{
    "value":{"type":"VEC2","componentType":"INT8","normalized":true,"scale":[2,3],"offset":[1,-1],
             "noData":[0,0],"default":[9,8]},
    "label":{"type":"STRING","default":"unknown"},"absent":{"type":"STRING","noData":"none"},
    "samples":{"type":"SCALAR","componentType":"UINT8","array":true,"count":2,"scale":[2,3],"offset":[1,1]}
  }}}})";
  for (bool external:{false,true}) {
    auto root=tile("",0,R"(,"metadata":{"class":"Reading","properties":{"value":[-128,127],"absent":"none"}},
      "content":{"uri":"p","metadata":{"class":"Reading","properties":{"value":[0,0],"samples":[2,3]}},"group":0})");
    auto manifest=document(root,(external ? R"("schemaUri":"schemas/reading.json")" : "\"schema\":"+schema)+
      R"(,"metadata":{"class":"Reading"},"groups":[{"class":"Reading"}],)");
    unsigned requests=0;
    Tileset set(manifest,"city/set.json",[&](const std::string &url,AssetKind) {
      if (url=="city/schemas/reading.json")
        return ++requests==1 ? AssetResult::makePending() : AssetResult::makeReady(bytes(schema));
      return AssetResult::makeReady(cloud());
    },{});
    auto result=settle(set);
    REQUIRE(result.errors.empty());
    REQUIRE(result.contents.size()==1);
    auto shape=std::dynamic_pointer_cast<xn::Shape>(result.contents[0]->scene->rootNodes.at(0));
    REQUIRE(shape);
    auto tileMeta=member<xn::MetadataSet>(shape->getMetadata(),"tile");
    CHECK(member<xn::MetadataDouble>(tileMeta,"value")->getValue()==x3d::core::MFDouble{-1,2});
    CHECK(tileMeta->getValue().size()==2);
    auto content=member<xn::MetadataSet>(shape->getMetadata(),"content");
    CHECK(member<xn::MetadataInteger>(content,"value")->getValue()==x3d::core::MFInt32{9,8});
    CHECK(member<xn::MetadataDouble>(content,"samples")->getValue()==x3d::core::MFDouble{5,10});
    for (auto scope:{"tileset","tile","group","content"})
      CHECK(member<xn::MetadataString>(member<xn::MetadataSet>(shape->getMetadata(),scope),"label")->getValue()[0]=="unknown");
    CHECK(requests==(external ? 2 : 0));
  }
}

TEST_CASE("tiles: Cesium property texture retains the source image, channels and schema") {
  x3d::runtime::importer::ImportOptions opts;
  opts.textures=false;
  const auto path=fs::path(X3D_TILES_FIXTURES)/"SimplePropertyTexture.gltf";
  auto model=x3d::runtime::importer::importFile(path.string(),opts);
  auto binding=member<xn::MetadataSet>(model.scene.meshes.at(0).featureMetadata,"propertyTexture_0");
  CHECK(binding->getReference()=="buildingComponents");
  const auto asset=detail::readJson(file(path),{});
  const auto image=asset->member("images")->at(1).member("uri")->str();
  unsigned channel=0;
  for (auto name:{"insideTemperature","outsideTemperature","insulation"}) {
    auto p=member<xn::MetadataSet>(binding,name);
    CHECK(member<xn::MetadataString>(p,"imageUri")->getValue().at(0)==image);
    CHECK(member<xn::MetadataInteger>(p,"channels")->getValue()==x3d::core::MFInt32{int(channel++)});
    CHECK(member<xn::MetadataInteger>(p,"filter")->getValue()==x3d::core::MFInt32{9728,9728});
    CHECK(member<xn::MetadataDouble>(p,"texCoords")->getValue().size()==8);
    auto schema=member<xn::MetadataSet>(p,"schema");
    CHECK(member<xn::MetadataString>(schema,"componentType")->getValue().at(0)=="UINT8");
    if (channel==3) CHECK(member<xn::MetadataBoolean>(schema,"normalized")->getValue().at(0));
  }
}

TEST_CASE("tiles: picked glTF vertex resolves a shared VEC3 property on its X3D Shape") {
  auto path=fs::path(X3D_TILES_FIXTURES)/"FeatureIdAttributeAndPropertyTable.gltf";
  x3d::runtime::importer::ImportOptions opts;
  opts.textures=false;
  auto model=x3d::runtime::importer::importFile(path.lexically_normal().string(),opts);
  std::shared_ptr<xn::Shape> shape;
  for (const auto &[name,node]:model.document.scene.defs)
    if (auto s=std::dynamic_pointer_cast<xn::Shape>(node)) shape=s;
  REQUIRE(shape);
  auto set=member<xn::MetadataSet>(shape->getMetadata(),"featureId_0");
  auto ids=member<xn::MetadataInteger>(set,"featureIds");
  REQUIRE(ids->getValue().size()==16);
  CHECK(ids->getValue()[8]==2);
  auto table=member<xn::MetadataSet>(set,"propertyTable");
  auto row=featureProperties(*table,ids->getValue()[8]);
  auto v=member<xn::MetadataDouble>(row,"example_VEC3_FLOAT32")->getValue();
  REQUIRE(v.size()==3);
  CHECK(v[0]==2);
  CHECK(v[1]==doctest::Approx(2.1));
  CHECK(v[2]==doctest::Approx(2.2));
}
TEST_CASE("tiles: quantized float feature IDs round to the nearest row") {
  // Draco-compressed legacy _BATCHID attributes decode a little off whole numbers.
  auto model=[](const char *ids) {
    auto text=std::string(R"({"asset":{"version":"2.0"},"extensionsUsed":["EXT_mesh_features"],
      "scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
      "meshes":[{"primitives":[{"attributes":{"POSITION":0,"_FEATURE_ID_0":1},
        "extensions":{"EXT_mesh_features":{"featureIds":[{"label":"ids","featureCount":3,"attribute":0}]}}}]}],
      "buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA"},
                 {"byteLength":12,"uri":"data:application/octet-stream;base64,)")+ids+R"("}],
      "bufferViews":[{"buffer":0,"byteLength":36},{"buffer":1,"byteLength":12}],
      "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
                   {"bufferView":1,"componentType":5126,"count":3,"type":"SCALAR"}]})";
    auto path=fs::temp_directory_path()/"x3d_tiles_float_ids.gltf";
    std::ofstream(path)<<text;
    x3d::runtime::importer::ImportOptions opts;
    opts.textures=false;
    return x3d::runtime::importer::importFile(path.string(),opts);
  };
  auto ok=model("bxKDO+58/z+uR4E/");  // 0.004, 1.996, 1.01
  REQUIRE(ok.scene.meshes.size()==1);
  auto ids=member<xn::MetadataInteger>(member<xn::MetadataSet>(ok.scene.meshes.front().featureMetadata,"ids"),"featureIds");
  CHECK(ids->getValue()==x3d::core::MFInt32{0,2,1});
  CHECK_THROWS(model("AAAAAAAAAD8AAIA/"));  // 0, 0.5, 1: a half is not a quantized whole number
}

TEST_CASE("tiles: sparse and implicit IDs pick different rows on the same triangle") {
  auto path=fs::path(X3D_TILES_FIXTURES)/"TriangleFeatures.gltf";
  x3d::runtime::importer::ImportOptions opts;
  opts.textures=false;
  auto model=x3d::runtime::importer::importFile(path.string(),opts);
  REQUIRE(model.scene.meshes.size()==1);
  auto features=model.scene.meshes.front().featureMetadata;
  auto sparse=member<xn::MetadataSet>(features,"sparseIds"), implicit=member<xn::MetadataSet>(features,"vertexIds");
  auto sparseIds=member<xn::MetadataInteger>(sparse,"featureIds");
  auto vertexIds=member<xn::MetadataInteger>(implicit,"featureIds");
  CHECK(sparseIds->getValue()==x3d::core::MFInt32{0,2,1});
  CHECK(vertexIds->getValue()==x3d::core::MFInt32{0,1,2});
  auto table=member<xn::MetadataSet>(sparse,"propertyTable");
  CHECK(table==member<xn::MetadataSet>(implicit,"propertyTable"));
  CHECK(member<xn::MetadataInteger>(featureProperties(*table,sparseIds->getValue()[1]),"reading")->getValue()[0]==30);
  CHECK(member<xn::MetadataInteger>(featureProperties(*table,vertexIds->getValue()[1]),"reading")->getValue()[0]==20);
  auto attrs=member<xn::MetadataSet>(features,"propertyAttribute_0");
  CHECK(attrs->getReference()=="Vertex");
  CHECK(member<xn::MetadataInteger>(featureProperties(*attrs,0),"reading")->getValue().at(0)==0);
  CHECK(member<xn::MetadataInteger>(featureProperties(*attrs,1),"reading")->getValue().at(0)==2);
  CHECK(member<xn::MetadataInteger>(featureProperties(*attrs,2),"reading")->getValue().at(0)==100);
}

#ifdef X3D_TILES_SAMPLE_DIR
TEST_CASE("tiles: Cesium point cloud exposes intensity and classification by vertex") {
  auto path=fs::path(X3D_TILES_SAMPLE_DIR)/"glTF/EXT_structural_metadata/PropertyAttributesPointCloud"/
    "PropertyAttributesPointCloudHouse.gltf";
  x3d::runtime::importer::ImportOptions opts;
  opts.textures=false;
  auto model=x3d::runtime::importer::importFile(path.string(),opts);
  auto set=member<xn::MetadataSet>(model.scene.meshes.at(0).featureMetadata,"propertyAttribute_0");
  REQUIRE(set->getValue().size()==22462);
  auto row=featureProperties(*set,280);
  CHECK(member<xn::MetadataDouble>(row,"intensity")->getValue().at(0)==doctest::Approx(0.25416669));
  CHECK(member<xn::MetadataString>(row,"classification")->getValue().at(0)=="Buildings");
}

TEST_CASE("tiles: Cesium property arrays, enums, shared feature sets and texture IDs") {
  auto load=[](std::string name) {
    auto path=fs::path(X3D_TILES_SAMPLE_DIR)/"glTF/EXT_structural_metadata"/name/(name+".gltf");
    x3d::runtime::importer::ImportOptions opts;
    opts.textures=false;
    auto model=x3d::runtime::importer::importFile(path.string(),opts);
    for (const auto &[label,node]:model.document.scene.defs)
      if (auto s=std::dynamic_pointer_cast<xn::Shape>(node)) return s->getMetadata();
    return x3d::core::SFNode{};
  };
  auto complex=member<xn::MetadataSet>(load("ComplexTypes"),"featureId_0");
  auto row=featureProperties(*member<xn::MetadataSet>(complex,"propertyTable"),1);
  CHECK(member<xn::MetadataString>(row,"example_variable_length_ARRAY_STRING")->getValue()==
        x3d::core::MFString{"One","Two"});
  CHECK(member<xn::MetadataBoolean>(row,"example_fixed_length_ARRAY_BOOLEAN")->getValue().size()==10);
  CHECK(member<xn::MetadataString>(row,"example_fixed_length_ARRAY_ENUM")->getValue()==
        x3d::core::MFString{"ExampleEnumValueB","ExampleEnumValueC"});
  CHECK(member<xn::MetadataDouble>(row,"example_variable_length_ARRAY_normalized_UINT8")->getValue().at(1)==
        doctest::Approx(128./255));
  auto multiple=load("MultipleFeatureIdsAndProperties");
  auto first=member<xn::MetadataSet>(multiple,"featureId_0"), second=member<xn::MetadataSet>(multiple,"featureId_1");
  CHECK(member<xn::MetadataSet>(first,"propertyTable")==member<xn::MetadataSet>(second,"propertyTable"));
  auto set=member<xn::MetadataSet>(load("FeatureIdTextureAndPropertyTable"),"featureId_0");
  auto texture=member<xn::MetadataSet>(set,"texture");
  CHECK(member<xn::MetadataInteger>(texture,"channels")->getValue()==x3d::core::MFInt32{0});
  CHECK_FALSE(member<xn::MetadataDouble>(texture,"texCoords")->getValue().empty());
  CHECK(member<xn::MetadataString>(texture,"imageUri")->getValue().at(0).starts_with("data:image/png"));
  row=featureProperties(*member<xn::MetadataSet>(set,"propertyTable"),3);
  CHECK(member<xn::MetadataInteger>(row,"yearBuilt")->getValue()[0]==2002);
  CHECK(member<xn::MetadataString>(row,"component")->getValue()[0]=="Window");
}

// The official repository has no cmpt file. Reuse its b3dm and pnts payloads
// in one composite in addition to exercising the original tileset documents.
TEST_CASE("tiles: Cesium explicit sample tilesets through a file-backed host") {
  const fs::path samples=X3D_TILES_SAMPLE_DIR;
  fs::path cacheDir;
  for (unsigned i=0;;++i) {
    cacheDir=fs::path(X3D_TILE_TEST_DIR)/("tiles-sample-cache-"+std::to_string(i));
    if (fs::create_directory(cacheDir)) break;
  }
  const auto glbCache=cacheDir/"model.glb";
  struct Cleanup {
    fs::path path;
    ~Cleanup() {
      std::error_code ignored;
      fs::remove(path,ignored);
      fs::remove(path.parent_path(),ignored);
    }
  } cleanup{glbCache};
  auto model=[&](const std::vector<std::string> &urls,const std::string &base) {
    fs::path path;
    if (urls.at(0).starts_with("data:")) {
      auto glb=x3d::runtime::extract::shader_detail::decodeDataUrl(urls.front());
      REQUIRE(glb);
      std::ofstream out(glbCache,std::ios::binary);
      out.write(glb->data(),static_cast<std::streamsize>(glb->size()));
      REQUIRE(out.good());
      path=glbCache;
    } else path=fs::path(base)/urls.front();
    x3d::runtime::importer::ImportOptions options;
    options.textures=false;
    return std::make_shared<Scene>(x3d::runtime::importer::importFile(path.string(),options).document.scene);
  };
  auto assets=[&](const std::string &url,AssetKind) {
    if (url=="sample.cmpt") {
      auto b=file(samples/"1.0/TilesetWithRequestVolume/city/ll.b3dm");
      auto p=file(samples/"1.0/TilesetWithRequestVolume/points.pnts");
      // An individual pnts file may end off the composite's 8-byte boundary.
      auto patch=[](Bytes &data,unsigned offset,std::size_t n) {
        for (unsigned i=0;i<4;++i) data[offset+i]=static_cast<std::uint8_t>(n>>(8*i));
      };
      auto padding=(8-p.size()%8)%8;
      // The final section is batch-table JSON. Extend its legal space padding.
      unsigned batchBytes=0;
      for (unsigned i=0;i<4;++i) batchBytes |= std::uint32_t(p[20+i])<<(8*i);
      p.resize(p.size()+padding,' ');
      patch(p,20,batchBytes+padding);
      patch(p,8,p.size());
      b.resize((b.size()+7)/8*8);
      patch(b,8,b.size());
      return AssetResult::makeReady(composite(b,p));
    }
    return AssetResult::makeReady(file(url));
  };
  View near;
  near.eye={1215012.2075631288,-4736310.4186773375,4081602.937346383};
  auto run=[&](const std::string &name,const View &v,double threshold) {
    const fs::path path=samples/name/"tileset.json";
    Tileset set(file(path),path.string(),assets,model);
    auto s=settle(set,v,threshold);
    REQUIRE_MESSAGE(s.errors.empty(),(s.errors.empty() ? "" : s.errors.front()));
    for (const auto &c:s.contents) REQUIRE_FALSE(c->scene->rootNodes.empty());
    return s;
  };
  auto city=run("1.0/TilesetWithRequestVolume",near,0);
  CHECK(city.contents.size()==6); // four external city quadrants, building, points
  auto dragon=run("1.0/TilesetWithDiscreteLOD",near,0);
  REQUIRE(dragon.contents.size()==1);
  CHECK(dragon.contents[0]->uri.ends_with("dragon_high.b3dm"));
  auto trees=run("1.0/TilesetWithTreeBillboards",near,0);
  REQUIRE(trees.contents.size()==1);
  CHECK(trees.contents[0]->placements.size()==25);
  const auto treePath=samples/"1.0/TilesetWithTreeBillboards/tileset.json";
  Tileset billboards(file(treePath),treePath.string(),assets,model);
  auto far=settle(billboards,View{{0,0,0},1,1000,{}});
  REQUIRE(far.errors.size()==1);
  CHECK(far.errors[0].find("KHR_techniques_webgl")!=std::string::npos);
  CHECK(run("1.1/MultipleContents",{},16).contents.size()==2);
  CHECK(run("glTF/CESIUM_primitive_outline/BoxPrimitiveOutline",{},16).contents.size()==1);
  auto metadata=run("1.1/MetadataGranularities",{},0);
  REQUIRE(metadata.contents.size()==20);
  for (const auto &c:metadata.contents) {
    auto group=std::dynamic_pointer_cast<xn::Group>(c->scene->rootNodes.at(0));
    REQUIRE(group);
    auto scope=group->getMetadata();
    auto global=member<xn::MetadataSet>(scope,"tileset");
    CHECK(member<xn::MetadataString>(global,"author")->getValue().at(0)=="Cesium");
    if (!c->uri.ends_with("house1-1.glb")) continue;
    CHECK(member<xn::MetadataInteger>(member<xn::MetadataSet>(scope,"group"),"priority")->getValue().at(0)==1);
    CHECK(member<xn::MetadataString>(member<xn::MetadataSet>(scope,"tile"),"district")->getValue().at(0)=="Museum District");
    CHECK(member<xn::MetadataInteger>(member<xn::MetadataSet>(scope,"content"),"vertices")->getValue().at(0)==684);
  }
  for (bool octree:{false,true}) {
    std::string name=octree ? "1.1/SparseImplicitOctree" : "1.1/SparseImplicitQuadtree";
    std::vector<std::string> expected;
    auto add=[&](unsigned level,unsigned x,unsigned y,unsigned z) {
      auto file="content_"+std::to_string(level)+"__"+std::to_string(x)+"_"+std::to_string(y);
      if (octree) file+="_"+std::to_string(z);
      expected.push_back((samples/name/"content"/(file+".glb")).string());
    };
    if (octree) {
      // The diagonal moves into these octants at successive levels.
      const unsigned octants[]={0,1,2,3,7};
      for (unsigned l=1;l<=5;++l) {
        unsigned half=1u<<(l-1), octant=octants[l-1];
        for (unsigned i=0;i<half;++i)
          add(l,i+(octant&1)*half,i+((octant>>1)&1)*half,i+(octant>>2)*half);
      }
    } else for (unsigned x=0;x<32;++x) add(5,x,x^21,0);
    std::ranges::sort(expected);
    CHECK(urls(run(name,{},0))==expected);
  }
  Tileset cmpt(document(tile("sample.cmpt")),"root.json",assets,model);
  auto both=settle(cmpt);
  CHECK(both.errors.empty());
  CHECK(both.contents.size()==2);
}
#endif
