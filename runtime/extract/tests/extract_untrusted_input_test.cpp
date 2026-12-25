// extract_untrusted_input_test.cpp — extraction stays bounded and defined on
// hostile field values: huge grid dimensions and run counts, long rings and
// spines, self-nested texture containers, non-finite texture coordinates and
// fields of view, and volumes whose extent dwarfs their sample step.
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "CameraFit.hpp"
#include "ConstrainedTriangulation.hpp"
#include "GeoFrame.hpp"
#include "TextureExtract.hpp"
#include "MeshBuilder.hpp"
#include "Texture3D.hpp"
#include "VolumeTrace.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <climits>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <span>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::runtime::extract::matsys;
using x3d::test::setF;

namespace {

std::shared_ptr<X3DNode> coord(std::size_t n) {
  auto c = createX3DNode("Coordinate");
  std::vector<SFVec3f> p;
  p.reserve(n);
  for (std::size_t i = 0; i < n; ++i) p.push_back(SFVec3f{float(i), float(i % 2), 0});
  setF(c, "point", std::any(p));
  return c;
}

// Set an SFEnum field by its X3D token (reflection setEnumString).
void setEnum(const std::shared_ptr<X3DNode> &n, const char *name, const std::string &token) {
  for (auto &f : n->fields())
    if (f.x3dName == name && f.setEnumString) {
      f.setEnumString(*n, token);
      return;
    }
  FAIL("no enum field ", name);
}

bool finite(const Mat4 &m) {
  for (float v : m.m)
    if (!std::isfinite(v)) return false;
  return true;
}

} // namespace

TEST_CASE("untrusted input: a grid size that wraps size_t is still over the vertex cap") {
  // (1754160660 - 1) * (1752665773 - 1) * 6 wraps 2^64 to 30872 positions,
  // which is under the default cap; the estimate must saturate instead.
  auto g = createX3DNode("ElevationGrid");
  setF(g, "xDimension", std::any(SFInt32{1754160660}));
  setF(g, "zDimension", std::any(SFInt32{1752665773}));
  bool recognized = false;
  const MeshData m = buildLocalMesh(g.get(), geo::builtinProjection(), MeshBuildOptions{},
                                    &recognized);
  CHECK(recognized);
  CHECK(m.droppedForSize);
  CHECK(m.positions.empty());
}

TEST_CASE("untrusted input: fan, strip and line counts are clamped to the points") {
  SUBCASE("TriangleFanSet") {
    auto g = createX3DNode("TriangleFanSet");
    setF(g, "coord", std::any(coord(4)));
    // The running offset would overflow int on the second count.
    setF(g, "fanCount", std::any(std::vector<int>{INT_MAX, INT_MAX, 3}));
    const MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK(m.indices.size() == 2 * 3); // one fan over the 4 points
  }
  SUBCASE("TriangleStripSet") {
    auto g = createX3DNode("TriangleStripSet");
    setF(g, "coord", std::any(coord(5)));
    setF(g, "stripCount", std::any(std::vector<int>{-7, INT_MAX, INT_MAX}));
    const MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK(m.indices.size() == 3 * 3); // the negative count adds no vertices
  }
  SUBCASE("LineSet") {
    auto g = createX3DNode("LineSet");
    setF(g, "coord", std::any(coord(3)));
    setF(g, "vertexCount", std::any(std::vector<int>{INT_MAX, INT_MAX}));
    const MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK(m.positions.size() == 3);
    CHECK(m.indices.size() == 4); // two segments over the 3 points
  }
}

TEST_CASE("untrusted input: a long coincident spine is checked in one pass") {
  std::vector<SFVec3f> spine(200000, SFVec3f{0, 0, 0});
  auto g = createX3DNode("Extrusion");
  setF(g, "spine", std::any(spine));
  CHECK(buildLocalMesh(g.get(), geo::builtinProjection()).positions.empty());
  spine.back() = SFVec3f{0, 1, 0}; // two distinct points: a body
  setF(g, "spine", std::any(spine));
  CHECK_FALSE(buildLocalMesh(g.get(), geo::builtinProjection()).positions.empty());
}

