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
 * @class PointLight
 * @brief Linear attenuation may occur at level 2, full support at level 3.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/lighting.html#PointLight
 */
class PointLight : public virtual X3DLightNode {
public:
  PointLight() noexcept;

  ~PointLight();

  static SFVec3f getDefaultAttenuation();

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
  static void checkRangesRadius(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

private:
  static void validateAttenuation(const SFVec3f &value);

  static void validateRadius(const SFFloat &value);

  SFVec3f _attenuation;

  SFBool _global;

  SFVec3f _location;

  SFFloat _radius;
};

} // namespace x3d::nodes
