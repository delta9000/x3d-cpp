// Geometry nodes with equal content share one mesh whenever each is built: in
// a snapshot, on a late arrival, on a selection change or after a write.
#include "MeshBuilder.hpp"
#include "RuntimeSession.hpp"
#include "SceneExtractor.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include <any>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

TEST_SUITE_BEGIN("scene_extractor_shared_content");

namespace {

std::string sharedContentDocument(const std::string &body) {
  return "<X3D version='4.1' profile='Full'><Scene>" + body + "</Scene></X3D>";
}

std::string named(const std::string &name, int i) { return name + std::to_string(i); }

struct World {
  explicit World(const std::string &body)
    : doc(x3d::codec::parseDocument(sharedContentDocument(body))) {
    ctx.buildSceneGraph(doc.scene);
    ctx.buildFrom(doc.scene);
    extractor = std::make_unique<SceneExtractor>(ctx, doc.scene);
    apply(extractor->fullSnapshot());
  }

  void apply(const RenderDelta &delta) {
    if (delta.replacement) live.clear();
    for (const auto id : delta.removed) live.erase(id);
    live.insert(delta.added.begin(), delta.added.end());
  }

  template <class T> void write(const std::string &def, const char *field, T value) {
    REQUIRE(ctx.writeField(doc.scene.resolve(def).get(), field, std::any(std::move(value))) ==
            FieldWriteResult::Ok);
  }

  RenderDelta step() {
    ctx.tick(now += 1);
    auto delta = extractor->delta();
    apply(delta);
    return delta;
  }

  MeshRef mesh(const std::string &def) const {
    const auto *node = doc.scene.resolve(def).get();
    for (const auto id : live)
      if (extractor->item(id).geometry.node == node) return extractor->item(id).mesh;
    return nullptr;
  }

  std::set<const MeshData *> meshes() const {
    std::set<const MeshData *> found;
    for (const auto id : live) found.insert(extractor->item(id).mesh.get());
    return found;
  }

  X3DDocument doc;
  X3DExecutionContext ctx;
  std::unique_ptr<SceneExtractor> extractor;
  std::set<RenderItemId> live;
  double now = 0;
};

MFVec3f triangle(float x) { return {{0, 0, 0}, {x, 0, 0}, {0, x, 0}}; }

std::string triangleSet(int i, const std::string &appearance = {}) {
  return "<Shape>" + appearance + "<TriangleSet DEF='" + named("G", i) + "'><Coordinate DEF='" +
         named("C", i) + "' point='0 0 0 1 0 0 0 1 0'/></TriangleSet></Shape>";
}

} // namespace

TEST_CASE("Equal writes to copies of one geometry rebuild one shared mesh") {
  World world(triangleSet(0) + triangleSet(1) + triangleSet(2) + triangleSet(3));
  const auto original = world.mesh("G0");
  const auto builds = buildLocalMeshCallCount();
  for (int i = 0; i < 3; ++i) world.write(named("C", i), "point", triangle(2));
  CHECK(world.step().updatedGeometry.size() == 3);
  CHECK(buildLocalMeshCallCount() - builds == 1);
  CHECK(world.mesh("G0") != original);
  CHECK(world.mesh("G1") == world.mesh("G0"));
  CHECK(world.mesh("G2") == world.mesh("G0"));
  CHECK(world.mesh("G3") == original);
  // A copy that returns to the first content finds its mesh again.
  world.write("C1", "point", triangle(1));
  world.step();
  CHECK(world.mesh("G1") == original);
}

TEST_CASE("Copies that exchange content in one tick get the meshes of their own fields") {
  World world(triangleSet(0) + triangleSet(1));
  world.write("C1", "point", triangle(2));
  world.step();
  world.write("C0", "point", triangle(2));
  world.write("C1", "point", triangle(1));
  world.step();
  REQUIRE(world.mesh("G0"));
  REQUIRE(world.mesh("G1"));
  CHECK(world.mesh("G0")->positions == triangle(2));
  CHECK(world.mesh("G1")->positions == triangle(1));
}

