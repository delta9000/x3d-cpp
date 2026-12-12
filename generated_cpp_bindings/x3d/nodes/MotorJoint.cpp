#include "x3d/nodes/MotorJoint.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>

namespace x3d::nodes {
using namespace x3d::core;

MotorJoint::MotorJoint()
    : _autoCalc{getDefaultAutoCalc()}, _axis1Angle{getDefaultAxis1Angle()},
      _axis1Torque{getDefaultAxis1Torque()},
      _axis2Angle{getDefaultAxis2Angle()},
      _axis2Torque{getDefaultAxis2Torque()},
      _axis3Angle{getDefaultAxis3Angle()},
      _axis3Torque{getDefaultAxis3Torque()},
      _enabledAxes{getDefaultEnabledAxes()}, _motor1Angle{}, _motor1AngleRate{},
      _motor1Axis{getDefaultMotor1Axis()}, _motor2Angle{}, _motor2AngleRate{},
      _motor2Axis{getDefaultMotor2Axis()}, _motor3Angle{}, _motor3AngleRate{},
      _motor3Axis{getDefaultMotor3Axis()},
      _stop1Bounce{getDefaultStop1Bounce()},
      _stop1ErrorCorrection{getDefaultStop1ErrorCorrection()},
      _stop2Bounce{getDefaultStop2Bounce()},
      _stop2ErrorCorrection{getDefaultStop2ErrorCorrection()},
      _stop3Bounce{getDefaultStop3Bounce()},
      _stop3ErrorCorrection{getDefaultStop3ErrorCorrection()} {}

MotorJoint::~MotorJoint() = default;

std::string MotorJoint::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool MotorJoint::getDefaultAutoCalc() { return false; }

SFFloat MotorJoint::getDefaultAxis1Angle() { return 0; }

SFFloat MotorJoint::getDefaultAxis1Torque() { return 0; }

SFFloat MotorJoint::getDefaultAxis2Angle() { return 0; }

SFFloat MotorJoint::getDefaultAxis2Torque() { return 0; }

SFFloat MotorJoint::getDefaultAxis3Angle() { return 0; }

SFFloat MotorJoint::getDefaultAxis3Torque() { return 0; }

SFInt32 MotorJoint::getDefaultEnabledAxes() { return 1; }

void MotorJoint::validateEnabledAxes(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("enabledAxes below minimum of 0");
  if (value > 3)
    throw std::out_of_range("enabledAxes above maximum of 3");
}

void MotorJoint::setEnabledAxes(const SFInt32 &value) {
  validateEnabledAxes(value);
  setEnabledAxesUnchecked(value);
}

void MotorJoint::setEnabledAxesUnchecked(const SFInt32 &value) {
  _enabledAxes = value;
}

SFVec3f MotorJoint::getDefaultMotor1Axis() { return SFVec3f{1, 0, 0}; }

SFVec3f MotorJoint::getDefaultMotor2Axis() { return SFVec3f{0, 1, 0}; }

SFVec3f MotorJoint::getDefaultMotor3Axis() { return SFVec3f{0, 0, 1}; }

SFFloat MotorJoint::getDefaultStop1Bounce() { return 0; }

SFFloat MotorJoint::getDefaultStop1ErrorCorrection() { return 0.8f; }

SFFloat MotorJoint::getDefaultStop2Bounce() { return 0; }

SFFloat MotorJoint::getDefaultStop2ErrorCorrection() { return 0.8f; }

SFFloat MotorJoint::getDefaultStop3Bounce() { return 0; }

SFFloat MotorJoint::getDefaultStop3ErrorCorrection() { return 0.8f; }

std::string MotorJoint::nodeTypeName() const { return "MotorJoint"; }

std::string MotorJoint::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion MotorJoint::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &MotorJoint::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoCalc", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getAutoCalc());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setAutoCalcUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getAutoCalc(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis1Angle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getAxis1Angle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setAxis1Angle(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getAxis1Angle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis1Torque", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getAxis1Torque());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setAxis1Torque(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getAxis1Torque(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis2Angle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getAxis2Angle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setAxis2Angle(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getAxis2Angle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis2Torque", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getAxis2Torque());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setAxis2Torque(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getAxis2Torque(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis3Angle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getAxis3Angle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setAxis3Angle(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getAxis3Angle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis3Torque", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getAxis3Torque());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setAxis3Torque(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getAxis3Torque(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1", X3DFieldType::SFNode, AccessType::InputOutput, "body1",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MotorJoint>(n).X3DRigidJointNode::getBody1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DRigidJointNode::setBody1(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).X3DRigidJointNode::getBody1(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2", X3DFieldType::SFNode, AccessType::InputOutput, "body2",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MotorJoint>(n).X3DRigidJointNode::getBody2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DRigidJointNode::setBody2(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).X3DRigidJointNode::getBody2(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enabledAxes", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getEnabledAxes());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setEnabledAxesUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getEnabledAxes(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "forceOutput", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n)
                              .X3DRigidJointNode::getForceOutput());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DRigidJointNode::setForceOutput(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n)
                       .X3DRigidJointNode::getForceOutput(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "motor1Angle", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getMotor1Angle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).emitMotor1Angle(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getMotor1Angle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "motor1AngleRate", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getMotor1AngleRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).emitMotor1AngleRate(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getMotor1AngleRate(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "motor1Axis", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getMotor1Axis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setMotor1Axis(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getMotor1Axis(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "motor2Angle", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getMotor2Angle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).emitMotor2Angle(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getMotor2Angle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "motor2AngleRate", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getMotor2AngleRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).emitMotor2AngleRate(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getMotor2AngleRate(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "motor2Axis", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getMotor2Axis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setMotor2Axis(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getMotor2Axis(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "motor3Angle", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getMotor3Angle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).emitMotor3Angle(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getMotor3Angle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "motor3AngleRate", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getMotor3AngleRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).emitMotor3AngleRate(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getMotor3AngleRate(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "motor3Axis", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getMotor3Axis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setMotor3Axis(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getMotor3Axis(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop1Bounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getStop1Bounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setStop1Bounce(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getStop1Bounce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop1ErrorCorrection", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MotorJoint>(n).getStop1ErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setStop1ErrorCorrection(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getStop1ErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop2Bounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getStop2Bounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setStop2Bounce(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getStop2Bounce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop2ErrorCorrection", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MotorJoint>(n).getStop2ErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setStop2ErrorCorrection(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getStop2ErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop3Bounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).getStop3Bounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setStop3Bounce(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getStop3Bounce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop3ErrorCorrection", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MotorJoint>(n).getStop3ErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).setStop3ErrorCorrection(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).getStop3ErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MotorJoint>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MotorJoint>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MotorJoint>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void MotorJoint::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void MotorJoint::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesEnabledAxes(getEnabledAxes(), nodeTypeName(), getDEF(), out);
}

void MotorJoint::checkRangesEnabledAxes(const SFInt32 &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{nodeType, defName, "enabledAxes",
                                  "enabledAxes below minimum of 0"});
  if (value > 3)
    out.push_back(RangeDiagnostic{nodeType, defName, "enabledAxes",
                                  "enabledAxes above maximum of 3"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createMotorJoint() {
  return std::make_shared<MotorJoint>();
}

static void cloneFields(const MotorJoint &src, MotorJoint &dst, Remap &remap) {
  dst.setAutoCalcUnchecked(src.getAutoCalc());
  dst.setAxis1Angle(src.getAxis1Angle());
  dst.setAxis1Torque(src.getAxis1Torque());
  dst.setAxis2Angle(src.getAxis2Angle());
  dst.setAxis2Torque(src.getAxis2Torque());
  dst.setAxis3Angle(src.getAxis3Angle());
  dst.setAxis3Torque(src.getAxis3Torque());
  dst.X3DRigidJointNode::setBody1(remap(src.X3DRigidJointNode::getBody1()));
  dst.X3DRigidJointNode::setBody2(remap(src.X3DRigidJointNode::getBody2()));
  dst.setEnabledAxesUnchecked(src.getEnabledAxes());
  dst.X3DRigidJointNode::setForceOutput(
      src.X3DRigidJointNode::getForceOutput());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitMotor1Angle(src.getMotor1Angle());
  dst.emitMotor1AngleRate(src.getMotor1AngleRate());
  dst.setMotor1Axis(src.getMotor1Axis());
  dst.emitMotor2Angle(src.getMotor2Angle());
  dst.emitMotor2AngleRate(src.getMotor2AngleRate());
  dst.setMotor2Axis(src.getMotor2Axis());
  dst.emitMotor3Angle(src.getMotor3Angle());
  dst.emitMotor3AngleRate(src.getMotor3AngleRate());
  dst.setMotor3Axis(src.getMotor3Axis());
  dst.setStop1Bounce(src.getStop1Bounce());
  dst.setStop1ErrorCorrection(src.getStop1ErrorCorrection());
  dst.setStop2Bounce(src.getStop2Bounce());
  dst.setStop2ErrorCorrection(src.getStop2ErrorCorrection());
  dst.setStop3Bounce(src.getStop3Bounce());
  dst.setStop3ErrorCorrection(src.getStop3ErrorCorrection());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneMotorJoint(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(MotorJoint))
    return nullptr;
  auto dst = std::make_shared<MotorJoint>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const MotorJoint>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
