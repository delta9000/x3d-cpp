#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::MFVec3f;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFMatrix3f;
using x3d::core::SFNode;
using x3d::core::SFRotation;
using x3d::core::SFTime;
using x3d::core::SFVec3f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class RigidBody
 * @brief RigidBody describes a collection of shapes with a mass distribution
 * that is affected by the physics model.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rigidBodyPhysics.html#RigidBody
 */
class RigidBody : public virtual X3DChildNode, public virtual X3DBoundedObject {
public:
  RigidBody() noexcept;

  ~RigidBody();

  static SFFloat getDefaultAngularDampingFactor();

  static SFVec3f getDefaultAngularVelocity();

  static SFBool getDefaultAutoDamp();

  static SFBool getDefaultAutoDisable();

  static SFVec3f getDefaultCenterOfMass();

  static SFFloat getDefaultDisableAngularSpeed();

  static SFFloat getDefaultDisableLinearSpeed();

  static SFTime getDefaultDisableTime();

  static SFBool getDefaultEnabled();

  static SFVec3f getDefaultFiniteRotationAxis();

  static SFBool getDefaultFixed();

  static SFMatrix3f getDefaultInertia();

  static SFFloat getDefaultLinearDampingFactor();

  static SFVec3f getDefaultLinearVelocity();

  static SFFloat getDefaultMass();

  static SFNode getDefaultMassDensityModel();

  static SFRotation getDefaultOrientation();

  static SFVec3f getDefaultPosition();

  static SFBool getDefaultUseFiniteRotation();

