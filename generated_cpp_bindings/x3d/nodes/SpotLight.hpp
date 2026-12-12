#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DLightNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class SpotLight
 * @brief Linear attenuation may occur at level 2, full support at level 3.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/lighting.html#SpotLight
 */
class SpotLight : public virtual X3DLightNode {
public:
  SpotLight() noexcept;

  ~SpotLight();

  static SFVec3f getDefaultAttenuation();

  static SFFloat getDefaultBeamWidth();

  static SFFloat getDefaultCutOffAngle();

  static SFVec3f getDefaultDirection();

  static SFBool getDefaultGlobal();

  static SFVec3f getDefaultLocation();

  static SFFloat getDefaultRadius();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Lighting"; }

  static int componentLevel() { return 2; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Constant, linear-distance and squared-distance dropoff factors as
   * radial distance increases from the source.
   */
  const SFVec3f &getAttenuation() const { return _attenuation; }

  /**
   * Access: inputOutput.
   * @details Constant, linear-distance and squared-distance dropoff factors as
   * radial distance increases from the source.
   */
  void setAttenuation(const SFVec3f &value);

  void setAttenuation(SFVec3f &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAttenuation() for range validation.
   */

  void setAttenuationUnchecked(const SFVec3f &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Inner conical solid angle (in radians) where light source has
   * uniform full intensity.
   */
  const SFFloat &getBeamWidth() const { return _beamWidth; }

  /**
   * Access: inputOutput.
   * @details Inner conical solid angle (in radians) where light source has
   * uniform full intensity.
   */
  void setBeamWidth(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBeamWidth() for range validation.
   */

  void setBeamWidthUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Outer conical solid angle (in radians) where light source
   * intensity becomes zero.
   */
  const SFFloat &getCutOffAngle() const { return _cutOffAngle; }

  /**
   * Access: inputOutput.
   * @details Outer conical solid angle (in radians) where light source
   * intensity becomes zero.
   */
  void setCutOffAngle(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setCutOffAngle() for range validation.
   */

  void setCutOffAngleUnchecked(const SFFloat &value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Orientation vector of light relative to local coordinate system.
   */
  const SFVec3f &getDirection() const { return _direction; }

  /**
   * Access: inputOutput.
   * @details Orientation vector of light relative to local coordinate system.
   */
  void setDirection(const SFVec3f &value) { _direction = value; }

  void setDirection(SFVec3f &&value) { _direction = std::move(value); }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Global lights illuminate all objects within their volume of
   * lighting influence.
   */
  const SFBool &getGlobal() const { return _global; }

  /**
   * Access: inputOutput.
   * @details Global lights illuminate all objects within their volume of
   * lighting influence.
   */
  void setGlobal(const SFBool &value) { _global = value; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Position of light relative to local coordinate system.
   */
  const SFVec3f &getLocation() const { return _location; }

  /**
   * Access: inputOutput.
   * @details Position of light relative to local coordinate system.
   */
  void setLocation(const SFVec3f &value) { _location = value; }

  void setLocation(SFVec3f &&value) { _location = std::move(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Maximum effective distance of light relative to local light
   * position, affected by ancestor scaling.
   */
  const SFFloat &getRadius() const { return _radius; }

  /**
   * Access: inputOutput.
   * @details Maximum effective distance of light relative to local light
   * position, affected by ancestor scaling.
   */
  void setRadius(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setRadius() for range validation.
   */

  void setRadiusUnchecked(const SFFloat &value);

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
  static void checkRangesAttenuation(const SFVec3f &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesBeamWidth(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesCutOffAngle(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesRadius(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

private:
  static void validateAttenuation(const SFVec3f &value);

  static void validateBeamWidth(const SFFloat &value);

  static void validateCutOffAngle(const SFFloat &value);

  static void validateRadius(const SFFloat &value);

  SFVec3f _attenuation;

  SFFloat _beamWidth;

  SFFloat _cutOffAngle;

  SFVec3f _direction;

  SFBool _global;

  SFVec3f _location;

  SFFloat _radius;
};

} // namespace x3d::nodes
