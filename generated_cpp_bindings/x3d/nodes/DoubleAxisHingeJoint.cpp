#include "x3d/nodes/DoubleAxisHingeJoint.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

DoubleAxisHingeJoint::DoubleAxisHingeJoint()
    : _anchorPoint{getDefaultAnchorPoint()}, _axis1{getDefaultAxis1()},
      _axis2{getDefaultAxis2()}, _body1AnchorPoint{}, _body1Axis{},
      _body2AnchorPoint{}, _body2Axis{},
      _desiredAngularVelocity1{getDefaultDesiredAngularVelocity1()},
      _desiredAngularVelocity2{getDefaultDesiredAngularVelocity2()},
      _hinge1Angle{}, _hinge1AngleRate{}, _hinge2Angle{}, _hinge2AngleRate{},
      _maxAngle1{getDefaultMaxAngle1()}, _maxTorque1{getDefaultMaxTorque1()},
      _maxTorque2{getDefaultMaxTorque2()}, _minAngle1{getDefaultMinAngle1()},
      _stop1Bounce{getDefaultStop1Bounce()},
      _stop1ConstantForceMix{getDefaultStop1ConstantForceMix()},
      _stop1ErrorCorrection{getDefaultStop1ErrorCorrection()},
      _suspensionErrorCorrection{getDefaultSuspensionErrorCorrection()},
      _suspensionForce{getDefaultSuspensionForce()} {}

DoubleAxisHingeJoint::~DoubleAxisHingeJoint() = default;

std::string DoubleAxisHingeJoint::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFVec3f DoubleAxisHingeJoint::getDefaultAnchorPoint() {
  return SFVec3f{0, 0, 0};
}

SFVec3f DoubleAxisHingeJoint::getDefaultAxis1() { return SFVec3f{1, 0, 0}; }

SFVec3f DoubleAxisHingeJoint::getDefaultAxis2() { return SFVec3f{0, 1, 0}; }

SFFloat DoubleAxisHingeJoint::getDefaultDesiredAngularVelocity1() { return 0; }

SFFloat DoubleAxisHingeJoint::getDefaultDesiredAngularVelocity2() { return 0; }

SFFloat DoubleAxisHingeJoint::getDefaultMaxAngle1() { return 3.141592653f; }

SFFloat DoubleAxisHingeJoint::getDefaultMaxTorque1() { return 0; }

SFFloat DoubleAxisHingeJoint::getDefaultMaxTorque2() { return 0; }

SFFloat DoubleAxisHingeJoint::getDefaultMinAngle1() { return -3.141592653f; }

SFFloat DoubleAxisHingeJoint::getDefaultStop1Bounce() { return 0; }

SFFloat DoubleAxisHingeJoint::getDefaultStop1ConstantForceMix() {
  return 0.001f;
}

SFFloat DoubleAxisHingeJoint::getDefaultStop1ErrorCorrection() { return 0.8f; }

SFFloat DoubleAxisHingeJoint::getDefaultSuspensionErrorCorrection() {
  return 0.8f;
}

SFFloat DoubleAxisHingeJoint::getDefaultSuspensionForce() { return 0; }

std::string DoubleAxisHingeJoint::nodeTypeName() const {
  return "DoubleAxisHingeJoint";
}

std::string DoubleAxisHingeJoint::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion DoubleAxisHingeJoint::introducedIn() const {
  return X3DVersion{3, 2};
}

