#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DParticleEmitterNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class ConeEmitter
 * @brief ConeEmitter generates all available particles from a specific point in
 * space.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/particleSystems.html#ConeEmitter
 */
class ConeEmitter : public virtual X3DParticleEmitterNode {
public:
  ConeEmitter() noexcept;

  ~ConeEmitter();

  static SFFloat getDefaultAngle();

  static SFVec3f getDefaultDirection();

  static SFVec3f getDefaultPosition();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "emitter"; }

  static std::string componentName() { return "ParticleSystems"; }

  static int componentLevel() { return 1; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Cone boundary for random distribution of particles about initial
   * direction.
   */
  const SFFloat &getAngle() const { return _angle; }

  /**
   * Access: inputOutput.
   * @details Cone boundary for random distribution of particles about initial
   * direction.
   */
  void setAngle(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAngle() for range validation.
   */

  void setAngleUnchecked(const SFFloat &value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Initial direction from which particles emanate.
   */
  const SFVec3f &getDirection() const { return _direction; }

  /**
   * Access: inputOutput.
   * @details Initial direction from which particles emanate.
   */
  void setDirection(const SFVec3f &value);

  void setDirection(SFVec3f &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setDirection() for range validation.
   */

  void setDirectionUnchecked(const SFVec3f &value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Point from which particles emanate.
   */
  const SFVec3f &getPosition() const { return _position; }

  /**
   * Access: inputOutput.
   * @details Point from which particles emanate.
   */
  void setPosition(const SFVec3f &value) { _position = value; }

  void setPosition(SFVec3f &&value) { _position = std::move(value); }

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
  static void checkRangesAngle(const SFFloat &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesDirection(const SFVec3f &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

private:
  static void validateAngle(const SFFloat &value);

  static void validateDirection(const SFVec3f &value);

  SFFloat _angle;

  SFVec3f _direction;

  SFVec3f _position;
};

} // namespace x3d::nodes
