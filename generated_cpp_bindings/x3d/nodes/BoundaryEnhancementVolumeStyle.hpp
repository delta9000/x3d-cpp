#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DComposableVolumeRenderStyleNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class BoundaryEnhancementVolumeStyle
 * @brief BoundaryEnhancementVolumeStyle provides boundary enhancement for the
 * volume rendering style.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#BoundaryEnhancementVolumeStyle
 */
class BoundaryEnhancementVolumeStyle
    : public virtual X3DComposableVolumeRenderStyleNode {
public:
  BoundaryEnhancementVolumeStyle() noexcept;

  ~BoundaryEnhancementVolumeStyle();

  static SFFloat getDefaultBoundaryOpacity();

  static SFFloat getDefaultOpacityFactor();

  static SFFloat getDefaultRetainedOpacity();

  static SFNode getDefaultSurfaceNormals();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "renderStyle"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 2; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details boundaryOpacity k_gs is the factored amount of the gradient
   * enhancement to use.
   */
  const SFFloat &getBoundaryOpacity() const { return _boundaryOpacity; }

  /**
   * Access: inputOutput.
   * @details boundaryOpacity k_gs is the factored amount of the gradient
   * enhancement to use.
   */
  void setBoundaryOpacity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBoundaryOpacity() for range validation.
   */

  void setBoundaryOpacityUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details opacityFactor k_ge is the power function to control the slope of
   * the opacity curve to highlight the set of data.
   */
  const SFFloat &getOpacityFactor() const { return _opacityFactor; }

  /**
   * Access: inputOutput.
   * @details opacityFactor k_ge is the power function to control the slope of
   * the opacity curve to highlight the set of data.
   */
  void setOpacityFactor(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setOpacityFactor() for range validation.
   */

  void setOpacityFactorUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details retainedOpacity k_gc is the amount of initial opacity to mix into
   * the output.
   */
  const SFFloat &getRetainedOpacity() const { return _retainedOpacity; }

  /**
   * Access: inputOutput.
   * @details retainedOpacity k_gc is the amount of initial opacity to mix into
   * the output.
   */
  void setRetainedOpacity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setRetainedOpacity() for range validation.
   */

  void setRetainedOpacityUnchecked(const SFFloat &value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The surfaceNormals field contains a 3D texture with at least three
   * component values giving each voxel's surface normal.
   */
  const SFNode &getSurfaceNormals() const { return _surfaceNormals; }

  /**
   * @details Permitted X3D node types: "X3DTexture3DNode"
   */
  static const std::vector<std::string> &acceptableSurfaceNormalsNodeTypes();

  /**
   * Access: inputOutput.
   * @details The surfaceNormals field contains a 3D texture with at least three
   * component values giving each voxel's surface normal.
   */
  void setSurfaceNormals(const SFNode &value);

  void setSurfaceNormals(SFNode &&value);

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
  static void checkRangesBoundaryOpacity(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesOpacityFactor(const SFFloat &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesRetainedOpacity(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out);

private:
  static void validateBoundaryOpacity(const SFFloat &value);

  static void validateOpacityFactor(const SFFloat &value);

  static void validateRetainedOpacity(const SFFloat &value);

  SFFloat _boundaryOpacity;

  SFFloat _opacityFactor;

  SFFloat _retainedOpacity;

  SFNode _surfaceNormals;
};

} // namespace x3d::nodes
