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
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class ToneMappedVolumeStyle
 * @brief ToneMappedVolumeStyle specifies that volumetric data is rendered with
 * Gooch shading model of two-toned warm/cool coloring.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#ToneMappedVolumeStyle
 */
class ToneMappedVolumeStyle
    : public virtual X3DComposableVolumeRenderStyleNode {
public:
  ToneMappedVolumeStyle() noexcept;

  ~ToneMappedVolumeStyle();

  static SFColorRGBA getDefaultCoolColor();

  static SFNode getDefaultSurfaceNormals();

  static SFColorRGBA getDefaultWarmColor();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "renderStyle"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 2; }

  /**
   * SFColorRGBA; access: inputOutput. Borrows the stored value.
   * @details coolColor is used for surfaces facing away from the light
   * direction.
   */
  const SFColorRGBA &getCoolColor() const { return _coolColor; }

  /**
   * Access: inputOutput.
   * @details coolColor is used for surfaces facing away from the light
   * direction.
   */
  void setCoolColor(const SFColorRGBA &value);

  void setCoolColor(SFColorRGBA &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setCoolColor() for range validation.
   */

  void setCoolColorUnchecked(const SFColorRGBA &value);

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

  /**
   * SFColorRGBA; access: inputOutput. Borrows the stored value.
   * @details warmColor is used for surfaces facing towards the light.
   */
  const SFColorRGBA &getWarmColor() const { return _warmColor; }

  /**
   * Access: inputOutput.
   * @details warmColor is used for surfaces facing towards the light.
   */
  void setWarmColor(const SFColorRGBA &value);

  void setWarmColor(SFColorRGBA &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setWarmColor() for range validation.
   */

  void setWarmColorUnchecked(const SFColorRGBA &value);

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
  static void checkRangesCoolColor(const SFColorRGBA &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesWarmColor(const SFColorRGBA &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

private:
  static void validateCoolColor(const SFColorRGBA &value);

  static void validateWarmColor(const SFColorRGBA &value);

  SFColorRGBA _coolColor;

  SFNode _surfaceNormals;

  SFColorRGBA _warmColor;
};

} // namespace x3d::nodes