  static SFBool getDefaultUseGlobalGravity();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "bodies"; }

  static bool isValidContainerField(const std::string &value);

  static std::string componentName() { return "RigidBodyPhysics"; }

  static int componentLevel() { return 2; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details angularDampingFactor automatically damps a portion of body motion
   * over time.
   */
  const SFFloat &getAngularDampingFactor() const {
    return _angularDampingFactor;
  }

  /**
   * Access: inputOutput.
   * @details angularDampingFactor automatically damps a portion of body motion
   * over time.
   */
  void setAngularDampingFactor(const SFFloat &value) {
    _angularDampingFactor = value;
  }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details angularVelocity sets constant velocity value to object every
   * frame, and reports updates by physics model.
   */
  const SFVec3f &getAngularVelocity() const { return _angularVelocity; }

  /**
   * Access: inputOutput.
   * @details angularVelocity sets constant velocity value to object every
   * frame, and reports updates by physics model.
   */
  void setAngularVelocity(const SFVec3f &value) { _angularVelocity = value; }

  void setAngularVelocity(SFVec3f &&value) {
    _angularVelocity = std::move(value);
  }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details autoDamp enables/disables angularDampingFactor and
   * linearDampingFactor.
   */
  const SFBool &getAutoDamp() const { return _autoDamp; }

  /**
   * Access: inputOutput.
   * @details autoDamp enables/disables angularDampingFactor and
   * linearDampingFactor.
   */
  void setAutoDamp(const SFBool &value) { _autoDamp = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details autoDisable toggles operation of disableAngularSpeed,
   * disableLinearSpeed, disableTime.
   */
  const SFBool &getAutoDisable() const { return _autoDisable; }

  /**
   * Access: inputOutput.
   * @details autoDisable toggles operation of disableAngularSpeed,
   * disableLinearSpeed, disableTime.
   */
  void setAutoDisable(const SFBool &value) { _autoDisable = value; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details centerOfMass defines local center of mass for physics
   * calculations.
   */
  const SFVec3f &getCenterOfMass() const { return _centerOfMass; }

  /**
   * Access: inputOutput.
   * @details centerOfMass defines local center of mass for physics
   * calculations.
   */
  void setCenterOfMass(const SFVec3f &value) { _centerOfMass = value; }

  void setCenterOfMass(SFVec3f &&value) { _centerOfMass = std::move(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details disableAngularSpeed defines lower-limit tolerance value when body
   * is considered at rest and not part of rigid body calculations, reducing
   * numeric instabilities.
   */
  const SFFloat &getDisableAngularSpeed() const { return _disableAngularSpeed; }

  /**
   * Access: inputOutput.
   * @details disableAngularSpeed defines lower-limit tolerance value when body
   * is considered at rest and not part of rigid body calculations, reducing
   * numeric instabilities.
   */
  void setDisableAngularSpeed(const SFFloat &value) {
    _disableAngularSpeed = value;
  }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details disableLinearSpeed defines lower-limit tolerance value when body
   * is considered at rest and not part of rigid body calculation, reducing
   * numeric instabilitiess.
   */
  const SFFloat &getDisableLinearSpeed() const { return _disableLinearSpeed; }

  /**
   * Access: inputOutput.
   * @details disableLinearSpeed defines lower-limit tolerance value when body
   * is considered at rest and not part of rigid body calculation, reducing
   * numeric instabilitiess.
   */
  void setDisableLinearSpeed(const SFFloat &value) {
    _disableLinearSpeed = value;
  }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details disableTime defines interval when body becomes at rest and not
   * part of rigid body calculations, reducing numeric instabilities.
   */
  const SFTime &getDisableTime() const { return _disableTime; }

  /**
   * Access: inputOutput.
   * @details disableTime defines interval when body becomes at rest and not
   * part of rigid body calculations, reducing numeric instabilities.
   */
  void setDisableTime(const SFTime &value);

  void setDisableTime(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setDisableTime() for range validation.
   */

  void setDisableTimeUnchecked(const SFTime &value);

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
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details finiteRotationAxis specifies vector around which the object
   * rotates.
   */
  const SFVec3f &getFiniteRotationAxis() const { return _finiteRotationAxis; }

  /**
   * Access: inputOutput.
   * @details finiteRotationAxis specifies vector around which the object
   * rotates.
   */
  void setFiniteRotationAxis(const SFVec3f &value) {
    _finiteRotationAxis = value;
  }

  void setFiniteRotationAxis(SFVec3f &&value) {
    _finiteRotationAxis = std::move(value);
  }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details fixed indicates whether body is able to move.
   */
  const SFBool &getFixed() const { return _fixed; }

  /**
   * Access: inputOutput.
   * @details fixed indicates whether body is able to move.
   */
  void setFixed(const SFBool &value) { _fixed = value; }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details forces defines linear force values applied to the object every
   * frame.
   */
  const MFVec3f &getForces() const { return _forces.get(); }

  /**
   * Access: inputOutput.
   * @details forces defines linear force values applied to the object every
   * frame.
   */
  void setForces(const MFVec3f &value);

  void setForces(MFVec3f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareForces(const RigidBody &source) { _forces = source._forces; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details The geometry field is used to connect the body modelled by the
   * physics engine implementation to the real geometry of the scene through the
   * use of collidable nodes.
   */
  const MFNode &getGeometry() const { return _geometry; }

  /**
   * @details Permitted X3D node types: "X3DNBodyCollidableNode"
   */
  static const std::vector<std::string> &acceptableGeometryNodeTypes();

  /**
   * Access: inputOutput.
   * @details The geometry field is used to connect the body modelled by the
   * physics engine implementation to the real geometry of the scene through the
   * use of collidable nodes.
   */
  void setGeometry(const MFNode &value);

  void setGeometry(MFNode &&value);

  /**
   * SFMatrix3f; access: inputOutput. Borrows the stored value.
   * @details inertia matrix defines a 3x2 inertia tensor matrix.
   */
  const SFMatrix3f &getInertia() const { return _inertia; }

  /**
   * Access: inputOutput.
   * @details inertia matrix defines a 3x2 inertia tensor matrix.
   */
  void setInertia(const SFMatrix3f &value) { _inertia = value; }

  void setInertia(SFMatrix3f &&value) { _inertia = std::move(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details linearDampingFactor automatically damps a portion of body motion
   * over time.
   */
  const SFFloat &getLinearDampingFactor() const { return _linearDampingFactor; }

  /**
   * Access: inputOutput.
   * @details linearDampingFactor automatically damps a portion of body motion
   * over time.
   */
  void setLinearDampingFactor(const SFFloat &value) {
    _linearDampingFactor = value;
  }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details linearVelocity sets constant velocity value to object every frame,
   * and reports updates by physics model.
   */
  const SFVec3f &getLinearVelocity() const { return _linearVelocity; }

  /**
   * Access: inputOutput.
   * @details linearVelocity sets constant velocity value to object every frame,
   * and reports updates by physics model.
   */
  void setLinearVelocity(const SFVec3f &value) { _linearVelocity = value; }

  void setLinearVelocity(SFVec3f &&value) {
    _linearVelocity = std::move(value);
  }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details mass of the body in kilograms.
   */
  const SFFloat &getMass() const { return _mass; }

  /**
   * Access: inputOutput.
   * @details mass of the body in kilograms.
   */
  void setMass(const SFFloat &value) { _mass = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The massDensityModel field is used to describe the geometry type
   * and dimensions used to calculate the mass density in the physics model.
   */
  const SFNode &getMassDensityModel() const { return _massDensityModel; }

  /**
   * @details Permitted X3D node types: "Sphere", "Box", "Cone"
   */
  static const std::vector<std::string> &acceptableMassDensityModelNodeTypes();

  /**
   * Access: inputOutput.
   * @details The massDensityModel field is used to describe the geometry type
   * and dimensions used to calculate the mass density in the physics model.
   */
  void setMassDensityModel(const SFNode &value);

  void setMassDensityModel(SFNode &&value);

  /**
   * SFRotation; access: inputOutput. Borrows the stored value.
   * @details orientation sets body direction in world space, then reports
   * physics updates.
   */
  const SFRotation &getOrientation() const { return _orientation; }

  /**
   * Access: inputOutput.
   * @details orientation sets body direction in world space, then reports
   * physics updates.
   */
  void setOrientation(const SFRotation &value) { _orientation = value; }

  void setOrientation(SFRotation &&value) { _orientation = std::move(value); }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details position sets body location in world space, then reports physics
   * updates.
   */
  const SFVec3f &getPosition() const { return _position; }

  /**
   * Access: inputOutput.
   * @details position sets body location in world space, then reports physics
   * updates.
   */
  void setPosition(const SFVec3f &value) { _position = value; }

  void setPosition(SFVec3f &&value) { _position = std::move(value); }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details torques defines rotational force values applied to the object
   * every frame.
   */
  const MFVec3f &getTorques() const { return _torques.get(); }

  /**
   * Access: inputOutput.
   * @details torques defines rotational force values applied to the object
   * every frame.
   */
  void setTorques(const MFVec3f &value);

  void setTorques(MFVec3f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareTorques(const RigidBody &source) { _torques = source._torques; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details useFiniteRotation enables/disables higher-resolution, higher-cost
   * computational method for calculating rotations.
   */
  const SFBool &getUseFiniteRotation() const { return _useFiniteRotation; }

  /**
   * Access: inputOutput.
   * @details useFiniteRotation enables/disables higher-resolution, higher-cost
   * computational method for calculating rotations.
   */
  void setUseFiniteRotation(const SFBool &value) { _useFiniteRotation = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details useGlobalGravity indicates whether this particular body is
   * influenced by parent RigidBodyCollection's gravity setting.
   */
  const SFBool &getUseGlobalGravity() const { return _useGlobalGravity; }

  /**
   * Access: inputOutput.
   * @details useGlobalGravity indicates whether this particular body is
   * influenced by parent RigidBodyCollection's gravity setting.
   */
  void setUseGlobalGravity(const SFBool &value) { _useGlobalGravity = value; }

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
  static void checkRangesDisableTime(const SFTime &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

private:
  static void validateDisableTime(const SFTime &value);

  SFFloat _angularDampingFactor;

  SFVec3f _angularVelocity;

  SFBool _autoDamp;

  SFBool _autoDisable;

  SFVec3f _centerOfMass;

  SFFloat _disableAngularSpeed;

  SFFloat _disableLinearSpeed;

  SFTime _disableTime;

  SFBool _enabled;

  SFVec3f _finiteRotationAxis;

  SFBool _fixed;

  SharedField<MFVec3f> _forces;

  MFNode _geometry;

  SFMatrix3f _inertia;

  SFFloat _linearDampingFactor;

  SFVec3f _linearVelocity;

  SFFloat _mass;

  SFNode _massDensityModel;

  SFRotation _orientation;

  SFVec3f _position;

  SharedField<MFVec3f> _torques;

  SFBool _useFiniteRotation;

  SFBool _useGlobalGravity;
};

} // namespace x3d::nodes
