#include "x3d/nodes/CylinderSensor.hpp"

namespace x3d::nodes {
using namespace x3d::core;

std::string CylinderSensor::nodeTypeName() const { return "CylinderSensor"; }

std::string CylinderSensor::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion CylinderSensor::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &CylinderSensor::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoOffset", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const CylinderSensor &>(n)
                              .X3DDragSensorNode::getAutoOffset());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DDragSensorNode::setAutoOffset(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n)
                       .X3DDragSensorNode::getAutoOffset(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "axisRotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).getAxisRotation());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).setAxisRotation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).getAxisRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const CylinderSensor &>(n)
                              .X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n)
                       .X3DSensorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "diskAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).getDiskAngle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).setDiskAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).getDiskAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(dynamic_cast<const CylinderSensor &>(n)
                                        .X3DSensorNode::getEnabled());
                  },

                  [](X3DNode &n, const std::any &v) {
                    dynamic_cast<CylinderSensor &>(n).X3DSensorNode::setEnabled(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&dynamic_cast<const CylinderSensor &>(n)
                                 .X3DSensorNode::getEnabled(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const CylinderSensor &>(n)
                              .X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n)
                       .X3DSensorNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isOver", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const CylinderSensor &>(n)
                              .X3DPointingDeviceSensorNode::getIsOver());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n)
              .X3DPointingDeviceSensorNode::emitIsOver(
                  std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n)
                       .X3DPointingDeviceSensorNode::getIsOver(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "maxAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).getMaxAngle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).setMaxAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).getMaxAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const CylinderSensor &>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "minAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).getMinAngle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).setMinAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).getMinAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "offset", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const CylinderSensor &>(n).getOffset());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).setOffset(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).getOffset(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rotation_changed", X3DFieldType::SFRotation, AccessType::OutputOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).getRotation_changed());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).emitRotation_changed(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const CylinderSensor &>(n).getRotation_changed(),
              &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "trackPoint_changed", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const CylinderSensor &>(n)
                              .X3DDragSensorNode::getTrackPoint_changed());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n)
              .X3DDragSensorNode::emitTrackPoint_changed(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n)
                       .X3DDragSensorNode::getTrackPoint_changed(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const CylinderSensor &>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<CylinderSensor &>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const CylinderSensor &>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void CylinderSensor::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void CylinderSensor::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesDiskAngle(getDiskAngle(), nodeTypeName(), getDEF(), out);

  checkRangesMaxAngle(getMaxAngle(), nodeTypeName(), getDEF(), out);

  checkRangesMinAngle(getMinAngle(), nodeTypeName(), getDEF(), out);
}

void CylinderSensor::checkRangesDiskAngle(const SFFloat &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "diskAngle",
                                  "diskAngle below minimum of 0"});
  if (value > 1.5708f)
    out.push_back(RangeDiagnostic{nodeType, defName, "diskAngle",
                                  "diskAngle above maximum of 1.5708"});
}

void CylinderSensor::checkRangesMaxAngle(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out) {
  if (value <= -6.2832f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "maxAngle",
                        "maxAngle not above exclusive minimum of -6.2832"});
  if (value >= 6.2832f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "maxAngle",
                        "maxAngle not below exclusive maximum of 6.2832"});
}

void CylinderSensor::checkRangesMinAngle(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out) {
  if (value <= -6.2832f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "minAngle",
                        "minAngle not above exclusive minimum of -6.2832"});
  if (value >= 6.2832f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "minAngle",
                        "minAngle not below exclusive maximum of 6.2832"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCylinderSensor() {
  return std::make_shared<CylinderSensor>();
}
} // namespace factory_detail

} // namespace x3d::nodes
