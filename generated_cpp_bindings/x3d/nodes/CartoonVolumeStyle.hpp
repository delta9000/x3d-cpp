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
using x3d::core::SFInt32;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class CartoonVolumeStyle
 * @brief CartoonVolumeStyle generates cartoon-style non-photorealistic
 * rendering of associated volumetric data.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#CartoonVolumeStyle
 */
class CartoonVolumeStyle : public virtual X3DComposableVolumeRenderStyleNode {
public:
  CartoonVolumeStyle() noexcept;

  ~CartoonVolumeStyle();

  static SFInt32 getDefaultColorSteps();

  static SFColorRGBA getDefaultOrthogonalColor();

  static SFColorRGBA getDefaultParallelColor();

  static SFNode getDefaultSurfaceNormals();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "renderStyle"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 3; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Number of distinct colors taken from interpolated colors and used
   * to render the object.
   */
  const SFInt32 &getColorSteps() const { return _colorSteps; }

  /**
   * Access: inputOutput.
   * @details Number of distinct colors taken from interpolated colors and used
   * to render the object.
   */
  void setColorSteps(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setColorSteps() for range validation.
   */

  void setColorStepsUnchecked(const SFInt32 &value);

  /**
   * SFColorRGBA; access: inputOutput. Borrows the stored value.
   * @details orthogonalColor is used for surface normals that are orthogonal
   * (perpendicular) to viewer's current location.
   */
  const SFColorRGBA &getOrthogonalColor() const { return _orthogonalColor; }

  /**
   * Access: inputOutput.
   * @details orthogonalColor is used for surface normals that are orthogonal
   * (perpendicular) to viewer's current location.
   */
  void setOrthogonalColor(const SFColorRGBA &value);

  void setOrthogonalColor(SFColorRGBA &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setOrthogonalColor() for range validation.
   */

  void setOrthogonalColorUnchecked(const SFColorRGBA &value);

  /**
   * SFColorRGBA; access: inputOutput. Borrows the stored value.
   * @details parallelColor is used for surface normals that are orthogonal to
   * viewer's current location.
   */
  const SFColorRGBA &getParallelColor() const { return _parallelColor; }

  /**
   * Access: inputOutput.
   * @details parallelColor is used for surface normals that are orthogonal to
   * viewer's current location.
   */
  void setParallelColor(const SFColorRGBA &value);

  void setParallelColor(SFColorRGBA &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setParallelColor() for range validation.
   */

  void setParallelColorUnchecked(const SFColorRGBA &value);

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
  static void checkRangesColorSteps(const SFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesOrthogonalColor(const SFColorRGBA &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesParallelColor(const SFColorRGBA &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out);

private:
  static void validateColorSteps(const SFInt32 &value);

  static void validateOrthogonalColor(const SFColorRGBA &value);

  static void validateParallelColor(const SFColorRGBA &value);

  SFInt32 _colorSteps;

  SFColorRGBA _orthogonalColor;

  SFColorRGBA _parallelColor;

  SFNode _surfaceNormals;
};

} // namespace x3d::nodes
