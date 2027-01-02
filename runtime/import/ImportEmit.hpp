// ImportEmit.hpp
// Builds an X3D document from an ImportScene.
//
// Node hierarchy -> Transform tree (DEF'd by node name); meshes -> Shape with
// IndexedTriangleSet / IndexedLineSet / PointSet; materials -> Appearance with
// PhysicalMaterial, Material or UnlitMaterial (DEF/USE shared); cameras ->
// Viewpoint / OrthoViewpoint and lights -> DirectionalLight / PointLight /
// SpotLight at their nodes; skins -> HAnimHumanoid; animations -> TimeSensor,
// interpolators and ROUTEs. docs/wiki/reference/subsystems/asset-import.md has
// the full mapping and its approximations.
#ifndef X3D_RUNTIME_IMPORT_IMPORT_EMIT_HPP
#define X3D_RUNTIME_IMPORT_IMPORT_EMIT_HPP

#include "ImportScene.hpp"
#include "TexturePlan.hpp"
#include "X3DDocument.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace x3d::nodes { class Transform; }
namespace x3d::runtime { struct Mat4; }

namespace x3d::runtime::importer {

/// Which imported clips start enabled (TimeSensor or HAnimMotion).
enum class Autoplay { First, All, None };

struct EmitOptions {
  /// Image urls from planTextures(). nullptr: no ImageTexture nodes.
  const TexturePlan *textures = nullptr;
  Autoplay autoplay = Autoplay::First;
  /// Linear steps per key interval when a curve X3D cannot interpolate the
  /// same way is sampled (cubic splines, colours, which X3D blends in HSV).
  int samplesPerInterval = 8;
  /// Apply HAnim 2.0 naming and rest-frame conversion to imported skins.
  bool hanim = false;
  /// Keep morph targets as HAnimDisplacer nodes, one per target with its name and
  /// a weight that events can set, instead of baking the weights into the points.
  /// A mesh gets an HAnimSegment; a skin's go on its HAnimHumanoid (X3D 4.1).
  bool liveMorphs = false;
};

struct EmitReport {
  std::size_t transforms = 0;
  std::size_t shapes = 0;
  std::size_t splats = 0; ///< GaussianSplats nodes (KHR_gaussian_splatting meshes)
  std::size_t materials = 0;
  std::size_t textures = 0; ///< ImageTexture nodes
  std::size_t viewpoints = 0;
  std::size_t lights = 0;
  std::size_t humanoids = 0;
  std::size_t joints = 0;
  std::size_t timeSensors = 0;
  std::size_t interpolators = 0;
  std::size_t routes = 0;
  /// Values clamped or dropped, and channels that could not be mapped.
  ImportWarnings warnings;
};

/// Builds a Full-profile document. The version is 4.0, or 4.1 when it holds
/// GaussianSplats, Tangent, an LOA 5 humanoid or the displacers of a skin.
/// Records unmappable content in `report` without throwing.
x3d::runtime::X3DDocument emitDocument(const ImportScene &scene,
                                       const EmitOptions &opts = {},
                                       EmitReport *report = nullptr);

/// Set the Transform fields that give this affine matrix.
void setAffine(x3d::nodes::Transform &node, const x3d::runtime::Mat4 &matrix);

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_IMPORT_EMIT_HPP
