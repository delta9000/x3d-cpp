#include "x3d/nodes/PlaneSensor.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

PlaneSensor::PlaneSensor() noexcept
    : _axisRotation{getDefaultAxisRotation()},
      _maxPosition{getDefaultMaxPosition()},
      _minPosition{getDefaultMinPosition()}, _offset{getDefaultOffset()},
      _translation_changed{} {}

PlaneSensor::~PlaneSensor() = default;

std::string PlaneSensor::getContainerFieldType() { return "xs:NMTOKEN"; }

SFRotation PlaneSensor::getDefaultAxisRotation() {
  return SFRotation{0, 0, 1, 0};
}

SFVec2f PlaneSensor::getDefaultMaxPosition() { return SFVec2f{-1, -1}; }

SFVec2f PlaneSensor::getDefaultMinPosition() { return SFVec2f{0, 0}; }

SFVec3f PlaneSensor::getDefaultOffset() { return SFVec3f{0, 0, 0}; }

std::string PlaneSensor::nodeTypeName() const { return "PlaneSensor"; }

std::string PlaneSensor::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion PlaneSensor::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &PlaneSensor::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoOffset", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n)
                              .X3DDragSensorNode::getAutoOffset());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DDragSensorNode::setAutoOffset(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n)
                       .X3DDragSensorNode::getAutoOffset(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "axisRotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).getAxisRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).setAxisRotation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).getAxisRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PlaneSensor>(n).X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const PlaneSensor>(n).X3DSensorNode::getDescription(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PlaneSensor>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).X3DSensorNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PlaneSensor>(n).X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).X3DSensorNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isOver", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n)
                              .X3DPointingDeviceSensorNode::getIsOver());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DPointingDeviceSensorNode::emitIsOver(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n)
                       .X3DPointingDeviceSensorNode::getIsOver(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "maxPosition", X3DFieldType::SFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).getMaxPosition());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).setMaxPosition(std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).getMaxPosition(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PlaneSensor>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "minPosition", X3DFieldType::SFVec2f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).getMinPosition());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).setMinPosition(std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).getMinPosition(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "offset", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).getOffset());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).setOffset(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).getOffset(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "trackPoint_changed", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n)
                              .X3DDragSensorNode::getTrackPoint_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DDragSensorNode::emitTrackPoint_changed(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n)
                       .X3DDragSensorNode::getTrackPoint_changed(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "translation_changed", X3DFieldType::SFVec3f, AccessType::OutputOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PlaneSensor>(n).getTranslation_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).emitTranslation_changed(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).getTranslation_changed(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PlaneSensor>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PlaneSensor>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PlaneSensor>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void PlaneSensor::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createPlaneSensor() {
  return std::make_shared<PlaneSensor>();
}

static void cloneFields(const PlaneSensor &src, PlaneSensor &dst,
                        Remap &remap) {
  dst.X3DDragSensorNode::setAutoOffset(src.X3DDragSensorNode::getAutoOffset());
  dst.setAxisRotation(src.getAxisRotation());
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSensorNode::emitIsActive(src.X3DSensorNode::getIsActive());
  dst.X3DPointingDeviceSensorNode::emitIsOver(
      src.X3DPointingDeviceSensorNode::getIsOver());
  dst.setMaxPosition(src.getMaxPosition());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMinPosition(src.getMinPosition());
  dst.setOffset(src.getOffset());
  dst.X3DDragSensorNode::emitTrackPoint_changed(
      src.X3DDragSensorNode::getTrackPoint_changed());
  dst.emitTranslation_changed(src.getTranslation_changed());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode clonePlaneSensor(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(PlaneSensor))
    return nullptr;
  auto dst = std::make_shared<PlaneSensor>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const PlaneSensor>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
