// UsdStage.hpp — the typed tinyusdz stage of a composed layer.
//
// Tydra converts Mesh prims with float data only. This step brings what USD
// allows beyond that into reach: it tessellates the implicit shapes, converts
// double and half arrays, collects points and curves, and keeps a prim that
// tinyusdz cannot read from failing the file.
#ifndef X3D_RUNTIME_IMPORT_USD_USDSTAGE_HPP
#define X3D_RUNTIME_IMPORT_USD_USDSTAGE_HPP

#include "ImportScene.hpp"

#include "prim-types.hh"
#include "stage.hh"

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace x3d::runtime::importer {

/// Points or curves. Colours the mesh does not hold are one `color`.
struct UsdStrokes {
  ImportMesh mesh;
  Vec4 color{0.18f, 0.18f, 0.18f, 1};
};

struct UsdVisibility {
  bool visible = true;
  std::vector<std::pair<double, bool>> samples; ///< time code, visible
};

/// Prims are named by their stage path.
struct UsdStage {
  tinyusdz::Stage stage;
  std::map<std::string, UsdVisibility> visibility; ///< prims that author it
  std::map<std::string, UsdStrokes> strokes;
  /// `class` prims kept because a PointInstancer names one as a prototype;
  /// they are drawn only through it.
  std::set<std::string> abstract;
  std::set<std::string> faceted; ///< polygonal meshes without normals
};

/// Prims USD does not draw (`over` without a `def`, `class`, purpose `guide`
/// and `proxy`) are left out.
UsdStage buildUsdStage(tinyusdz::Layer layer, std::vector<std::string> &warnings);

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_USD_USDSTAGE_HPP
