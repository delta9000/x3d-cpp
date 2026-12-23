#include "x3d/nodes/RigidBodyCollection.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

RigidBodyCollection::RigidBodyCollection() noexcept
    : _autoDisable{getDefaultAutoDisable()}, _bodies{},
      _collider{getDefaultCollider()},
      _constantForceMix{getDefaultConstantForceMix()},
      _contactSurfaceThickness{getDefaultContactSurfaceThickness()},
      _disableAngularSpeed{getDefaultDisableAngularSpeed()},
      _disableLinearSpeed{getDefaultDisableLinearSpeed()},
      _disableTime{getDefaultDisableTime()}, _enabled{getDefaultEnabled()},
      _errorCorrection{getDefaultErrorCorrection()},
      _gravity{getDefaultGravity()}, _iterations{getDefaultIterations()},
      _joints{}, _maxCorrectionSpeed{getDefaultMaxCorrectionSpeed()},
      _preferAccuracy{getDefaultPreferAccuracy()} {}

RigidBodyCollection::~RigidBodyCollection() {
  releaseNodeRefs(_bodies);
  releaseNodeRefs(_collider);
  releaseNodeRefs(_joints);
}

std::string RigidBodyCollection::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFBool RigidBodyCollection::getDefaultAutoDisable() { return false; }

const std::vector<std::string> &
RigidBodyCollection::acceptableBodiesNodeTypes() {
  static const std::vector<std::string> types = {"RigidBody"};
  return types;
}

void RigidBodyCollection::setBodies(const MFNode &value) { _bodies = value; }

void RigidBodyCollection::setBodies(MFNode &&value) {
  _bodies = std::move(value);
}

SFNode RigidBodyCollection::getDefaultCollider() { return nullptr; }

const std::vector<std::string> &
RigidBodyCollection::acceptableColliderNodeTypes() {
  static const std::vector<std::string> types = {"CollisionCollection"};
  return types;
}

void RigidBodyCollection::setColliderUnchecked(const SFNode &value) {
  _collider = value;
}

SFFloat RigidBodyCollection::getDefaultConstantForceMix() { return 0.0001f; }

SFFloat RigidBodyCollection::getDefaultContactSurfaceThickness() { return 0; }

SFFloat RigidBodyCollection::getDefaultDisableAngularSpeed() { return 0; }

SFFloat RigidBodyCollection::getDefaultDisableLinearSpeed() { return 0; }

SFTime RigidBodyCollection::getDefaultDisableTime() { return 0; }

void RigidBodyCollection::validateDisableTime(const SFTime &value) {
  if (value < 0)
    throw std::out_of_range("disableTime must be at least 0");
}

void RigidBodyCollection::setDisableTime(const SFTime &value) {
  validateDisableTime(value);
  setDisableTimeUnchecked(value);
}

void RigidBodyCollection::setDisableTimeUnchecked(const SFTime &value) {
  _disableTime = value;
}

void RigidBodyCollection::setDisableTime(SFTime &&value) {
  validateDisableTime(value);
  _disableTime = std::move(value);
}

SFBool RigidBodyCollection::getDefaultEnabled() { return true; }

SFFloat RigidBodyCollection::getDefaultErrorCorrection() { return 0.8f; }

SFVec3f RigidBodyCollection::getDefaultGravity() {
  return SFVec3f{0, -9.8f, 0};
}

SFInt32 RigidBodyCollection::getDefaultIterations() { return 10; }

const std::vector<std::string> &
RigidBodyCollection::acceptableJointsNodeTypes() {
  static const std::vector<std::string> types = {"X3DRigidJointNode"};
  return types;
}

void RigidBodyCollection::setJoints(const MFNode &value) { _joints = value; }

void RigidBodyCollection::setJoints(MFNode &&value) {
  _joints = std::move(value);
}

SFFloat RigidBodyCollection::getDefaultMaxCorrectionSpeed() { return -1; }

SFBool RigidBodyCollection::getDefaultPreferAccuracy() { return false; }

const std::vector<std::string> &
RigidBodyCollection::acceptableSet_contactsNodeTypes() {
  static const std::vector<std::string> types = {"Contact"};
  return types;
}

void RigidBodyCollection::onSet_contacts(const MFNode &value) {
  if (_onSet_contactsHandler)
    _onSet_contactsHandler(value);
}

void RigidBodyCollection::setOnSet_contactsHandler(
    std::function<void(const MFNode &)> handler) {
  _onSet_contactsHandler = std::move(handler);
}