TEST_CASE("A selected branch shares the mesh of equal geometry") {
  std::string body = triangleSet(0);
  for (int i = 1; i < 4; ++i)
    body += "<Switch DEF='" + named("S", i) + "' whichChoice='-1'>" + triangleSet(i) + "</Switch>";
  World world(body);
  REQUIRE(world.live.size() == 1);
  for (int i = 1; i < 4; ++i) world.write(named("S", i), "whichChoice", SFInt32(0));
  CHECK_FALSE(world.step().replacement);
  CHECK(world.live.size() == 4);
  CHECK(world.meshes().size() == 1);
}

TEST_CASE("Copies under equal texture transforms share the bake after a write") {
  const auto look = [](int i) {
    return "<Appearance><ImageTexture url='\"a.png\"'/><TextureTransform DEF='" + named("T", i) +
           "' scale='2 2'/></Appearance>";
  };
  World world(triangleSet(0, look(0)) + triangleSet(1, look(1)));
  REQUIRE(world.meshes().size() == 1);
  for (int i = 0; i < 2; ++i) world.write(named("T", i), "scale", SFVec2f{3, 3});
  world.step();
  CHECK(world.meshes().size() == 1);
  world.write("T1", "scale", SFVec2f{4, 4});
  world.step();
  CHECK(world.meshes().size() == 2);
}

TEST_CASE("Late Inlines share the mesh of the copies already loaded") {
  int ready = 0;
  const std::string child = sharedContentDocument(
      "<Shape><TriangleSet DEF='G'><Coordinate DEF='C' point='0 0 0 1 0 0 0 1 0'/></TriangleSet></Shape>");
  const InlineResolver resolve = [&](const auto &urls, const auto &) -> std::shared_ptr<Scene> {
    if (std::stoi(urls.at(0)) >= ready) throw InlinePendingError(urls.at(0));
    return std::make_shared<Scene>(std::move(x3d::codec::parseDocument(child).scene));
  };
  SessionOptions options;
  options.inlineResolver = resolve;
  auto session = RuntimeSession::create(
      x3d::codec::parseDocument(sharedContentDocument("<Group><Inline DEF='A' url='\"0\"'/></Group>"
                                         "<Group><Inline DEF='B' url='\"1\"'/></Group>"
                                         "<Group><Inline DEF='D' url='\"2\"'/></Group>"),
                                x3d::codec::Encoding::XML, "", {}, resolve),
      std::move(options));
  auto &scene = session->scene();
  std::map<const x3d::nodes::X3DNode *, MeshRef> meshes; // by geometry node
  const auto read = [&](const RenderDelta &delta) {
    for (const auto *ids : {&delta.added, &delta.updatedGeometry})
      for (const auto id : *ids) {
        const auto &item = session->extractor().item(id);
        meshes[item.geometry.node] = item.mesh;
      }
  };
  const auto node = [&](const char *site, const char *def) {
    return scene.expandedInlineScenes.at(scene.resolve(site))->resolve(def).get();
  };
  read(session->fullSnapshot());
  double now = 0;
  const auto step = [&] {
    session->tick(now += 1);
    const auto delta = session->delta();
    CHECK_FALSE(delta.replacement);
    read(delta);
  };
  ready = 1;
  step();
  ready = 2;
  step();
  REQUIRE(meshes.size() == 2);
  const auto first = meshes.at(node("A", "G"));
  CHECK(meshes.at(node("B", "G")) == first);

  // The third arrives in the tick that rewrites the first, and the second has
  // already left.
  session->context().postEvent(scene.resolve("B").get(), "load", SFBool(false));
  step();
  const auto written = session->context().writeField(node("A", "C"), "point", std::any(triangle(5)));
  REQUIRE(written == FieldWriteResult::Ok);
  ready = 3;
  step();
  CHECK(meshes.at(node("A", "G"))->positions == triangle(5));
  CHECK(meshes.at(node("D", "G"))->positions == triangle(1));
}

