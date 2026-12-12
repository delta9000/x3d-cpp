#include "x3d/nodes/GeoTouchSensor.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

GeoTouchSensor::GeoTouchSensor()
    : _geoOrigin{getDefaultGeoOrigin()}, _geoSystem{getDefaultGeoSystem()},
      _hitGeoCoord_changed{}, _hitNormal_changed{}, _hitPoint_changed{},
      _hitTexCoord_changed{} {}

GeoTouchSensor::~GeoTouchSensor() { releaseNodeRefs(_geoOrigin); }

std::string GeoTouchSensor::getContainerFieldType() { return "xs:NMTOKEN"; }

SFNode GeoTouchSensor::getDefaultGeoOrigin() { return nullptr; }

const std::vector<std::string> &GeoTouchSensor::acceptableGeoOriginNodeTypes() {
  static const std::vector<std::string> types = {"GeoOrigin"};
  return types;
}

void GeoTouchSensor::setGeoOriginUnchecked(const SFNode &value) {
  _geoOrigin = value;
}

MFString GeoTouchSensor::getDefaultGeoSystem() {
  return std::vector<std::string>{"GD", "WE"};
}

void GeoTouchSensor::setGeoSystemUnchecked(const MFString &value) {
  _geoSystem = value;
}

std::string GeoTouchSensor::nodeTypeName() const { return "GeoTouchSensor"; }

std::string GeoTouchSensor::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion GeoTouchSensor::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &GeoTouchSensor::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoTouchSensor>(n)
                              .X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n)
                       .X3DSensorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoTouchSensor>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const GeoTouchSensor>(n).X3DSensorNode::getEnabled(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoOrigin", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "geoOrigin",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoTouchSensor>(n).getGeoOrigin());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).setGeoOriginUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).getGeoOrigin(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geoSystem", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoTouchSensor>(n).getGeoSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).setGeoSystemUnchecked(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).getGeoSystem(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "hitGeoCoord_changed", X3DFieldType::SFVec3d, AccessType::OutputOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoTouchSensor>(n).getHitGeoCoord_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).emitHitGeoCoord_changed(
              std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).getHitGeoCoord_changed(),
                  &typeid(SFVec3d)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "hitNormal_changed", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoTouchSensor>(n).getHitNormal_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).emitHitNormal_changed(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).getHitNormal_changed(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "hitPoint_changed", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoTouchSensor>(n).getHitPoint_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).emitHitPoint_changed(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).getHitPoint_changed(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "hitTexCoord_changed", X3DFieldType::SFVec2f, AccessType::OutputOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoTouchSensor>(n).getHitTexCoord_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).emitHitTexCoord_changed(
              std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).getHitTexCoord_changed(),
                  &typeid(SFVec2f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoTouchSensor>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoTouchSensor>(n).X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const GeoTouchSensor>(n).X3DSensorNode::getIsActive(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isOver", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoTouchSensor>(n)
                              .X3DPointingDeviceSensorNode::getIsOver());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DPointingDeviceSensorNode::emitIsOver(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n)
                       .X3DPointingDeviceSensorNode::getIsOver(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoTouchSensor>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "touchTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoTouchSensor>(n)
                              .X3DTouchSensorNode::getTouchTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DTouchSensorNode::emitTouchTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n)
                       .X3DTouchSensorNode::getTouchTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoTouchSensor>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoTouchSensor>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoTouchSensor>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoTouchSensor>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoTouchSensor>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoTouchSensor>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoTouchSensor>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void GeoTouchSensor::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createGeoTouchSensor() {
  return std::make_shared<GeoTouchSensor>();
}

static void cloneFields(const GeoTouchSensor &src, GeoTouchSensor &dst,
                        Remap &remap) {
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.setGeoOriginUnchecked(remap(src.getGeoOrigin()));
  dst.setGeoSystemUnchecked(src.getGeoSystem());
  dst.emitHitGeoCoord_changed(src.getHitGeoCoord_changed());
  dst.emitHitNormal_changed(src.getHitNormal_changed());
  dst.emitHitPoint_changed(src.getHitPoint_changed());
  dst.emitHitTexCoord_changed(src.getHitTexCoord_changed());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSensorNode::emitIsActive(src.X3DSensorNode::getIsActive());
  dst.X3DPointingDeviceSensorNode::emitIsOver(
      src.X3DPointingDeviceSensorNode::getIsOver());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DTouchSensorNode::emitTouchTime(src.X3DTouchSensorNode::getTouchTime());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneGeoTouchSensor(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(GeoTouchSensor))
    return nullptr;
  auto dst = std::make_shared<GeoTouchSensor>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const GeoTouchSensor>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
