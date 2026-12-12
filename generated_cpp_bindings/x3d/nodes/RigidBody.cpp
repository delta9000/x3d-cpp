#include "x3d/nodes/RigidBody.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

RigidBody::RigidBody() noexcept
    : _angularDampingFactor{getDefaultAngularDampingFactor()},
      _angularVelocity{getDefaultAngularVelocity()},
      _autoDamp{getDefaultAutoDamp()}, _autoDisable{getDefaultAutoDisable()},
      _centerOfMass{getDefaultCenterOfMass()},
      _disableAngularSpeed{getDefaultDisableAngularSpeed()},
      _disableLinearSpeed{getDefaultDisableLinearSpeed()},
      _disableTime{getDefaultDisableTime()}, _enabled{getDefaultEnabled()},
      _finiteRotationAxis{getDefaultFiniteRotationAxis()},
      _fixed{getDefaultFixed()}, _forces{}, _geometry{},
      _inertia{getDefaultInertia()},
      _linearDampingFactor{getDefaultLinearDampingFactor()},
      _linearVelocity{getDefaultLinearVelocity()}, _mass{getDefaultMass()},
      _massDensityModel{getDefaultMassDensityModel()},
      _orientation{getDefaultOrientation()}, _position{getDefaultPosition()},
      _torques{}, _useFiniteRotation{getDefaultUseFiniteRotation()},
      _useGlobalGravity{getDefaultUseGlobalGravity()} {}

RigidBody::~RigidBody() {
  releaseNodeRefs(_geometry);
  releaseNodeRefs(_massDensityModel);
}

std::string RigidBody::getContainerFieldType() { return "xs:NMTOKEN"; }

bool RigidBody::isValidContainerField(const std::string &value) {
  static const std::vector<std::string> valid_values = {"body1", "body2",
                                                        "bodies"};
  return std::find(valid_values.begin(), valid_values.end(), value) !=
         valid_values.end();
}

SFFloat RigidBody::getDefaultAngularDampingFactor() { return 0.001f; }

SFVec3f RigidBody::getDefaultAngularVelocity() { return SFVec3f{0, 0, 0}; }

SFBool RigidBody::getDefaultAutoDamp() { return false; }

SFBool RigidBody::getDefaultAutoDisable() { return false; }

SFVec3f RigidBody::getDefaultCenterOfMass() { return SFVec3f{0, 0, 0}; }

SFFloat RigidBody::getDefaultDisableAngularSpeed() { return 0; }

SFFloat RigidBody::getDefaultDisableLinearSpeed() { return 0; }

SFTime RigidBody::getDefaultDisableTime() { return 0; }

void RigidBody::validateDisableTime(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("disableTime below minimum of 0");
}

void RigidBody::setDisableTime(const SFTime &value) {
  validateDisableTime(value);
  setDisableTimeUnchecked(value);
}

void RigidBody::setDisableTimeUnchecked(const SFTime &value) {
  _disableTime = value;
}

void RigidBody::setDisableTime(SFTime &&value) {
  validateDisableTime(value);
  _disableTime = std::move(value);
}

SFBool RigidBody::getDefaultEnabled() { return true; }

SFVec3f RigidBody::getDefaultFiniteRotationAxis() { return SFVec3f{0, 1, 0}; }

SFBool RigidBody::getDefaultFixed() { return false; }

void RigidBody::setForces(const MFVec3f &value) { _forces = value; }

void RigidBody::setForces(MFVec3f &&value) { _forces = std::move(value); }

const std::vector<std::string> &RigidBody::acceptableGeometryNodeTypes() {
  static const std::vector<std::string> types = {"X3DNBodyCollidableNode"};
  return types;
}

void RigidBody::setGeometry(const MFNode &value) { _geometry = value; }

void RigidBody::setGeometry(MFNode &&value) { _geometry = std::move(value); }

