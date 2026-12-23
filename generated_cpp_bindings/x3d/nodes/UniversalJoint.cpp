#include "x3d/nodes/UniversalJoint.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>

namespace x3d::nodes {
using namespace x3d::core;

UniversalJoint::UniversalJoint()
    : _anchorPoint{getDefaultAnchorPoint()}, _axis1{getDefaultAxis1()},
      _axis2{getDefaultAxis2()}, _body1AnchorPoint{}, _body1Axis{},
      _body2AnchorPoint{}, _body2Axis{}, _stop1Bounce{getDefaultStop1Bounce()},
      _stop1ErrorCorrection{getDefaultStop1ErrorCorrection()},
      _stop2Bounce{getDefaultStop2Bounce()},
      _stop2ErrorCorrection{getDefaultStop2ErrorCorrection()} {}

UniversalJoint::~UniversalJoint() = default;

std::string UniversalJoint::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f UniversalJoint::getDefaultAnchorPoint() { return SFVec3f{0, 0, 0}; }

SFVec3f UniversalJoint::getDefaultAxis1() { return SFVec3f{1, 0, 0}; }

SFVec3f UniversalJoint::getDefaultAxis2() { return SFVec3f{0, 1, 0}; }

SFFloat UniversalJoint::getDefaultStop1Bounce() { return 0; }

void UniversalJoint::validateStop1Bounce(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("stop1Bounce must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("stop1Bounce must be at most 1");
}

void UniversalJoint::setStop1Bounce(const SFFloat &value) {
  validateStop1Bounce(value);
  setStop1BounceUnchecked(value);
}

void UniversalJoint::setStop1BounceUnchecked(const SFFloat &value) {
  _stop1Bounce = value;
}

SFFloat UniversalJoint::getDefaultStop1ErrorCorrection() { return 0.8f; }

void UniversalJoint::validateStop1ErrorCorrection(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("stop1ErrorCorrection must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("stop1ErrorCorrection must be at most 1");
}

void UniversalJoint::setStop1ErrorCorrection(const SFFloat &value) {
  validateStop1ErrorCorrection(value);
  setStop1ErrorCorrectionUnchecked(value);
}

void UniversalJoint::setStop1ErrorCorrectionUnchecked(const SFFloat &value) {
  _stop1ErrorCorrection = value;
}

SFFloat UniversalJoint::getDefaultStop2Bounce() { return 0; }

void UniversalJoint::validateStop2Bounce(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("stop2Bounce must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("stop2Bounce must be at most 1");
}

void UniversalJoint::setStop2Bounce(const SFFloat &value) {
  validateStop2Bounce(value);
  setStop2BounceUnchecked(value);
}

void UniversalJoint::setStop2BounceUnchecked(const SFFloat &value) {
  _stop2Bounce = value;
}

SFFloat UniversalJoint::getDefaultStop2ErrorCorrection() { return 0.8f; }

void UniversalJoint::validateStop2ErrorCorrection(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("stop2ErrorCorrection must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("stop2ErrorCorrection must be at most 1");
}

void UniversalJoint::setStop2ErrorCorrection(const SFFloat &value) {
  validateStop2ErrorCorrection(value);
  setStop2ErrorCorrectionUnchecked(value);
}

void UniversalJoint::setStop2ErrorCorrectionUnchecked(const SFFloat &value) {
  _stop2ErrorCorrection = value;
}

std::string UniversalJoint::nodeTypeName() const { return "UniversalJoint"; }

std::string UniversalJoint::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion UniversalJoint::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &UniversalJoint::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "anchorPoint", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).getAnchorPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).setAnchorPoint(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getAnchorPoint(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis1", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).getAxis1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).setAxis1(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getAxis1(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "axis2", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).getAxis2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).setAxis2(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getAxis2(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1", X3DFieldType::SFNode, AccessType::InputOutput, "body1",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UniversalJoint>(n).X3DRigidJointNode::getBody1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DRigidJointNode::setBody1(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const UniversalJoint>(n).X3DRigidJointNode::getBody1(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1AnchorPoint", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UniversalJoint>(n).getBody1AnchorPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).emitBody1AnchorPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getBody1AnchorPoint(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1Axis", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).getBody1Axis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).emitBody1Axis(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getBody1Axis(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2", X3DFieldType::SFNode, AccessType::InputOutput, "body2",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UniversalJoint>(n).X3DRigidJointNode::getBody2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DRigidJointNode::setBody2(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const UniversalJoint>(n).X3DRigidJointNode::getBody2(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2AnchorPoint", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UniversalJoint>(n).getBody2AnchorPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).emitBody2AnchorPoint(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getBody2AnchorPoint(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2Axis", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).getBody2Axis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).emitBody2Axis(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getBody2Axis(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "forceOutput", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n)
                              .X3DRigidJointNode::getForceOutput());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DRigidJointNode::setForceOutput(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n)
                       .X3DRigidJointNode::getForceOutput(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UniversalJoint>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop1Bounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).getStop1Bounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).setStop1BounceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getStop1Bounce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop1ErrorCorrection", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UniversalJoint>(n).getStop1ErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).setStop1ErrorCorrectionUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getStop1ErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop2Bounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).getStop2Bounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).setStop2BounceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getStop2Bounce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stop2ErrorCorrection", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UniversalJoint>(n).getStop2ErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).setStop2ErrorCorrectionUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).getStop2ErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UniversalJoint>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const UniversalJoint>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const UniversalJoint>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<UniversalJoint>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const UniversalJoint>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void UniversalJoint::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void UniversalJoint::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesStop1Bounce(getStop1Bounce(), nodeTypeName(), getDEF(), out);

  checkRangesStop1ErrorCorrection(getStop1ErrorCorrection(), nodeTypeName(),
                                  getDEF(), out);

  checkRangesStop2Bounce(getStop2Bounce(), nodeTypeName(), getDEF(), out);

  checkRangesStop2ErrorCorrection(getStop2ErrorCorrection(), nodeTypeName(),
                                  getDEF(), out);
}

void UniversalJoint::checkRangesStop1Bounce(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "stop1Bounce",
        x3d::core::rangeDetail("stop1Bounce", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "stop1Bounce",
        x3d::core::rangeDetail("stop1Bounce", value, "must be at most 1")});
}

void UniversalJoint::checkRangesStop1ErrorCorrection(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "stop1ErrorCorrection",
                        x3d::core::rangeDetail("stop1ErrorCorrection", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "stop1ErrorCorrection",
                        x3d::core::rangeDetail("stop1ErrorCorrection", value,
                                               "must be at most 1")});
}

void UniversalJoint::checkRangesStop2Bounce(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "stop2Bounce",
        x3d::core::rangeDetail("stop2Bounce", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "stop2Bounce",
        x3d::core::rangeDetail("stop2Bounce", value, "must be at most 1")});
}

