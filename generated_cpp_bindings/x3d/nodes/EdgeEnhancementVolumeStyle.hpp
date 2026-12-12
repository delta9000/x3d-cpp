#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DComposableVolumeRenderStyleNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFColorRGBA;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class EdgeEnhancementVolumeStyle
 * @brief EdgeEnhancementVolumeStyle specifies edge enhancement for the volume
 * rendering style.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#EdgeEnhancementVolumeStyle
 */
class EdgeEnhancementVolumeStyle
    : public virtual X3DComposableVolumeRenderStyleNode {
public:
  EdgeEnhancementVolumeStyle() noexcept;

  ~EdgeEnhancementVolumeStyle();

  static SFColorRGBA getDefaultEdgeColor();

  static SFFloat getDefaultGradientThreshold();

  static SFNode getDefaultSurfaceNormals();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "renderStyle"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 2; }

  /**
   * SFColorRGBA; access: inputOutput. Borrows the stored value.
   * @details color used to highlight edges.
   */
  const SFColorRGBA &getEdgeColor() const { return _edgeColor; }

  /**
   * Access: inputOutput.
   * @details color used to highlight edges.
   */
  void setEdgeColor(const SFColorRGBA &value);

  void setEdgeColor(SFColorRGBA &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setEdgeColor() for range validation.
   */

  void setEdgeColorUnchecked(const SFColorRGBA &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details minimum angle (in radians) away from view-direction vector for
   * surface normal before applying enhancement.
   */
  const SFFloat &getGradientThreshold() const { return _gradientThreshold; }

  /**
   * Access: inputOutput.
   * @details minimum angle (in radians) away from view-direction vector for
   * surface normal before applying enhancement.
   */
  void setGradientThreshold(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setGradientThreshold() for range validation.
   */

  void setGradientThresholdUnchecked(const SFFloat &value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The surfaceNormals field contains a 3D texture with at least three
   * component values.
   */
  const SFNode &getSurfaceNormals() const { return _surfaceNormals; }

  /**
   * @details Permitted X3D node types: "X3DTexture3DNode"
   */
  static const std::vector<std::string> &acceptableSurfaceNormalsNodeTypes();

  /**
   * Access: inputOutput.
   * @details The surfaceNormals field contains a 3D texture with at least three
   * component values.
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
  static void checkRangesEdgeColor(const SFColorRGBA &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesGradientThreshold(const SFFloat &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out);

private:
  static void validateEdgeColor(const SFColorRGBA &value);

  static void validateGradientThreshold(const SFFloat &value);

  SFColorRGBA _edgeColor;

  SFFloat _gradientThreshold;

  SFNode _surfaceNormals;
};

} // namespace x3d::nodes
