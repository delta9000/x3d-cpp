// mesh_builder_elevationgrid_winding_test.cpp — regression for the ElevationGrid
// / GeoElevationGrid surface winding.
//
// ISO/IEC 19775-1 §13.3.4: with the default ccw=TRUE the generated faces are
// wound so the surface is front-facing (and its generated normal points) toward
// the +Y side — i.e. a height grid is visible/lit from above by default. A
// reversed winding makes the generated normals point -Y, which (a) lights the
// top from below and (b) makes the whole surface back-facing, so a consumer's
// default back-face cull (solid=TRUE) erases the terrain when viewed from above.
#include "GeoFrame.hpp"
#include "MeshBuilder.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

static void setWindF(const std::shared_ptr<X3DNode> &n, const char *nm,
                     std::any v) {
  for (auto &f : n->fields())
    if (f.x3dName == nm && f.set) {
      f.set(*n, std::move(v));
      return;
    }
}

TEST_CASE("mesh builder: a default ccw ElevationGrid faces up") {
  // A flat 3x3 ElevationGrid (all heights 0), ccw left at its spec default TRUE.
  auto g = createX3DNode("ElevationGrid");
  setWindF(g, "xDimension", std::any(3));
  setWindF(g, "zDimension", std::any(3));
  setWindF(g, "xSpacing", std::any(1.0f));
  setWindF(g, "zSpacing", std::any(1.0f));
  setWindF(g, "height", std::any(std::vector<float>(9, 0.0f)));

  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  REQUIRE((!m.normals.empty()));
  // For a flat grid every generated normal must point up (+Y). A reversed
  // winding yields n.y < 0 (the bug).
  for (const SFVec3f &n : m.normals)
    CHECK((n.y > 0.5f));
}

TEST_CASE("mesh builder: an ElevationGrid one row deep has no quadrilaterals") {
  // §13.3.4: quadrilaterals join neighbouring rows, so zDimension 1 draws
  // nothing even when height holds values for more rows. Only a dimension left
  // at its default 0 is inferred from the height count.
  auto g = createX3DNode("ElevationGrid");
  setWindF(g, "xDimension", std::any(2));
  setWindF(g, "zDimension", std::any(1));
  setWindF(g, "height", std::any(std::vector<float>{0, 0, 0, 0}));
  CHECK(buildLocalMesh(g.get(), geo::builtinProjection()).positions.empty());
  setWindF(g, "zDimension", std::any(0));
  CHECK_FALSE(buildLocalMesh(g.get(), geo::builtinProjection()).positions.empty());
}