const FieldTable &DoubleAxisHingeJoint::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "anchorPoint", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getAnchorPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setAnchorPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getAnchorPoint(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis1", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DoubleAxisHingeJoint>(n).getAxis1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setAxis1(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getAxis1(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis2", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DoubleAxisHingeJoint>(n).getAxis2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setAxis2(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getAxis2(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1", X3DFieldType::SFNode, AccessType::InputOutput, "body1",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DoubleAxisHingeJoint>(n)
                              .X3DRigidJointNode::getBody1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DRigidJointNode::setBody1(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n)
                       .X3DRigidJointNode::getBody1(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1AnchorPoint", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getBody1AnchorPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).emitBody1AnchorPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const DoubleAxisHingeJoint>(n).getBody1AnchorPoint(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1Axis", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getBody1Axis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).emitBody1Axis(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getBody1Axis(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2", X3DFieldType::SFNode, AccessType::InputOutput, "body2",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DoubleAxisHingeJoint>(n)
                              .X3DRigidJointNode::getBody2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DRigidJointNode::setBody2(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n)
                       .X3DRigidJointNode::getBody2(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2AnchorPoint", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getBody2AnchorPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).emitBody2AnchorPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const DoubleAxisHingeJoint>(n).getBody2AnchorPoint(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2Axis", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getBody2Axis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).emitBody2Axis(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getBody2Axis(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "desiredAngularVelocity1", X3DFieldType::SFFloat,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DoubleAxisHingeJoint>(n)
                              .getDesiredAngularVelocity1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setDesiredAngularVelocity1(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n)
                       .getDesiredAngularVelocity1(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "desiredAngularVelocity2", X3DFieldType::SFFloat,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DoubleAxisHingeJoint>(n)
                              .getDesiredAngularVelocity2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setDesiredAngularVelocity2(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n)
                       .getDesiredAngularVelocity2(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "forceOutput", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DoubleAxisHingeJoint>(n)
                              .X3DRigidJointNode::getForceOutput());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DRigidJointNode::setForceOutput(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n)
                       .X3DRigidJointNode::getForceOutput(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "hinge1Angle", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getHinge1Angle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).emitHinge1Angle(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getHinge1Angle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "hinge1AngleRate", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getHinge1AngleRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).emitHinge1AngleRate(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getHinge1AngleRate(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "hinge2Angle", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getHinge2Angle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).emitHinge2Angle(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getHinge2Angle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "hinge2AngleRate", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getHinge2AngleRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).emitHinge2AngleRate(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getHinge2AngleRate(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "maxAngle1", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getMaxAngle1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setMaxAngle1(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getMaxAngle1(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "maxTorque1", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getMaxTorque1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setMaxTorque1(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getMaxTorque1(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "maxTorque2", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getMaxTorque2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setMaxTorque2(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getMaxTorque2(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "minAngle1", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getMinAngle1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setMinAngle1(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getMinAngle1(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop1Bounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getStop1Bounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setStop1Bounce(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getStop1Bounce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"stop1ConstantForceMix", X3DFieldType::SFFloat,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const DoubleAxisHingeJoint>(n)
                                        .getStop1ConstantForceMix());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<DoubleAxisHingeJoint>(n).setStop1ConstantForceMix(
                        std::any_cast<SFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const DoubleAxisHingeJoint>(n)
                                 .getStop1ConstantForceMix(),
                            &typeid(SFFloat)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"stop1ErrorCorrection", X3DFieldType::SFFloat,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const DoubleAxisHingeJoint>(n)
                                        .getStop1ErrorCorrection());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<DoubleAxisHingeJoint>(n).setStop1ErrorCorrection(
                        std::any_cast<SFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const DoubleAxisHingeJoint>(n)
                                 .getStop1ErrorCorrection(),
                            &typeid(SFFloat)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "suspensionErrorCorrection", X3DFieldType::SFFloat,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const DoubleAxisHingeJoint>(n)
                              .getSuspensionErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setSuspensionErrorCorrection(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n)
                       .getSuspensionErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "suspensionForce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).getSuspensionForce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).setSuspensionForce(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).getSuspensionForce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<DoubleAxisHingeJoint>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const DoubleAxisHingeJoint>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void DoubleAxisHingeJoint::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createDoubleAxisHingeJoint() {
  return std::make_shared<DoubleAxisHingeJoint>();
}

static void cloneFields(const DoubleAxisHingeJoint &src,
                        DoubleAxisHingeJoint &dst, Remap &remap) {
  dst.setAnchorPoint(src.getAnchorPoint());
  dst.setAxis1(src.getAxis1());
  dst.setAxis2(src.getAxis2());
  dst.X3DRigidJointNode::setBody1(remap(src.X3DRigidJointNode::getBody1()));
  dst.emitBody1AnchorPoint(src.getBody1AnchorPoint());
  dst.emitBody1Axis(src.getBody1Axis());
  dst.X3DRigidJointNode::setBody2(remap(src.X3DRigidJointNode::getBody2()));
  dst.emitBody2AnchorPoint(src.getBody2AnchorPoint());
  dst.emitBody2Axis(src.getBody2Axis());
  dst.setDesiredAngularVelocity1(src.getDesiredAngularVelocity1());
  dst.setDesiredAngularVelocity2(src.getDesiredAngularVelocity2());
  dst.X3DRigidJointNode::setForceOutput(
      src.X3DRigidJointNode::getForceOutput());
  dst.emitHinge1Angle(src.getHinge1Angle());
  dst.emitHinge1AngleRate(src.getHinge1AngleRate());
  dst.emitHinge2Angle(src.getHinge2Angle());
  dst.emitHinge2AngleRate(src.getHinge2AngleRate());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setMaxAngle1(src.getMaxAngle1());
  dst.setMaxTorque1(src.getMaxTorque1());
  dst.setMaxTorque2(src.getMaxTorque2());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMinAngle1(src.getMinAngle1());
  dst.setStop1Bounce(src.getStop1Bounce());
  dst.setStop1ConstantForceMix(src.getStop1ConstantForceMix());
  dst.setStop1ErrorCorrection(src.getStop1ErrorCorrection());
  dst.setSuspensionErrorCorrection(src.getSuspensionErrorCorrection());
  dst.setSuspensionForce(src.getSuspensionForce());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneDoubleAxisHingeJoint(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(DoubleAxisHingeJoint))
    return nullptr;
  auto dst = std::make_shared<DoubleAxisHingeJoint>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const DoubleAxisHingeJoint>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
