#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::X3DVersion;

/**
 * @class X3DParticleEmitterNode
 * @brief The X3DParticleEmitterNode abstract type represents any node that is
 * an emitter of particles.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/particleSystems.html#X3DParticleEmitterNode
 */
class X3DParticleEmitterNode : public virtual X3DNode {
public:
  X3DParticleEmitterNode() noexcept;

  virtual ~X3DParticleEmitterNode();

  static SFFloat getDefaultMass();

  static SFBool getDefaultOn();

  static SFFloat getDefaultSpeed();

  static SFFloat getDefaultSurfaceArea();

  static SFFloat getDefaultVariation();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "ParticleSystems"; }

  static int componentLevel() { return 1; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getMass() const { return _mass; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setMass(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMass() for range validation.
   */

  void setMassUnchecked(const SFFloat &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getOn() const { return _on; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setOn(const SFBool &value) { _on = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getSpeed() const { return _speed; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setSpeed(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSpeed() for range validation.
   */

  void setSpeedUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getSurfaceArea() const { return _surfaceArea; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setSurfaceArea(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSurfaceArea() for range validation.
   */

  void setSurfaceAreaUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getVariation() const { return _variation; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setVariation(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setVariation() for range validation.
   */

  void setVariationUnchecked(const SFFloat &value);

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
  static void checkRangesMass(const SFFloat &value, const std::string &nodeType,
                              const std::string &defName,
                              std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSpeed(const SFFloat &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSurfaceArea(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesVariation(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

private:
  static void validateMass(const SFFloat &value);

  static void validateSpeed(const SFFloat &value);

  static void validateSurfaceArea(const SFFloat &value);

  static void validateVariation(const SFFloat &value);

  SFFloat _mass;

  SFBool _on;

  SFFloat _speed;

  SFFloat _surfaceArea;

  SFFloat _variation;
};

} // namespace x3d::nodes