TEST_CASE("untrusted input: ear clipping a huge ring finishes with a full triangulation") {
  // A 20000-point star: half its corners reflex, so most ears need a scan.
  std::vector<SFVec3f> ring;
  const int n = 20000;
  for (int i = 0; i < n; ++i) {
    const float a = 6.2831853f * float(i) / float(n);
    const float r = (i % 2) ? 0.5f : 1.0f;
    ring.push_back({r * std::cos(a), r * std::sin(a), 0});
  }
  const auto tris = mesh_detail::earClipPolygon(ring);
  CHECK(tris.size() == std::size_t(n - 2));
}

TEST_CASE("untrusted input: the trim triangulation refuses inputs past its limits") {
  using namespace triangulation;
  const Loop domain{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  Loop many;
  const std::size_t n = kMaxTriangulationEdges + 8;
  for (std::size_t i = 0; i < n; ++i) {
    const double a = 6.283185307179586 * double(i) / double(n);
    many.push_back({0.5 + 0.25 * std::cos(a), 0.5 + 0.25 * std::sin(a)});
  }
  CHECK(triangulate(domain, std::span<const Loop>(&many, 1)).indices.empty());
  CHECK(triangulate(domain, {}, true, kMaxTriangulationGrid + 1, 1).indices.empty());
  // A zigzag whose every edge crosses every row is past the crossing limit.
  Loop zigzag;
  for (int i = 0; i <= 200; ++i)
    zigzag.push_back({0.1 + 0.8 * double(i) / 200.0, (i % 2) ? 0.95 : 0.05});
  zigzag.push_back({0.9, 0.99});
  zigzag.push_back({0.1, 0.99});
  CHECK(triangulate(domain, std::span<const Loop>(&zigzag, 1), true, 1, 1000).indices.empty());
  // Within the limits it still triangulates.
  CHECK_FALSE(triangulate(domain, std::span<const Loop>(&zigzag, 1), true, 1, 4).indices.empty());
}

TEST_CASE("untrusted input: texture containers that contain themselves stay bounded") {
  SUBCASE("a MultiTexture cycle") {
    auto multi = createX3DNode("MultiTexture");
    setF(multi, "texture", std::any(MFNode{multi}));
    const TextureRef ref = refOf(multi, TextureRef::Slot::BaseColor);
    int depth = 0;
    for (const TextureRef *r = &ref; !r->multiStages.empty(); r = &r->multiStages.front()) ++depth;
    CHECK(depth == material_detail::kMaxTextureNesting);
    setF(multi, "texture", std::any(MFNode{})); // break the cycle for the leak check
  }
  SUBCASE("a doubling DAG of cube maps") {
    // Each level's six faces are the same node: 6^8 paths without a budget.
    auto leaf = createX3DNode("ImageTexture");
    std::shared_ptr<X3DNode> level = leaf;
    for (int i = 0; i < 8; ++i) {
      auto cube = createX3DNode("ComposedCubeMapTexture");
      for (const char *face : {"frontTexture", "backTexture", "leftTexture", "rightTexture",
                               "topTexture", "bottomTexture"})
        setF(cube, face, std::any(level));
      level = cube;
    }
    std::size_t refs = 0;
    const auto countRefs = [&](auto &&self, const TextureRef &r) -> void {
      if (!r.sourceNode.expired()) ++refs;
      for (const TextureRef &face : r.cubeFaces) self(self, face);
    };
    countRefs(countRefs, refOf(level, TextureRef::Slot::BaseColor));
    CHECK(refs <= std::size_t(material_detail::kMaxTextureRefs));
  }
  SUBCASE("a MultiTextureCoordinate inside itself") {
    auto mtc = createX3DNode("MultiTextureCoordinate");
    auto tc = createX3DNode("TextureCoordinate");
    setF(tc, "point", std::any(std::vector<SFVec2f>{{0, 0}, {1, 0}, {0, 1}}));
    setF(mtc, "texCoord", std::any(MFNode{mtc, tc}));
    auto g = createX3DNode("IndexedFaceSet");
    setF(g, "coord", std::any(coord(3)));
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1}));
    setF(g, "texCoord", std::any(std::shared_ptr<X3DNode>(mtc)));
    const MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK(m.texcoords.size() == m.positions.size()); // the nested one is skipped
    setF(mtc, "texCoord", std::any(MFNode{}));
  }
}