std::string RigidBodyCollection::nodeTypeName() const {
  return "RigidBodyCollection";
}

std::string RigidBodyCollection::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion RigidBodyCollection::introducedIn() const {
  return X3DVersion{3, 2};
}

const FieldTable &RigidBodyCollection::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoDisable", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).getAutoDisable());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setAutoDisable(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getAutoDisable(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBodyCollection>(n)
                              .X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n)
              .X3DBoundedObject::setBboxCenterUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n)
                       .X3DBoundedObject::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBodyCollection>(n)
                              .X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n)
                       .X3DBoundedObject::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBodyCollection>(n)
                              .X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n)
              .X3DBoundedObject::setBboxSizeUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n)
                       .X3DBoundedObject::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bodies", X3DFieldType::MFNode, AccessType::InputOutput, "bodies",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBodyCollection>(n).getBodies());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setBodies(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getBodies(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "collider", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "collider",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBodyCollection>(n).getCollider());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setColliderUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getCollider(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "constantForceMix", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).getConstantForceMix());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setConstantForceMix(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getConstantForceMix(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"contactSurfaceThickness", X3DFieldType::SFFloat,
                  AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const RigidBodyCollection>(n)
                                        .getContactSurfaceThickness());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<RigidBodyCollection>(n).setContactSurfaceThickness(
                        std::any_cast<SFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const RigidBodyCollection>(n)
                                 .getContactSurfaceThickness(),
                            &typeid(SFFloat)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "disableAngularSpeed", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).getDisableAngularSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setDisableAngularSpeed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const RigidBodyCollection>(n).getDisableAngularSpeed(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "disableLinearSpeed", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).getDisableLinearSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setDisableLinearSpeed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const RigidBodyCollection>(n).getDisableLinearSpeed(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "disableTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).getDisableTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setDisableTimeUnchecked(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getDisableTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBodyCollection>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "errorCorrection", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).getErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setErrorCorrection(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "gravity", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBodyCollection>(n).getGravity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setGravity(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getGravity(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "iterations", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).getIterations());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setIterations(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getIterations(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "joints", X3DFieldType::MFNode, AccessType::InputOutput, "joints",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBodyCollection>(n).getJoints());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setJoints(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getJoints(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "maxCorrectionSpeed", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).getMaxCorrectionSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setMaxCorrectionSpeed(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const RigidBodyCollection>(n).getMaxCorrectionSpeed(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const RigidBodyCollection>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "preferAccuracy", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).getPreferAccuracy());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).setPreferAccuracy(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).getPreferAccuracy(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{"set_contacts", X3DFieldType::MFNode,
                          AccessType::InputOnly, "set_contacts",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<RigidBodyCollection>(n).onSet_contacts(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RigidBodyCollection>(n)
                              .X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n)
                       .X3DBoundedObject::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RigidBodyCollection>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RigidBodyCollection>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RigidBodyCollection>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void RigidBodyCollection::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void RigidBodyCollection::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesDisableTime(getDisableTime(), nodeTypeName(), getDEF(), out);
}

void RigidBodyCollection::checkRangesDisableTime(
    const SFTime &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "disableTime",
        x3d::core::rangeDetail("disableTime", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createRigidBodyCollection() {
  return std::make_shared<RigidBodyCollection>();
}

static void cloneFields(const RigidBodyCollection &src,
                        RigidBodyCollection &dst, Remap &remap) {
  dst.setAutoDisable(src.getAutoDisable());
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.setBodies(remap(src.getBodies()));
  dst.setColliderUnchecked(remap(src.getCollider()));
  dst.setConstantForceMix(src.getConstantForceMix());
  dst.setContactSurfaceThickness(src.getContactSurfaceThickness());
  dst.setDisableAngularSpeed(src.getDisableAngularSpeed());
  dst.setDisableLinearSpeed(src.getDisableLinearSpeed());
  dst.setDisableTimeUnchecked(src.getDisableTime());
  dst.setEnabled(src.getEnabled());
  dst.setErrorCorrection(src.getErrorCorrection());
  dst.setGravity(src.getGravity());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setIterations(src.getIterations());
  dst.setJoints(remap(src.getJoints()));
  dst.setMaxCorrectionSpeed(src.getMaxCorrectionSpeed());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setPreferAccuracy(src.getPreferAccuracy());
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneRigidBodyCollection(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(RigidBodyCollection))
    return nullptr;
  auto dst = std::make_shared<RigidBodyCollection>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const RigidBodyCollection>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