void UniversalJoint::checkRangesStop2ErrorCorrection(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "stop2ErrorCorrection",
                        x3d::core::rangeDetail("stop2ErrorCorrection", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "stop2ErrorCorrection",
                        x3d::core::rangeDetail("stop2ErrorCorrection", value,
                                               "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createUniversalJoint() {
  return std::make_shared<UniversalJoint>();
}

static void cloneFields(const UniversalJoint &src, UniversalJoint &dst,
                        Remap &remap) {
  dst.setAnchorPoint(src.getAnchorPoint());
  dst.setAxis1(src.getAxis1());
  dst.setAxis2(src.getAxis2());
  dst.X3DRigidJointNode::setBody1(remap(src.X3DRigidJointNode::getBody1()));
  dst.emitBody1AnchorPoint(src.getBody1AnchorPoint());
  dst.emitBody1Axis(src.getBody1Axis());
  dst.X3DRigidJointNode::setBody2(remap(src.X3DRigidJointNode::getBody2()));
  dst.emitBody2AnchorPoint(src.getBody2AnchorPoint());
  dst.emitBody2Axis(src.getBody2Axis());
  dst.X3DRigidJointNode::shareForceOutput(src);
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setStop1BounceUnchecked(src.getStop1Bounce());
  dst.setStop1ErrorCorrectionUnchecked(src.getStop1ErrorCorrection());
  dst.setStop2BounceUnchecked(src.getStop2Bounce());
  dst.setStop2ErrorCorrectionUnchecked(src.getStop2ErrorCorrection());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneUniversalJoint(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(UniversalJoint))
    return nullptr;
  auto dst = std::make_shared<UniversalJoint>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const UniversalJoint>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