TEST_CASE("untrusted input: TextureProperties boundary modes set the legacy repeat flags") {
  auto tex = createX3DNode("ImageTexture");
  setF(tex, "repeatS", std::any(SFBool{true}));
  setF(tex, "repeatT", std::any(SFBool{false}));
  auto props = createX3DNode("TextureProperties");
  setEnum(props, "boundaryModeS", "CLAMP_TO_EDGE");
  setEnum(props, "boundaryModeT", "REPEAT");
  setF(tex, "textureProperties", std::any(std::shared_ptr<X3DNode>(props)));
  const SamplerParams s = samplerOf(tex);
  CHECK_FALSE(s.repeatS);
  CHECK(s.repeatT);
  const TextureRef ref = refOf(tex, TextureRef::Slot::BaseColor);
  CHECK_FALSE(ref.repeatS);
  CHECK(ref.repeatT);
}

TEST_CASE("untrusted input: non-finite and huge 3D texture coordinates sample defined texels") {
  Volume3D v;
  v.width = v.height = v.depth = 2;
  v.components = 4;
  v.rgba.assign(2 * 2 * 2 * 4, 200);
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const float inf = std::numeric_limits<float>::infinity();
  for (bool linear : {false, true})
    for (bool repeat : {false, true})
      for (float c : {nan, inf, -inf, 1e30f, -1e30f, 3.75f}) {
        const auto s = sampleVolume(v, c, c, c, repeat, repeat, repeat, linear);
        CHECK(s[0] == doctest::Approx(200 / 255.0f));
      }
}

TEST_CASE("untrusted input: an out-of-range field of view gives a finite projection") {
  for (float fov : {0.0f, -1.0f, 3.14159265f, 7.0f, std::numeric_limits<float>::quiet_NaN(),
                    std::numeric_limits<float>::infinity()}) {
    CameraDesc camera;
    camera.fieldOfView = fov;
    CHECK(usableFov(fov) == doctest::Approx(0.7854f));
    CHECK(std::isfinite(verticalFov(camera, 0.5f)));
    CHECK(finite(projection(camera, 1.5f)));
    CHECK(finite(perspective(fov, 1.0f, 0.1f, 10.0f)));
    const CameraDesc fitted = fitCamera(Aabb{}, fov);
    CHECK(std::isfinite(fitted.farPlane));
    CHECK(finite(fitted.viewMatrix));
  }
}

TEST_CASE("untrusted input: a volume far longer than its step is marched in bounded samples") {
  // One voxel stretched to 1e9 along z, 1e-3 wide: the step (1e-3) is below
  // the float spacing of t across the box, so accumulating t would never end.
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>"
      "<VolumeData dimensions='0.001 0.001 1e9'>"
      "<PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>"
      "</VolumeData></Scene></X3D>"));
  s->fullSnapshot();
  const RenderItem *item = nullptr;
  for (RenderItemId id = 0; id < s->extractor().itemCount(); ++id)
    if (s->extractor().item(id).volume) item = &s->extractor().item(id);
  REQUIRE(item != nullptr);
  const PreparedVolume prep = prepareVolume(*item->volume);
  const SFColorRGBA c = traceVolume(prep, {0, 0, 5}, {0, 0, -1});
  CHECK(std::isfinite(c.a));
}

TEST_CASE("untrusted input: ear clipping keeps a vertex lying on a diagonal out of the ear") {
  // A planar zigzag hexagon whose reflex corner 3 lies on the diagonal 1-5: in
  // float the corner rounds a few ulps outside ear 5-0-1, which then covered
  // the corner and left a last triangle 2-3-5 facing away.
  const std::vector<SFVec3f> ring{{0.25f, -0.5f, -0.5f}, {2.25f, 2.5f, 0.5f},
                                  {1.25f, 3, 1},        {0.25f, 1.5f, 0.5f},
                                  {-0.75f, 2, 1},       {-1.75f, 0.5f, 0.5f}};
  const auto tris = mesh_detail::earClipPolygon(ring);
  REQUIRE(tris.size() == 4u);
  const SFVec3f n{0.2182179f, -0.4364358f, 0.8728716f}; // the ring's normal
  for (const auto &t : tris) {
    const SFVec3f &a = ring[t[0]], &b = ring[t[1]], &c = ring[t[2]];
    const SFVec3f u{b.x - a.x, b.y - a.y, b.z - a.z};
    const SFVec3f v{c.x - a.x, c.y - a.y, c.z - a.z};
    const float d = (u.y * v.z - u.z * v.y) * n.x + (u.z * v.x - u.x * v.z) * n.y +
                    (u.x * v.y - u.y * v.x) * n.z;
    CHECK(d >= -1e-5f);
  }
}
