#include "x3d/nodes/GeoProximitySensor.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

GeoProximitySensor::GeoProximitySensor()
    : _center{getDefaultCenter()}, _centerOfRotation_changed{},
      _enterTime{-1.0}, _exitTime{-1.0}, _geoCenter{getDefaultGeoCenter()},
      _geoCoord_changed{}, _geoOrigin{getDefaultGeoOrigin()},
      _geoSystem{getDefaultGeoSystem()},
      _orientation_changed{SFRotation{0, 0, 1, 0}}, _position_changed{} {}

GeoProximitySensor::~GeoProximitySensor() { releaseNodeRefs(_geoOrigin); }

std::string GeoProximitySensor::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3d GeoProximitySensor::getDefaultCenter() { return SFVec3d{0, 0, 0}; }

SFVec3d GeoProximitySensor::getDefaultGeoCenter() { return SFVec3d{0, 0, 0}; }

SFNode GeoProximitySensor::getDefaultGeoOrigin() { return nullptr; }

const std::vector<std::string> &
GeoProximitySensor::acceptableGeoOriginNodeTypes() {
  static const std::vector<std::string> types = {"GeoOrigin"};
  return types;
}

void GeoProximitySensor::setGeoOriginUnchecked(const SFNode &value) {
  _geoOrigin = value;
}

MFString GeoProximitySensor::getDefaultGeoSystem() {
  return std::vector<std::string>{"GD", "WE"};
}

void GeoProximitySensor::setGeoSystemUnchecked(const MFString &value) {
  _geoSystem = value;
}

std::string GeoProximitySensor::nodeTypeName() const {
  return "GeoProximitySensor";
}

std::string GeoProximitySensor::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion GeoProximitySensor::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &GeoProximitySensor::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3d, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoProximitySensor>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).setCenter(std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).getCenter(),
                  &typeid(SFVec3d)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "centerOfRotation_changed", X3DFieldType::SFVec3f,
        AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoProximitySensor>(n)
                              .getCenterOfRotation_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).emitCenterOfRotation_changed(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n)
                       .getCenterOfRotation_changed(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoProximitySensor>(n)
                              .X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n)
                       .X3DSensorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const GeoProximitySensor>(n)
                                        .X3DSensorNode::getEnabled());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<GeoProximitySensor>(n).X3DSensorNode::setEnabled(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const GeoProximitySensor>(n)
                                 .X3DSensorNode::getEnabled(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enterTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoProximitySensor>(n).getEnterTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).emitEnterTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).getEnterTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "exitTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoProximitySensor>(n).getExitTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).emitExitTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).getExitTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geoCenter", X3DFieldType::SFVec3d, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoProximitySensor>(n).getGeoCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).setGeoCenter(
              std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).getGeoCenter(),
                  &typeid(SFVec3d)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geoCoord_changed", X3DFieldType::SFVec3d, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).getGeoCoord_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).emitGeoCoord_changed(
              std::any_cast<SFVec3d>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).getGeoCoord_changed(),
                  &typeid(SFVec3d)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geoOrigin", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "geoOrigin",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoProximitySensor>(n).getGeoOrigin());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).setGeoOriginUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).getGeoOrigin(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "geoSystem", X3DFieldType::MFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const GeoProximitySensor>(n).getGeoSystem());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).setGeoSystemUnchecked(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).getGeoSystem(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const GeoProximitySensor>(n)
                                        .X3DSensorNode::getIsActive());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<GeoProximitySensor>(n).X3DSensorNode::emitIsActive(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const GeoProximitySensor>(n)
                                 .X3DSensorNode::getIsActive(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "orientation_changed", X3DFieldType::SFRotation, AccessType::OutputOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).getOrientation_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).emitOrientation_changed(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const GeoProximitySensor>(n).getOrientation_changed(),
              &typeid(SFRotation)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "position_changed", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).getPosition_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).emitPosition_changed(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).getPosition_changed(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"size", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const GeoProximitySensor>(n)
                                        .X3DEnvironmentalSensorNode::getSize());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<GeoProximitySensor>(n)
                        .X3DEnvironmentalSensorNode::setSizeUnchecked(
                            std::any_cast<SFVec3f>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const GeoProximitySensor>(n)
                                 .X3DEnvironmentalSensorNode::getSize(),
                            &typeid(SFVec3f)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const GeoProximitySensor>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<GeoProximitySensor>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const GeoProximitySensor>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void GeoProximitySensor::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void GeoProximitySensor::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DEnvironmentalSensorNode::checkRangesSize(
      X3DEnvironmentalSensorNode::getSize(), nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createGeoProximitySensor() {
  return std::make_shared<GeoProximitySensor>();
}

static void cloneFields(const GeoProximitySensor &src, GeoProximitySensor &dst,
                        Remap &remap) {
  dst.setCenter(src.getCenter());
  dst.emitCenterOfRotation_changed(src.getCenterOfRotation_changed());
  dst.X3DSensorNode::setDescription(src.X3DSensorNode::getDescription());
  dst.X3DSensorNode::setEnabled(src.X3DSensorNode::getEnabled());
  dst.emitEnterTime(src.getEnterTime());
  dst.emitExitTime(src.getExitTime());
  dst.setGeoCenter(src.getGeoCenter());
  dst.emitGeoCoord_changed(src.getGeoCoord_changed());
  dst.setGeoOriginUnchecked(remap(src.getGeoOrigin()));
  dst.setGeoSystemUnchecked(src.getGeoSystem());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSensorNode::emitIsActive(src.X3DSensorNode::getIsActive());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitOrientation_changed(src.getOrientation_changed());
  dst.emitPosition_changed(src.getPosition_changed());
  dst.X3DEnvironmentalSensorNode::setSizeUnchecked(
      src.X3DEnvironmentalSensorNode::getSize());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneGeoProximitySensor(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(GeoProximitySensor))
    return nullptr;
  auto dst = std::make_shared<GeoProximitySensor>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const GeoProximitySensor>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
