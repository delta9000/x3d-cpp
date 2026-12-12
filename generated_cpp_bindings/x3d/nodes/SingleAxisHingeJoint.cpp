#include "x3d/nodes/SingleAxisHingeJoint.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

SingleAxisHingeJoint::SingleAxisHingeJoint()
    : _anchorPoint{getDefaultAnchorPoint()}, _angle{}, _angleRate{},
      _axis{getDefaultAxis()}, _body1AnchorPoint{}, _body2AnchorPoint{},
      _maxAngle{getDefaultMaxAngle()}, _minAngle{getDefaultMinAngle()},
      _stopBounce{getDefaultStopBounce()},
      _stopErrorCorrection{getDefaultStopErrorCorrection()} {}

SingleAxisHingeJoint::~SingleAxisHingeJoint() = default;

std::string SingleAxisHingeJoint::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFVec3f SingleAxisHingeJoint::getDefaultAnchorPoint() {
  return SFVec3f{0, 0, 0};
}

SFVec3f SingleAxisHingeJoint::getDefaultAxis() { return SFVec3f{0, 1, 0}; }

SFFloat SingleAxisHingeJoint::getDefaultMaxAngle() { return 3.141592653f; }

SFFloat SingleAxisHingeJoint::getDefaultMinAngle() { return -3.141592653f; }

SFFloat SingleAxisHingeJoint::getDefaultStopBounce() { return 0; }

SFFloat SingleAxisHingeJoint::getDefaultStopErrorCorrection() { return 0.8f; }

std::string SingleAxisHingeJoint::nodeTypeName() const {
  return "SingleAxisHingeJoint";
}

std::string SingleAxisHingeJoint::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion SingleAxisHingeJoint::introducedIn() const {
  return X3DVersion{3, 2};
}

const FieldTable &SingleAxisHingeJoint::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "anchorPoint", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).getAnchorPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).setAnchorPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).getAnchorPoint(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "angle", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SingleAxisHingeJoint>(n).getAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).emitAngle(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).getAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "angleRate", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).getAngleRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).emitAngleRate(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).getAngleRate(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SingleAxisHingeJoint>(n).getAxis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).setAxis(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).getAxis(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1", X3DFieldType::SFNode, AccessType::InputOutput, "body1",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SingleAxisHingeJoint>(n)
                              .X3DRigidJointNode::getBody1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DRigidJointNode::setBody1(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n)
                       .X3DRigidJointNode::getBody1(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1AnchorPoint", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).getBody1AnchorPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).emitBody1AnchorPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SingleAxisHingeJoint>(n).getBody1AnchorPoint(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2", X3DFieldType::SFNode, AccessType::InputOutput, "body2",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SingleAxisHingeJoint>(n)
                              .X3DRigidJointNode::getBody2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DRigidJointNode::setBody2(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n)
                       .X3DRigidJointNode::getBody2(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2AnchorPoint", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).getBody2AnchorPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).emitBody2AnchorPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SingleAxisHingeJoint>(n).getBody2AnchorPoint(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "forceOutput", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SingleAxisHingeJoint>(n)
                              .X3DRigidJointNode::getForceOutput());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DRigidJointNode::setForceOutput(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n)
                       .X3DRigidJointNode::getForceOutput(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "maxAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).getMaxAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).setMaxAngle(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).getMaxAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "minAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).getMinAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).setMinAngle(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).getMinAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stopBounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).getStopBounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).setStopBounce(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).getStopBounce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stopErrorCorrection", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).getStopErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).setStopErrorCorrection(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SingleAxisHingeJoint>(n).getStopErrorCorrection(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SingleAxisHingeJoint>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SingleAxisHingeJoint>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void SingleAxisHingeJoint::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createSingleAxisHingeJoint() {
  return std::make_shared<SingleAxisHingeJoint>();
}

static void cloneFields(const SingleAxisHingeJoint &src,
                        SingleAxisHingeJoint &dst, Remap &remap) {
  dst.setAnchorPoint(src.getAnchorPoint());
  dst.emitAngle(src.getAngle());
  dst.emitAngleRate(src.getAngleRate());
  dst.setAxis(src.getAxis());
  dst.X3DRigidJointNode::setBody1(remap(src.X3DRigidJointNode::getBody1()));
  dst.emitBody1AnchorPoint(src.getBody1AnchorPoint());
  dst.X3DRigidJointNode::setBody2(remap(src.X3DRigidJointNode::getBody2()));
  dst.emitBody2AnchorPoint(src.getBody2AnchorPoint());
  dst.X3DRigidJointNode::setForceOutput(
      src.X3DRigidJointNode::getForceOutput());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setMaxAngle(src.getMaxAngle());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMinAngle(src.getMinAngle());
  dst.setStopBounce(src.getStopBounce());
  dst.setStopErrorCorrection(src.getStopErrorCorrection());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneSingleAxisHingeJoint(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(SingleAxisHingeJoint))
    return nullptr;
  auto dst = std::make_shared<SingleAxisHingeJoint>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const SingleAxisHingeJoint>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
