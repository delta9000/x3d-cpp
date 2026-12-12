#include "x3d/nodes/PointPickSensor.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

PointPickSensor::PointPickSensor() : _pickedPoint{} {}

PointPickSensor::~PointPickSensor() = default;

std::string PointPickSensor::getContainerFieldType() { return "xs:NMTOKEN"; }

void PointPickSensor::emitPickedPoint(const MFVec3f &value) {
  _pickedPoint = value;
}

std::string PointPickSensor::nodeTypeName() const { return "PointPickSensor"; }

std::string PointPickSensor::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion PointPickSensor::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &PointPickSensor::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n)
                              .X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n)
                       .X3DSensorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointPickSensor>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const PointPickSensor>(n).X3DSensorNode::getEnabled(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "intersectionType", X3DFieldType::SFString, AccessType::InitializeOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n)
                              .X3DPickSensorNode::getIntersectionType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n)
              .X3DPickSensorNode::setIntersectionTypeUnchecked(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n)
                       .X3DPickSensorNode::getIntersectionType(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointPickSensor>(n).X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const PointPickSensor>(n).X3DSensorNode::getIsActive(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "matchCriterion", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n)
                              .X3DPickSensorNode::getMatchCriterion());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DPickSensorNode::setMatchCriterion(
              std::any_cast<PickSensorMatchCriterionChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const PointPickSensor>(n)
                               .X3DPickSensorNode::getMatchCriterion());
        },

        [](X3DNode &n, const std::string &s) {
          PickSensorMatchCriterionChoices ev;
          if (from_string(s, ev))
            nodeCast<PointPickSensor>(n).X3DPickSensorNode::setMatchCriterion(
                ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n)
                       .X3DPickSensorNode::getMatchCriterion(),
                  &typeid(PickSensorMatchCriterionChoices)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<PickSensorMatchCriterionChoices>::values)});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointPickSensor>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "objectType", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n)
                              .X3DPickSensorNode::getObjectType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DPickSensorNode::setObjectType(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n)
                       .X3DPickSensorNode::getObjectType(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "pickedGeometry", X3DFieldType::MFNode, AccessType::OutputOnly,
        "pickedGeometry",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n)
                              .X3DPickSensorNode::getPickedGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DPickSensorNode::emitPickedGeometry(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n)
                       .X3DPickSensorNode::getPickedGeometry(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "pickedPoint", X3DFieldType::MFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n).getPickedPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).emitPickedPoint(
              std::any_cast<MFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n).getPickedPoint(),
                  &typeid(MFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "pickingGeometry", X3DFieldType::SFNode, AccessType::InputOutput,
        "pickingGeometry",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n)
                              .X3DPickSensorNode::getPickingGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DPickSensorNode::setPickingGeometry(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n)
                       .X3DPickSensorNode::getPickingGeometry(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "pickTarget", X3DFieldType::MFNode, AccessType::InputOutput,
        "pickTarget",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n)
                              .X3DPickSensorNode::getPickTarget());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DPickSensorNode::setPickTarget(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n)
                       .X3DPickSensorNode::getPickTarget(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "sortOrder", X3DFieldType::SFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n)
                              .X3DPickSensorNode::getSortOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DPickSensorNode::setSortOrderUnchecked(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n)
                       .X3DPickSensorNode::getSortOrder(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointPickSensor>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointPickSensor>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointPickSensor>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointPickSensor>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointPickSensor>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void PointPickSensor::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createPointPickSensor() {
  return std::make_shared<PointPickSensor>();
}

static void cloneFields(const PointPickSensor &src, PointPickSensor &dst,
                        Remap &remap) {
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.X3DPickSensorNode::setIntersectionTypeUnchecked(
      src.X3DPickSensorNode::getIntersectionType());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSensorNode::emitIsActive(src.X3DSensorNode::getIsActive());
  dst.X3DPickSensorNode::setMatchCriterion(
      src.X3DPickSensorNode::getMatchCriterion());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DPickSensorNode::setObjectType(src.X3DPickSensorNode::getObjectType());
  dst.X3DPickSensorNode::emitPickedGeometry(
      remap(src.X3DPickSensorNode::getPickedGeometry()));
  dst.emitPickedPoint(src.getPickedPoint());
  dst.X3DPickSensorNode::setPickingGeometry(
      remap(src.X3DPickSensorNode::getPickingGeometry()));
  dst.X3DPickSensorNode::setPickTarget(
      remap(src.X3DPickSensorNode::getPickTarget()));
  dst.X3DPickSensorNode::setSortOrderUnchecked(
      src.X3DPickSensorNode::getSortOrder());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode clonePointPickSensor(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(PointPickSensor))
    return nullptr;
  auto dst = std::make_shared<PointPickSensor>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const PointPickSensor>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
