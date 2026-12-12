#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DVolumeRenderStyleNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::ProjectionVolumeStyleTypeChoices;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::X3DVersion;

/**
 * @class ProjectionVolumeStyle
 * @brief ProjectionVolumeStyle uses voxel data to directly generate output
 * color.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#ProjectionVolumeStyle
 */
class ProjectionVolumeStyle : public virtual X3DVolumeRenderStyleNode {
public:
  ProjectionVolumeStyle() noexcept;

  ~ProjectionVolumeStyle();

  static SFFloat getDefaultIntensityThreshold();

  static ProjectionVolumeStyleTypeChoices getDefaultType();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "renderStyle"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 2; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Threshold value used when type=MIN (LMIP) or type=MAX (MIP).
   */
  const SFFloat &getIntensityThreshold() const { return _intensityThreshold; }

  /**
   * Access: inputOutput.
   * @details Threshold value used when type=MIN (LMIP) or type=MAX (MIP).
   */
  void setIntensityThreshold(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setIntensityThreshold() for range validation.
   */

  void setIntensityThresholdUnchecked(const SFFloat &value);

  /**
   * ProjectionVolumeStyleTypeChoices; access: inputOutput. Borrows the stored
   * value.
   * @details If type=MAX then Maximum Intensity Projection (MIP) or Least MIP
   * (LMIP) algorithm is used to generate output color.
   */
  const ProjectionVolumeStyleTypeChoices &getType() const { return _type; }

  /**
   * Access: inputOutput.
   * @details If type=MAX then Maximum Intensity Projection (MIP) or Least MIP
   * (LMIP) algorithm is used to generate output color.
   */
  void setType(const ProjectionVolumeStyleTypeChoices &value) { _type = value; }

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
  static void checkRangesIntensityThreshold(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out);

private:
  static void validateIntensityThreshold(const SFFloat &value);

  SFFloat _intensityThreshold;

  ProjectionVolumeStyleTypeChoices _type{ProjectionVolumeStyleTypeChoices::MAX};
};

} // namespace x3d::nodes
