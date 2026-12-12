#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::AppliedParametersChoices;
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SFVec2f;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class Contact
 * @brief Contact nodes are produced as output events when two collidable
 * objects or spaces make contact.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rigidBodyPhysics.html#Contact
 */
class Contact : public virtual X3DNode {
public:
  Contact();

  ~Contact();

  static std::vector<AppliedParametersChoices> getDefaultAppliedParameters();

  static SFNode getDefaultBody1();

  static SFNode getDefaultBody2();

  static SFFloat getDefaultBounce();

  static SFVec3f getDefaultContactNormal();

  static SFFloat getDefaultDepth();

  static SFVec2f getDefaultFrictionCoefficients();

  static SFVec3f getDefaultFrictionDirection();

  static SFNode getDefaultGeometry1();

  static SFNode getDefaultGeometry2();

  static SFFloat getDefaultMinBounceSpeed();

  static SFVec3f getDefaultPosition();

  static SFVec2f getDefaultSlipCoefficients();

  static SFFloat getDefaultSoftnessConstantForceMix();

  static SFFloat getDefaultSoftnessErrorCorrection();

  static SFVec2f getDefaultSurfaceSpeed();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "contacts"; }

  static std::string componentName() { return "RigidBodyPhysics"; }

  static int componentLevel() { return 2; }

  /**
   * std::vector<AppliedParametersChoices>; access: inputOutput. Borrows the
   * stored value.
   * @details Default global parameters for collision outputs of rigid body
   * physics system.
   */
  const std::vector<AppliedParametersChoices> &getAppliedParameters() const {
    return _appliedParameters;
  }

  /**
   * Access: inputOutput.
   * @details Default global parameters for collision outputs of rigid body
   * physics system.
   */
  void setAppliedParameters(const std::vector<AppliedParametersChoices> &value);

  void setAppliedParameters(std::vector<AppliedParametersChoices> &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The body1 and body2 fields specify two top-level nodes that should
   * be evaluated in the physics model as a single set of interactions with
   * respect to each other.
   */
  const SFNode &getBody1() const { return _body1; }

  /**
   * @details Permitted X3D node types: "RigidBody"
   */
  static const std::vector<std::string> &acceptableBody1NodeTypes();

  /**
   * Access: inputOutput.
   * @details The body1 and body2 fields specify two top-level nodes that should
   * be evaluated in the physics model as a single set of interactions with
   * respect to each other.
   */
  void setBody1(const SFNode &value);

  void setBody1(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The body1 and body2 fields specify two top-level nodes that should
   * be evaluated in the physics model as a single set of interactions with
   * respect to each other.
   */
  const SFNode &getBody2() const { return _body2; }

  /**
   * @details Permitted X3D node types: "RigidBody"
   */
  static const std::vector<std::string> &acceptableBody2NodeTypes();

  /**
   * Access: inputOutput.
   * @details The body1 and body2 fields specify two top-level nodes that should
   * be evaluated in the physics model as a single set of interactions with
   * respect to each other.
   */
  void setBody2(const SFNode &value);

  void setBody2(SFNode &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details bounce indicates bounciness (0 = no bounce at all, 1 = maximum
   * bounce).
   */
  const SFFloat &getBounce() const { return _bounce; }

  /**
   * Access: inputOutput.
   * @details bounce indicates bounciness (0 = no bounce at all, 1 = maximum
   * bounce).
   */
  void setBounce(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBounce() for range validation.
   */

  void setBounceUnchecked(const SFFloat &value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details contactNormal is unit vector describing normal between two
   * colliding bodies.
   */
  const SFVec3f &getContactNormal() const { return _contactNormal; }

  /**
   * Access: inputOutput.
   * @details contactNormal is unit vector describing normal between two
   * colliding bodies.
   */
  void setContactNormal(const SFVec3f &value) { _contactNormal = value; }

  void setContactNormal(SFVec3f &&value) { _contactNormal = std::move(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details depth indicates how deep the current intersection is along normal
   * vector.
   */
  const SFFloat &getDepth() const { return _depth; }

  /**
   * Access: inputOutput.
   * @details depth indicates how deep the current intersection is along normal
   * vector.
   */
  void setDepth(const SFFloat &value) { _depth = value; }

  /**
   * SFVec2f; access: inputOutput. Borrows the stored value.
   * @details frictionCoefficients used for computing surface drag.
   */
  const SFVec2f &getFrictionCoefficients() const {
    return _frictionCoefficients;
  }

  /**
   * Access: inputOutput.
   * @details frictionCoefficients used for computing surface drag.
   */
  void setFrictionCoefficients(const SFVec2f &value);

  void setFrictionCoefficients(SFVec2f &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFrictionCoefficients() for range validation.
   */

  void setFrictionCoefficientsUnchecked(const SFVec2f &value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details frictionDirection controls friction vector.
   */
  const SFVec3f &getFrictionDirection() const { return _frictionDirection; }

  /**
   * Access: inputOutput.
   * @details frictionDirection controls friction vector.
   */
  void setFrictionDirection(const SFVec3f &value) {
    _frictionDirection = value;
  }

  void setFrictionDirection(SFVec3f &&value) {
    _frictionDirection = std::move(value);
  }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The geometry1 and geometry2 fields specify collision-related
   * information about body1 and body2.
   */
  const SFNode &getGeometry1() const { return _geometry1; }

  /**
   * @details Permitted X3D node types: "X3DNBodyCollidableNode"
   */
  static const std::vector<std::string> &acceptableGeometry1NodeTypes();

  /**
   * Access: inputOutput.
   * @details The geometry1 and geometry2 fields specify collision-related
   * information about body1 and body2.
   */
  void setGeometry1(const SFNode &value);

  void setGeometry1(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The geometry1 and geometry2 fields specify collision-related
   * information about body1 and body2.
   */
  const SFNode &getGeometry2() const { return _geometry2; }

  /**
   * @details Permitted X3D node types: "X3DNBodyCollidableNode"
   */
  static const std::vector<std::string> &acceptableGeometry2NodeTypes();

  /**
   * Access: inputOutput.
   * @details The geometry1 and geometry2 fields specify collision-related
   * information about body1 and body2.
   */
  void setGeometry2(const SFNode &value);

  void setGeometry2(SFNode &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details minBounceSpeed m/s needed to bounce.
   */
  const SFFloat &getMinBounceSpeed() const { return _minBounceSpeed; }

  /**
   * Access: inputOutput.
   * @details minBounceSpeed m/s needed to bounce.
   */
  void setMinBounceSpeed(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMinBounceSpeed() for range validation.
   */

  void setMinBounceSpeedUnchecked(const SFFloat &value);

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details position (x, y, z in meters) of exact location of collision.
   */
  const SFVec3f &getPosition() const { return _position; }

  /**
   * Access: inputOutput.
   * @details position (x, y, z in meters) of exact location of collision.
   */
  void setPosition(const SFVec3f &value) { _position = value; }

  void setPosition(SFVec3f &&value) { _position = std::move(value); }

  /**
   * SFVec2f; access: inputOutput. Borrows the stored value.
   * @details slipCoefficients used for computing surface drag.
   */
  const SFVec2f &getSlipCoefficients() const { return _slipCoefficients; }

  /**
   * Access: inputOutput.
   * @details slipCoefficients used for computing surface drag.
   */
  void setSlipCoefficients(const SFVec2f &value) { _slipCoefficients = value; }

  void setSlipCoefficients(SFVec2f &&value) {
    _slipCoefficients = std::move(value);
  }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details softnessConstantForceMix value applies a constant force value to
   * make colliding surfaces appear to be somewhat soft.
   */
  const SFFloat &getSoftnessConstantForceMix() const {
    return _softnessConstantForceMix;
  }

  /**
   * Access: inputOutput.
   * @details softnessConstantForceMix value applies a constant force value to
   * make colliding surfaces appear to be somewhat soft.
   */
  void setSoftnessConstantForceMix(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSoftnessConstantForceMix() for range
   * validation.
   */

  void setSoftnessConstantForceMixUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details softnessErrorCorrection indicates fraction of collision error
   * fixed in a set of evaluations (0 = no error correction, 1 = all errors
   * corrected in single step).
   */
  const SFFloat &getSoftnessErrorCorrection() const {
    return _softnessErrorCorrection;
  }

  /**
   * Access: inputOutput.
   * @details softnessErrorCorrection indicates fraction of collision error
   * fixed in a set of evaluations (0 = no error correction, 1 = all errors
   * corrected in single step).
   */
  void setSoftnessErrorCorrection(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSoftnessErrorCorrection() for range validation.
   */

  void setSoftnessErrorCorrectionUnchecked(const SFFloat &value);

  /**
   * SFVec2f; access: inputOutput. Borrows the stored value.
   * @details surfaceSpeed defines speed vectors for computing surface drag, if
   * contact surfaces move independently of bodies.
   */
  const SFVec2f &getSurfaceSpeed() const { return _surfaceSpeed; }

  /**
   * Access: inputOutput.
   * @details surfaceSpeed defines speed vectors for computing surface drag, if
   * contact surfaces move independently of bodies.
   */
  void setSurfaceSpeed(const SFVec2f &value) { _surfaceSpeed = value; }

  void setSurfaceSpeed(SFVec2f &&value) { _surfaceSpeed = std::move(value); }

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
  static void checkRangesBounce(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesFrictionCoefficients(
      const SFVec2f &value, const std::string &nodeType,
      const std::string &defName, std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMinBounceSpeed(const SFFloat &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSoftnessConstantForceMix(
      const SFFloat &value, const std::string &nodeType,
      const std::string &defName, std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSoftnessErrorCorrection(
      const SFFloat &value, const std::string &nodeType,
      const std::string &defName, std::vector<RangeDiagnostic> &out);

private:
  static void validateBounce(const SFFloat &value);

  static void validateFrictionCoefficients(const SFVec2f &value);

  static void validateMinBounceSpeed(const SFFloat &value);

  static void validateSoftnessConstantForceMix(const SFFloat &value);

  static void validateSoftnessErrorCorrection(const SFFloat &value);

  std::vector<AppliedParametersChoices> _appliedParameters;

  SFNode _body1;

  SFNode _body2;

  SFFloat _bounce;

  SFVec3f _contactNormal;

  SFFloat _depth;

  SFVec2f _frictionCoefficients;

  SFVec3f _frictionDirection;

  SFNode _geometry1;

  SFNode _geometry2;

  SFFloat _minBounceSpeed;

  SFVec3f _position;

  SFVec2f _slipCoefficients;

  SFFloat _softnessConstantForceMix;

  SFFloat _softnessErrorCorrection;

  SFVec2f _surfaceSpeed;
};

} // namespace x3d::nodes
