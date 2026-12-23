#include "x3d/nodes/SpotLight.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

SpotLight::SpotLight() noexcept
    : _attenuation{getDefaultAttenuation()}, _beamWidth{getDefaultBeamWidth()},
      _cutOffAngle{getDefaultCutOffAngle()}, _direction{getDefaultDirection()},
      _global{getDefaultGlobal()}, _location{getDefaultLocation()},
      _radius{getDefaultRadius()} {}

SpotLight::~SpotLight() = default;

std::string SpotLight::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f SpotLight::getDefaultAttenuation() { return SFVec3f{1, 0, 0}; }

void SpotLight::validateAttenuation(const SFVec3f &value) {
  if (value.x < 0.0f)
    throw std::out_of_range("attenuation.x must be at least 0");

  if (value.y < 0.0f)
    throw std::out_of_range("attenuation.y must be at least 0");

  if (value.z < 0.0f)
    throw std::out_of_range("attenuation.z must be at least 0");
}

void SpotLight::setAttenuation(const SFVec3f &value) {
  validateAttenuation(value);
  setAttenuationUnchecked(value);
}

void SpotLight::setAttenuationUnchecked(const SFVec3f &value) {
  _attenuation = value;
}

void SpotLight::setAttenuation(SFVec3f &&value) {
  validateAttenuation(value);
  _attenuation = std::move(value);
}

SFFloat SpotLight::getDefaultBeamWidth() { return 0.589049f; }

void SpotLight::validateBeamWidth(const SFFloat &value) {
  if (value > 1.5707963267948966f)
    throw std::out_of_range("beamWidth must be at most 1.5707963267948966");
  if (value <= 0.0f)
    throw std::out_of_range("beamWidth must be greater than 0");
}

void SpotLight::setBeamWidth(const SFFloat &value) {
  validateBeamWidth(value);
  setBeamWidthUnchecked(value);
}

void SpotLight::setBeamWidthUnchecked(const SFFloat &value) {
  _beamWidth = value;
}

SFFloat SpotLight::getDefaultCutOffAngle() { return 1.570796f; }

void SpotLight::validateCutOffAngle(const SFFloat &value) {
  if (value > 1.5707963267948966f)
    throw std::out_of_range("cutOffAngle must be at most 1.5707963267948966");
  if (value <= 0.0f)
    throw std::out_of_range("cutOffAngle must be greater than 0");
}

void SpotLight::setCutOffAngle(const SFFloat &value) {
  validateCutOffAngle(value);
  setCutOffAngleUnchecked(value);
}

void SpotLight::setCutOffAngleUnchecked(const SFFloat &value) {
  _cutOffAngle = value;
}

SFVec3f SpotLight::getDefaultDirection() { return SFVec3f{0, 0, -1}; }

SFBool SpotLight::getDefaultGlobal() { return true; }

SFVec3f SpotLight::getDefaultLocation() { return SFVec3f{0, 0, 0}; }

SFFloat SpotLight::getDefaultRadius() { return 100; }

void SpotLight::validateRadius(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("radius must be at least 0");
}

void SpotLight::setRadius(const SFFloat &value) {
  validateRadius(value);
  setRadiusUnchecked(value);
}

void SpotLight::setRadiusUnchecked(const SFFloat &value) { _radius = value; }

std::string SpotLight::nodeTypeName() const { return "SpotLight"; }

