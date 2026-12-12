#include "x3d/nodes/TransformSensor.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

TransformSensor::TransformSensor() noexcept
    : _center{getDefaultCenter()}, _enterTime{-1.0}, _exitTime{-1.0},
      _orientation_changed{SFRotation{0, 0, 1, 0}}, _position_changed{},
      _targetObject{getDefaultTargetObject()} {}

TransformSensor::~TransformSensor() { releaseNodeRefs(_targetObject); }

std::string TransformSensor::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f TransformSensor::getDefaultCenter() { return SFVec3f{0, 0, 0}; }

SFNode TransformSensor::getDefaultTargetObject() { return nullptr; }

const std::vector<std::string> &
TransformSensor::acceptableTargetObjectNodeTypes() {
  static const std::vector<std::string> types = {"X3DGroupingNode",
                                                 "X3DShapeNode"};
  return types;
}

void TransformSensor::setTargetObject(const SFNode &value) {
  _targetObject = value;
}

void TransformSensor::setTargetObject(SFNode &&value) {
  _targetObject = std::move(value);
}

std::string TransformSensor::nodeTypeName() const { return "TransformSensor"; }

std::string TransformSensor::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TransformSensor::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &TransformSensor::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransformSensor>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).setCenter(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).getCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransformSensor>(n)
                              .X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n)
                       .X3DSensorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransformSensor>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TransformSensor>(n).X3DSensorNode::getEnabled(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enterTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransformSensor>(n).getEnterTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).emitEnterTime(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).getEnterTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "exitTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransformSensor>(n).getExitTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).emitExitTime(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).getExitTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransformSensor>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransformSensor>(n).X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TransformSensor>(n).X3DSensorNode::getIsActive(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransformSensor>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "orientation_changed", X3DFieldType::SFRotation, AccessType::OutputOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransformSensor>(n).getOrientation_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).emitOrientation_changed(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).getOrientation_changed(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "position_changed", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransformSensor>(n).getPosition_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).emitPosition_changed(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).getPosition_changed(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"size", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const TransformSensor>(n)
                                        .X3DEnvironmentalSensorNode::getSize());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<TransformSensor>(n)
                        .X3DEnvironmentalSensorNode::setSizeUnchecked(
                            std::any_cast<SFVec3f>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const TransformSensor>(n)
                                 .X3DEnvironmentalSensorNode::getSize(),
                            &typeid(SFVec3f)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "targetObject", X3DFieldType::SFNode, AccessType::InputOutput,
        "targetObject",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransformSensor>(n).getTargetObject());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).setTargetObject(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).getTargetObject(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransformSensor>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransformSensor>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransformSensor>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TransformSensor>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TransformSensor>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TransformSensor>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TransformSensor>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TransformSensor::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void TransformSensor::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DEnvironmentalSensorNode::checkRangesSize(
      X3DEnvironmentalSensorNode::getSize(), nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTransformSensor() {
  return std::make_shared<TransformSensor>();
}

static void cloneFields(const TransformSensor &src, TransformSensor &dst,
                        Remap &remap) {
  dst.setCenter(src.getCenter());
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.emitEnterTime(src.getEnterTime());
  dst.emitExitTime(src.getExitTime());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSensorNode::emitIsActive(src.X3DSensorNode::getIsActive());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitOrientation_changed(src.getOrientation_changed());
  dst.emitPosition_changed(src.getPosition_changed());
  dst.X3DEnvironmentalSensorNode::setSizeUnchecked(
      src.X3DEnvironmentalSensorNode::getSize());
  dst.setTargetObject(remap(src.getTargetObject()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTransformSensor(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TransformSensor))
    return nullptr;
  auto dst = std::make_shared<TransformSensor>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TransformSensor>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
