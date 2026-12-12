#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::AppliedParametersChoices;
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFString;
using x3d::core::SFVec2f;
using x3d::core::X3DVersion;

/**
 * @class CollisionCollection
 * @brief CollisionCollection holds a collection of objects that can be managed
 * as a single entity for resolution of inter-object collisions.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rigidBodyPhysics.html#CollisionCollection
 */
class CollisionCollection : public virtual X3DChildNode,
                            public virtual X3DBoundedObject {
public:
  CollisionCollection();

  ~CollisionCollection();

  static std::vector<AppliedParametersChoices> getDefaultAppliedParameters();

  static SFFloat getDefaultBounce();

  static SFBool getDefaultEnabled();

  static SFVec2f getDefaultFrictionCoefficients();

  static SFFloat getDefaultMinBounceSpeed();

  static SFVec2f getDefaultSlipFactors();

  static SFFloat getDefaultSoftnessConstantForceMix();

  static SFFloat getDefaultSoftnessErrorCorrection();

  static SFVec2f getDefaultSurfaceSpeed();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "collider"; }

  static std::string componentName() { return "RigidBodyPhysics"; }

  static int componentLevel() { return 1; }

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
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details CollisionCollection node holds a collection of objects in the
   * collidables field that can be managed as a single entity for resolution of
   * inter-object collisions with other groups of collidable objects.
   */
  const MFNode &getCollidables() const { return _collidables; }

  /**
   * @details Permitted X3D node types: "X3DNBodyCollisionSpaceNode",
   * "X3DNBodyCollidableNode"
   */
  static const std::vector<std::string> &acceptableCollidablesNodeTypes();

  /**
   * Access: inputOutput.
   * @details CollisionCollection node holds a collection of objects in the
   * collidables field that can be managed as a single entity for resolution of
   * inter-object collisions with other groups of collidable objects.
   */
  void setCollidables(const MFNode &value);

  void setCollidables(MFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Author-provided prose that describes intended purpose of the node.
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details Author-provided prose that describes intended purpose of the node.
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Enables/disables node operation.
   */
  const SFBool &getEnabled() const { return _enabled; }

  /**
   * Access: inputOutput.
   * @details Enables/disables node operation.
   */
  void setEnabled(const SFBool &value) { _enabled = value; }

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
   * SFVec2f; access: inputOutput. Borrows the stored value.
   * @details slipFactors used for computing surface drag.
   */
  const SFVec2f &getSlipFactors() const { return _slipFactors; }

  /**
   * Access: inputOutput.
   * @details slipFactors used for computing surface drag.
   */
  void setSlipFactors(const SFVec2f &value) { _slipFactors = value; }

  void setSlipFactors(SFVec2f &&value) { _slipFactors = std::move(value); }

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

  SFFloat _bounce;

  MFNode _collidables;

  SFString _description;

  SFBool _enabled;

  SFVec2f _frictionCoefficients;

  SFFloat _minBounceSpeed;

  SFVec2f _slipFactors;

  SFFloat _softnessConstantForceMix;

  SFFloat _softnessErrorCorrection;

  SFVec2f _surfaceSpeed;
};

} // namespace x3d::nodes