std::string SpotLight::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion SpotLight::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &SpotLight::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ambientIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SpotLight>(n).X3DLightNode::getAmbientIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DLightNode::setAmbientIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SpotLight>(n).X3DLightNode::getAmbientIntensity(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "attenuation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).getAttenuation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).setAttenuationUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).getAttenuation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "beamWidth", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).getBeamWidth());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).setBeamWidthUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).getBeamWidth(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SpotLight>(n).X3DLightNode::getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DLightNode::setColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DLightNode::getColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "cutOffAngle", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).getCutOffAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).setCutOffAngleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).getCutOffAngle(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "direction", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).getDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).setDirection(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).getDirection(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "global", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).getGlobal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).setGlobal(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).getGlobal(), &typeid(SFBool)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "intensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SpotLight>(n).X3DLightNode::getIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DLightNode::setIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DLightNode::getIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "location", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).getLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).setLocation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).getLocation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "on", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).X3DLightNode::getOn());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DLightNode::setOn(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DLightNode::getOn(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radius", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).getRadius());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).setRadiusUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).getRadius(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "shadowIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SpotLight>(n).X3DLightNode::getShadowIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DLightNode::setShadowIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const SpotLight>(n).X3DLightNode::getShadowIntensity(),
              &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shadows", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const SpotLight>(n).X3DLightNode::getShadows());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DLightNode::setShadows(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DLightNode::getShadows(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const SpotLight>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<SpotLight>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const SpotLight>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void SpotLight::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void SpotLight::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DLightNode::checkRangesAmbientIntensity(X3DLightNode::getAmbientIntensity(),
                                            nodeTypeName(), getDEF(), out);

  checkRangesAttenuation(getAttenuation(), nodeTypeName(), getDEF(), out);

  checkRangesBeamWidth(getBeamWidth(), nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesColor(X3DLightNode::getColor(), nodeTypeName(),
                                 getDEF(), out);

  checkRangesCutOffAngle(getCutOffAngle(), nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesIntensity(X3DLightNode::getIntensity(),
                                     nodeTypeName(), getDEF(), out);

  checkRangesRadius(getRadius(), nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesShadowIntensity(X3DLightNode::getShadowIntensity(),
                                           nodeTypeName(), getDEF(), out);
}

void SpotLight::checkRangesAttenuation(const SFVec3f &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out) {
  if (value.x < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "attenuation",
                        x3d::core::rangeDetail("attenuation.x", value.x,
                                               "must be at least 0")});

  if (value.y < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "attenuation",
                        x3d::core::rangeDetail("attenuation.y", value.y,
                                               "must be at least 0")});

  if (value.z < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "attenuation",
                        x3d::core::rangeDetail("attenuation.z", value.z,
                                               "must be at least 0")});
}

void SpotLight::checkRangesBeamWidth(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out) {
  if (value > 1.5707963267948966f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "beamWidth",
        x3d::core::rangeDetail("beamWidth", value,
                               "must be at most 1.5707963267948966")});
  if (value <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "beamWidth",
        x3d::core::rangeDetail("beamWidth", value, "must be greater than 0")});
}

void SpotLight::checkRangesCutOffAngle(const SFFloat &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out) {
  if (value > 1.5707963267948966f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "cutOffAngle",
        x3d::core::rangeDetail("cutOffAngle", value,
                               "must be at most 1.5707963267948966")});
  if (value <= 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "cutOffAngle",
                        x3d::core::rangeDetail("cutOffAngle", value,
                                               "must be greater than 0")});
}

void SpotLight::checkRangesRadius(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "radius",
        x3d::core::rangeDetail("radius", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createSpotLight() {
  return std::make_shared<SpotLight>();
}

static void cloneFields(const SpotLight &src, SpotLight &dst, Remap &remap) {
  dst.X3DLightNode::setAmbientIntensityUnchecked(
      src.X3DLightNode::getAmbientIntensity());
  dst.setAttenuationUnchecked(src.getAttenuation());
  dst.setBeamWidthUnchecked(src.getBeamWidth());
  dst.X3DLightNode::setColorUnchecked(src.X3DLightNode::getColor());
  dst.setCutOffAngleUnchecked(src.getCutOffAngle());
  dst.setDirection(src.getDirection());
  dst.setGlobal(src.getGlobal());
  dst.X3DLightNode::setIntensityUnchecked(src.X3DLightNode::getIntensity());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLocation(src.getLocation());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DLightNode::setOn(src.X3DLightNode::getOn());
  dst.setRadiusUnchecked(src.getRadius());
  dst.X3DLightNode::setShadowIntensityUnchecked(
      src.X3DLightNode::getShadowIntensity());
  dst.X3DLightNode::setShadows(src.X3DLightNode::getShadows());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneSpotLight(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(SpotLight))
    return nullptr;
  auto dst = std::make_shared<SpotLight>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const SpotLight>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