TEST_CASE("Every standard geometry type with equal content shares one mesh") {
  struct Case {
    std::string xml;   // `%` is where a second copy differs
    std::string value, other;
    bool shape = true;
  };
  const std::vector<Case> cases = {
      {"<Sphere radius='%'/>", "1", "2"},
      {"<Box size='1 1 %'/>", "1", "2"},
      {"<Text string='\"shared\"'><FontStyle size='%'/></Text>", "1", "2"},
      {"<NurbsCurve order='3'><Coordinate containerField='controlPoint' point='0 0 0 1 % 0 2 0 0'/>"
       "</NurbsCurve>", "1", "2"},
      {"<NurbsPatchSurface uDimension='2' vDimension='2' uOrder='2' vOrder='2'><Coordinate "
       "containerField='controlPoint' point='0 0 0 1 0 0 0 1 0 1 % 0'/></NurbsPatchSurface>", "1", "2"},
      {"<NurbsTrimmedSurface uDimension='2' vDimension='2' uOrder='2' vOrder='2'><Coordinate "
       "containerField='controlPoint' point='0 0 0 1 0 0 0 1 0 1 1 0'/><Contour2D "
       "containerField='trimmingContour'><ContourPolyline2D containerField='children' "
       "controlPoint='0.2 0.2 0.8 0.2 0.8 % 0.2 0.8 0.2 0.2'/></Contour2D></NurbsTrimmedSurface>",
       "0.8", "0.6"},
      {"<NurbsSweptSurface><NurbsCurve2D containerField='crossSectionCurve' order='2' "
       "controlPoint='0 0 1 0'/><NurbsCurve containerField='trajectoryCurve' order='2'><Coordinate "
       "containerField='controlPoint' point='0 0 0 0 0 %'/></NurbsCurve></NurbsSweptSurface>", "1", "2"},
      {"<NurbsSwungSurface><NurbsCurve2D containerField='profileCurve' order='2' controlPoint='1 0 "
       "1 %'/><NurbsCurve2D containerField='trajectoryCurve' order='2' controlPoint='1 0 0 1'/>"
       "</NurbsSwungSurface>", "1", "2"},
      {"<GeoElevationGrid geoSystem='\"GD\" \"WE\"' xDimension='2' zDimension='2' xSpacing='0.01' "
       "zSpacing='0.01' geoGridOrigin='37 -80 0' height='1 2 3 4'><GeoOrigin geoCoords='37 -80 %' "
       "geoSystem='\"GD\" \"WE\"'/></GeoElevationGrid>", "0", "100"},
      {"<PointSet><GeoCoordinate geoSystem='\"GD\" \"WE\"' point='37 -80 %'/></PointSet>", "0", "9000"},
      {"<Arc2D radius='%'/>", "1", "2"},
      {"<ArcClose2D radius='%'/>", "1", "2"},
      {"<Circle2D radius='%'/>", "1", "2"},
      {"<Disk2D outerRadius='%'/>", "1", "2"},
      {"<Polyline2D lineSegments='0 0 1 %'/>", "1", "2"},
      {"<Polypoint2D point='0 0 1 %'/>", "1", "2"},
      {"<Rectangle2D size='1 %'/>", "1", "2"},
      {"<TriangleSet2D vertices='0 0 1 0 0 %'/>", "1", "2"},
      {"<GaussianSplats positions='0 0 0' scales='1 1 %' orientations='0 0 0 1' opacities='1' "
       "sphericalHarmonicsDegree0Coef0='1 1 1'/>", "1", "2", false},
  };
  for (const auto &c : cases) {
    CAPTURE(c.xml);
    const auto copy = [&](const std::string &value) {
      auto xml = c.xml;
      xml.replace(xml.find('%'), 1, value);
      return c.shape ? "<Shape>" + xml + "</Shape>" : "<Group>" + xml + "</Group>";
    };
    World world(copy(c.value) + copy(c.value) + copy(c.other));
    CHECK(world.live.size() == 3);
    CHECK(world.meshes().size() == 2);
  }
}

