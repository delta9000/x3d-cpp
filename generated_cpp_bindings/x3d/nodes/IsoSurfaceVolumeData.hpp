#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class IsoSurfaceVolumeData
 * @brief IsoSurfaceVolumeData displays one or more surfaces extracted from a
 * voxel dataset.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#IsoSurfaceVolumeData
 */
class IsoSurfaceVolumeData : public virtual X3DVolumeDataNode {
public:
  IsoSurfaceVolumeData() noexcept;

  ~IsoSurfaceVolumeData();

  static SFFloat getDefaultContourStepSize();

  static SFNode getDefaultGradients();

  static SFFloat getDefaultSurfaceTolerance();

  static SFNode getDefaultVoxels();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 2; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details If contourStepSize is non-zero, also render all isosurfaces that
   * are multiples of that step size from initial surface value.
   */
  const SFFloat &getContourStepSize() const { return _contourStepSize; }

  /**
   * Access: inputOutput.
   * @details If contourStepSize is non-zero, also render all isosurfaces that
   * are multiples of that step size from initial surface value.
   */
  void setContourStepSize(const SFFloat &value) { _contourStepSize = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) that provides explicit per-voxel gradient
   * direction information for determining surface boundaries, rather than
   * having it implicitly calculated by the implementation.
   */
  const SFNode &getGradients() const { return _gradients; }

  /**
   * @details Permitted X3D node types: "X3DTexture3DNode"
   */
  static const std::vector<std::string> &acceptableGradientsNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) that provides explicit per-voxel gradient
   * direction information for determining surface boundaries, rather than
   * having it implicitly calculated by the implementation.
   */
  void setGradients(const SFNode &value);

  void setGradients(SFNode &&value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Multiple contained X3DVolumeRenderStyleNode nodes corresponding to
   * each isosurface that define specific rendering technique for this
   * volumetric object.
   */
  const MFNode &getRenderStyle() const { return _renderStyle; }

  /**
   * @details Permitted X3D node types: "X3DVolumeRenderStyleNode"
   */
  static const std::vector<std::string> &acceptableRenderStyleNodeTypes();

  /**
   * Access: inputOutput.
   * @details Multiple contained X3DVolumeRenderStyleNode nodes corresponding to
   * each isosurface that define specific rendering technique for this
   * volumetric object.
   */
  void setRenderStyle(const MFNode &value);

  void setRenderStyle(MFNode &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Threshold for gradient magnitude for voxel inolusion in
   * isosurface.
   */
  const SFFloat &getSurfaceTolerance() const { return _surfaceTolerance; }

  /**
   * Access: inputOutput.
   * @details Threshold for gradient magnitude for voxel inolusion in
   * isosurface.
   */
  void setSurfaceTolerance(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSurfaceTolerance() for range validation.
   */

  void setSurfaceToleranceUnchecked(const SFFloat &value);

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details If surfaceValues has one value defined, render corresponding
   * isosurface plus any isosurfaces based on contourStepSize.
   */
  const MFFloat &getSurfaceValues() const { return _surfaceValues.get(); }

  /**
   * Access: inputOutput.
   * @details If surfaceValues has one value defined, render corresponding
   * isosurface plus any isosurfaces based on contourStepSize.
   */
  void setSurfaceValues(const MFFloat &value);

  void setSurfaceValues(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareSurfaceValues(const IsoSurfaceVolumeData &source) {
    _surfaceValues = source._surfaceValues;
  }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) that provides raw voxel information
   * utilized by corresponding rendering styles.
   */
  const SFNode &getVoxels() const { return _voxels; }

  /**
   * @details Permitted X3D node types: "X3DTexture3DNode"
   */
  static const std::vector<std::string> &acceptableVoxelsNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) that provides raw voxel information
   * utilized by corresponding rendering styles.
   */
  void setVoxels(const SFNode &value);

  void setVoxels(SFNode &&value);

  std::string nodeTypeName() const override;

  /**
   * Parent field used when an X3D-XML element omits containerField.
   */
  std::string defaultContainerField() const override;

  /**
   * Earliest X3D version that defines this node type (ADR-0077).
   */
  X3DVersion introducedIn() const override;

  /**
   * Own and inherited fields; the table lives for the lifetime of the program.
   */
  const FieldTable &fields() const override;

  void accept(NodeVisitor &visitor) const override;

  void validateRanges(std::vector<RangeDiagnostic> &out) const override;

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSurfaceTolerance(const SFFloat &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out);

private:
  static void validateSurfaceTolerance(const SFFloat &value);

  SFFloat _contourStepSize;

  SFNode _gradients;

  MFNode _renderStyle;

  SFFloat _surfaceTolerance;

  SharedField<MFFloat> _surfaceValues;

  SFNode _voxels;
};

} // namespace x3d::nodes