SFMatrix3f RigidBody::getDefaultInertia() {
  return SFMatrix3f{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
}

SFFloat RigidBody::getDefaultLinearDampingFactor() { return 0.001f; }

SFVec3f RigidBody::getDefaultLinearVelocity() { return SFVec3f{0, 0, 0}; }

SFFloat RigidBody::getDefaultMass() { return 1; }

SFNode RigidBody::getDefaultMassDensityModel() { return nullptr; }

const std::vector<std::string> &
RigidBody::acceptableMassDensityModelNodeTypes() {
  static const std::vector<std::string> types = {"Sphere", "Box", "Cone"};
  return types;
}

void RigidBody::setMassDensityModel(const SFNode &value) {
  _massDensityModel = value;
}

void RigidBody::setMassDensityModel(SFNode &&value) {
  _massDensityModel = std::move(value);
}

SFRotation RigidBody::getDefaultOrientation() { return SFRotation{0, 0, 1, 0}; }

SFVec3f RigidBody::getDefaultPosition() { return SFVec3f{0, 0, 0}; }

void RigidBody::setTorques(const MFVec3f &value) { _torques = value; }

void RigidBody::setTorques(MFVec3f &&value) { _torques = std::move(value); }

SFBool RigidBody::getDefaultUseFiniteRotation() { return false; }

SFBool RigidBody::getDefaultUseGlobalGravity() { return true; }

std::string RigidBody::nodeTypeName() const { return "RigidBody"; }

std::string RigidBody::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion RigidBody::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &RigidBody::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "angularDampingFactor", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBody>(n).getAngularDampingFactor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setAngularDampingFactor(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getAngularDampingFactor(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "angularVelocity", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getAngularVelocity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setAngularVelocity(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getAngularVelocity(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "autoDamp", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getAutoDamp());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setAutoDamp(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getAutoDamp(), &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "autoDisable", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getAutoDisable());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setAutoDisable(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getAutoDisable(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBody>(n).X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DBoundedObject::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const RigidBody>(n).X3DBoundedObject::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBody>(n).X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const RigidBody>(n).X3DBoundedObject::getBboxDisplay(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBody>(n).X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DBoundedObject::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).X3DBoundedObject::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "centerOfMass", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getCenterOfMass());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setCenterOfMass(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getCenterOfMass(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "disableAngularSpeed", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBody>(n).getDisableAngularSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setDisableAngularSpeed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getDisableAngularSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "disableLinearSpeed", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getDisableLinearSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setDisableLinearSpeed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getDisableLinearSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "disableTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getDisableTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setDisableTimeUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getDisableTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getEnabled(), &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "finiteRotationAxis", X3DFieldType::SFVec3f, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getFiniteRotationAxis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setFiniteRotationAxis(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getFiniteRotationAxis(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "fixed", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getFixed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setFixed(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getFixed(), &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "forces", X3DFieldType::MFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getForces());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setForces(std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getForces(), &typeid(MFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geometry", X3DFieldType::MFNode, AccessType::InputOutput, "geometry",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setGeometry(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getGeometry(), &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "inertia", X3DFieldType::SFMatrix3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getInertia());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setInertia(std::any_cast<SFMatrix3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getInertia(),
                  &typeid(SFMatrix3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "linearDampingFactor", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBody>(n).getLinearDampingFactor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setLinearDampingFactor(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getLinearDampingFactor(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "linearVelocity", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getLinearVelocity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setLinearVelocity(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getLinearVelocity(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "mass", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getMass());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setMass(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getMass(), &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "massDensityModel", X3DFieldType::SFNode, AccessType::InputOutput,
        "massDensityModel",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getMassDensityModel());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setMassDensityModel(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getMassDensityModel(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "orientation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setOrientation(std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "position", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getPosition());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setPosition(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getPosition(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "torques", X3DFieldType::MFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getTorques());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setTorques(std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getTorques(), &typeid(MFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "useFiniteRotation", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getUseFiniteRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setUseFiniteRotation(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getUseFiniteRotation(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "useGlobalGravity", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).getUseGlobalGravity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).setUseGlobalGravity(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).getUseGlobalGravity(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBody>(n).X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).X3DBoundedObject::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBody>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBody>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBody>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void RigidBody::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void RigidBody::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesDisableTime(getDisableTime(), nodeTypeName(), getDEF(), out);
}

void RigidBody::checkRangesDisableTime(const SFTime &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{nodeType, defName, "disableTime",
                                  "disableTime below minimum of 0"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createRigidBody() {
  return std::make_shared<RigidBody>();
}

static void cloneFields(const RigidBody &src, RigidBody &dst, Remap &remap) {
  dst.setAngularDampingFactor(src.getAngularDampingFactor());
  dst.setAngularVelocity(src.getAngularVelocity());
  dst.setAutoDamp(src.getAutoDamp());
  dst.setAutoDisable(src.getAutoDisable());
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.setCenterOfMass(src.getCenterOfMass());
  dst.setDisableAngularSpeed(src.getDisableAngularSpeed());
  dst.setDisableLinearSpeed(src.getDisableLinearSpeed());
  dst.setDisableTimeUnchecked(src.getDisableTime());
  dst.setEnabled(src.getEnabled());
  dst.setFiniteRotationAxis(src.getFiniteRotationAxis());
  dst.setFixed(src.getFixed());
  dst.setForces(src.getForces());
  dst.setGeometry(remap(src.getGeometry()));
  dst.setInertia(src.getInertia());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLinearDampingFactor(src.getLinearDampingFactor());
  dst.setLinearVelocity(src.getLinearVelocity());
  dst.setMass(src.getMass());
  dst.setMassDensityModel(remap(src.getMassDensityModel()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOrientation(src.getOrientation());
  dst.setPosition(src.getPosition());
  dst.setTorques(src.getTorques());
  dst.setUseFiniteRotation(src.getUseFiniteRotation());
  dst.setUseGlobalGravity(src.getUseGlobalGravity());
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneRigidBody(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(RigidBody))
    return nullptr;
  auto dst = std::make_shared<RigidBody>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const RigidBody>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
