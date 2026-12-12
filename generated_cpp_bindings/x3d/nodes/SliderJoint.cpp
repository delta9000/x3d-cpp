#include "x3d/nodes/SliderJoint.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

SliderJoint::SliderJoint()
    : _axis{getDefaultAxis()}, _maxSeparation{getDefaultMaxSeparation()},
      _minSeparation{getDefaultMinSeparation()}, _separation{},
      _separationRate{}, _sliderForce{getDefaultSliderForce()},
      _stopBounce{getDefaultStopBounce()},
      _stopErrorCorrection{getDefaultStopErrorCorrection()} {}

SliderJoint::~SliderJoint() = default;

std::string SliderJoint::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f SliderJoint::getDefaultAxis() { return SFVec3f{0, 1, 0}; }

SFFloat SliderJoint::getDefaultMaxSeparation() { return 1; }

SFFloat SliderJoint::getDefaultMinSeparation() { return 0; }

SFFloat SliderJoint::getDefaultSliderForce() { return 0; }

SFFloat SliderJoint::getDefaultStopBounce() { return 0; }

SFFloat SliderJoint::getDefaultStopErrorCorrection() { return 1; }

std::string SliderJoint::nodeTypeName() const { return "SliderJoint"; }

std::string SliderJoint::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion SliderJoint::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &SliderJoint::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "axis", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).getAxis());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).setAxis(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).getAxis(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body1", X3DFieldType::SFNode, AccessType::InputOutput, "body1",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SliderJoint>(n).X3DRigidJointNode::getBody1());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DRigidJointNode::setBody1(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).X3DRigidJointNode::getBody1(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "body2", X3DFieldType::SFNode, AccessType::InputOutput, "body2",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SliderJoint>(n).X3DRigidJointNode::getBody2());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DRigidJointNode::setBody2(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).X3DRigidJointNode::getBody2(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "forceOutput", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n)
                              .X3DRigidJointNode::getForceOutput());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DRigidJointNode::setForceOutput(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n)
                       .X3DRigidJointNode::getForceOutput(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "maxSeparation", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).getMaxSeparation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).setMaxSeparation(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).getMaxSeparation(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SliderJoint>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "minSeparation", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).getMinSeparation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).setMinSeparation(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).getMinSeparation(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "separation", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).getSeparation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).emitSeparation(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).getSeparation(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "separationRate", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).getSeparationRate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).emitSeparationRate(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).getSeparationRate(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "sliderForce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).getSliderForce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).setSliderForce(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).getSliderForce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stopBounce", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).getStopBounce());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).setStopBounce(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).getStopBounce(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "stopErrorCorrection", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SliderJoint>(n).getStopErrorCorrection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).setStopErrorCorrection(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).getStopErrorCorrection(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SliderJoint>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SliderJoint>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SliderJoint>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void SliderJoint::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createSliderJoint() {
  return std::make_shared<SliderJoint>();
}

static void cloneFields(const SliderJoint &src, SliderJoint &dst,
                        Remap &remap) {
  dst.setAxis(src.getAxis());
  dst.X3DRigidJointNode::setBody1(remap(src.X3DRigidJointNode::getBody1()));
  dst.X3DRigidJointNode::setBody2(remap(src.X3DRigidJointNode::getBody2()));
  dst.X3DRigidJointNode::setForceOutput(
      src.X3DRigidJointNode::getForceOutput());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setMaxSeparation(src.getMaxSeparation());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMinSeparation(src.getMinSeparation());
  dst.emitSeparation(src.getSeparation());
  dst.emitSeparationRate(src.getSeparationRate());
  dst.setSliderForce(src.getSliderForce());
  dst.setStopBounce(src.getStopBounce());
  dst.setStopErrorCorrection(src.getStopErrorCorrection());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneSliderJoint(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(SliderJoint))
    return nullptr;
  auto dst = std::make_shared<SliderJoint>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const SliderJoint>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
