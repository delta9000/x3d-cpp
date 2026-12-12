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
 * @class SilhouetteEnhancementVolumeStyle
 * @brief SilhouetteEnhancementVolumeStyle specifies that volumetric data is
 * rendered with silhouette enhancement.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#SilhouetteEnhancementVolumeStyle
 */
class SilhouetteEnhancementVolumeStyle
    : public virtual X3DComposableVolumeRenderStyleNode {
public:
  SilhouetteEnhancementVolumeStyle() noexcept;

  ~SilhouetteEnhancementVolumeStyle();

  static SFFloat getDefaultSilhouetteBoundaryOpacity();

  static SFFloat getDefaultSilhouetteRetainedOpacity();

  static SFFloat getDefaultSilhouetteSharpness();

  static SFNode getDefaultSurfaceNormals();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "renderStyle"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 2; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details amount of the silhouette enhancement to use.
   */
  const SFFloat &getSilhouetteBoundaryOpacity() const {
    return _silhouetteBoundaryOpacity;
  }

  /**
   * Access: inputOutput.
   * @details amount of the silhouette enhancement to use.
   */
  void setSilhouetteBoundaryOpacity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSilhouetteBoundaryOpacity() for range
   * validation.
   */

  void setSilhouetteBoundaryOpacityUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details scaling of non-silhouette regions.
   */
  const SFFloat &getSilhouetteRetainedOpacity() const {
    return _silhouetteRetainedOpacity;
  }

  /**
   * Access: inputOutput.
   * @details scaling of non-silhouette regions.
   */
  void setSilhouetteRetainedOpacity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSilhouetteRetainedOpacity() for range
   * validation.
   */

  void setSilhouetteRetainedOpacityUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details power function to control sharpness of the silhouette.
   */
  const SFFloat &getSilhouetteSharpness() const { return _silhouetteSharpness; }

  /**
   * Access: inputOutput.
   * @details power function to control sharpness of the silhouette.
   */
  void setSilhouetteSharpness(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSilhouetteSharpness() for range validation.
   */

  void setSilhouetteSharpnessUnchecked(const SFFloat &value);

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
  static void checkRangesSilhouetteBoundaryOpacity(
      const SFFloat &value, const std::string &nodeType,
      const std::string &defName, std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSilhouetteRetainedOpacity(
      const SFFloat &value, const std::string &nodeType,
      const std::string &defName, std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSilhouetteSharpness(const SFFloat &value,
                                             const std::string &nodeType,
                                             const std::string &defName,
                                             std::vector<RangeDiagnostic> &out);

private:
  static void validateSilhouetteBoundaryOpacity(const SFFloat &value);

  static void validateSilhouetteRetainedOpacity(const SFFloat &value);

  static void validateSilhouetteSharpness(const SFFloat &value);

  SFFloat _silhouetteBoundaryOpacity;

  SFFloat _silhouetteRetainedOpacity;

  SFFloat _silhouetteSharpness;

  SFNode _surfaceNormals;
};

} // namespace x3d::nodes