TEST_CASE("Names and metadata do not keep equal geometry apart, a font style does") {
  const auto shape = [](const std::string &name) {
    return "<Shape><TriangleSet><MetadataString name='" + name +
           "'/><Coordinate point='0 0 0 1 0 0 0 1 0'/></TriangleSet></Shape>";
  };
  CHECK(World(shape("a") + shape("b")).meshes().size() == 1);
  const auto text = [](const std::string &style) {
    return "<Shape><Text string='\"a\"'><FontStyle style='" + style + "'/></Text></Shape>";
  };
  CHECK(World(text("BOLD") + text("BOLD")).meshes().size() == 1);
  CHECK(World(text("BOLD") + text("PLAIN")).meshes().size() == 2);
}

TEST_CASE("Texts that share a mesh are all rebuilt when their atlas is repacked") {
  auto doc = x3d::codec::parseDocument(sharedContentDocument("<Shape><Text string='\"a\"'/></Shape>"
                                                "<Shape><Text string='\"a\"'/></Shape>"));
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  MeshBuildOptions options;
  float width = 0.5f;
  bool ready = false;
  options.fontMetrics = [&](const FontKey &) {
    if (!ready) return GlyphResult::makePending();
    GlyphMetrics glyph;
    glyph.advanceEm = width;
    glyph.hasAtlasUv = true;
    glyph.atlas = GlyphAtlasId{7};
    return GlyphResult::makeReady(glyph);
  };
  SceneExtractor ex(ctx, doc.scene, options);
  CHECK(ex.fullSnapshot().added.empty());
  ready = true;
  ctx.tick(1);
  const auto ids = ex.delta().added;
  REQUIRE(ids.size() == 2);
  CHECK(ex.item(ids[0]).mesh == ex.item(ids[1]).mesh);
  const auto before = ex.item(ids[0]).mesh;
  width = 0.75f;
  ex.invalidateGlyphs(GlyphAtlasId{7});
  CHECK(ex.delta().updatedGeometry.size() == 2);
  CHECK(ex.item(ids[0]).mesh == ex.item(ids[1]).mesh);
  CHECK(ex.item(ids[0]).mesh->atlasRevision > before->atlasRevision);
  CHECK(ex.item(ids[0]).mesh->positions != before->positions);
}

TEST_CASE("Random edits of equal copies match a fresh extraction") {
  constexpr int kCopies = 6;
  std::string body;
  for (int i = 0; i < kCopies; ++i)
    body += "<Switch DEF='" + named("S", i) + "' whichChoice='0'>" +
            triangleSet(i, "<Appearance><ImageTexture url='\"a.png\"'/><TextureTransform DEF='" +
                               named("T", i) + "'/></Appearance>") +
            "</Switch><Shape><Box DEF='" + named("B", i) + "'/></Shape>";
  World world(body);
  std::mt19937 random(7);
  const auto pick = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
  for (int round = 0; round < 300; ++round) {
    CAPTURE(round);
    for (int edits = 1 + pick(4); edits > 0; --edits) {
      const int i = pick(kCopies);
      const auto size = static_cast<float>(1 + pick(3));
      switch (pick(4)) {
      case 0: world.write(named("C", i), "point", triangle(size)); break;
      case 1: world.write(named("S", i), "whichChoice", SFInt32(pick(2) - 1)); break;
      case 2: world.write(named("T", i), "scale", SFVec2f{size, size}); break;
      default: world.write(named("B", i), "size", SFVec3f{size, size, size}); break;
      }
    }
    world.step();
    SceneExtractor fresh(world.ctx, world.doc.scene);
    std::map<const x3d::nodes::X3DNode *, MeshRef> expected;
    for (const auto id : fresh.fullSnapshot().added)
      expected[fresh.item(id).geometry.node] = fresh.item(id).mesh;
    REQUIRE(world.live.size() == expected.size());
    std::set<const MeshData *> distinct;
    for (const auto &entry : expected) distinct.insert(entry.second.get());
    for (const auto id : world.live) {
      const auto &item = world.extractor->item(id);
      const auto &want = *expected.at(item.geometry.node);
      REQUIRE(item.mesh->positions == want.positions);
      REQUIRE(item.mesh->normals == want.normals);
      REQUIRE(item.mesh->texcoords == want.texcoords);
      REQUIRE(item.mesh->indices == want.indices);
    }
    CHECK(world.meshes().size() == distinct.size());
  }
}

TEST_SUITE_END();
