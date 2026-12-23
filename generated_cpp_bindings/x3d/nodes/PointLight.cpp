#include "x3d/nodes/PointLight.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

PointLight::PointLight() noexcept
    : _attenuation{getDefaultAttenuation()}, _global{getDefaultGlobal()},
      _location{getDefaultLocation()}, _radius{getDefaultRadius()} {}

PointLight::~PointLight() = default;

std::string PointLight::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f PointLight::getDefaultAttenuation() { return SFVec3f{1, 0, 0}; }

void PointLight::validateAttenuation(const SFVec3f &value) {
  if (value.x < 0.0f)
    throw std::out_of_range("attenuation.x must be at least 0");

  if (value.y < 0.0f)
    throw std::out_of_range("attenuation.y must be at least 0");

  if (value.z < 0.0f)
    throw std::out_of_range("attenuation.z must be at least 0");
}

void PointLight::setAttenuation(const SFVec3f &value) {
  validateAttenuation(value);
  setAttenuationUnchecked(value);
}

void PointLight::setAttenuationUnchecked(const SFVec3f &value) {
  _attenuation = value;
}

void PointLight::setAttenuation(SFVec3f &&value) {
  validateAttenuation(value);
  _attenuation = std::move(value);
}

SFBool PointLight::getDefaultGlobal() { return true; }

SFVec3f PointLight::getDefaultLocation() { return SFVec3f{0, 0, 0}; }

SFFloat PointLight::getDefaultRadius() { return 100; }

void PointLight::validateRadius(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("radius must be at least 0");
}

void PointLight::setRadius(const SFFloat &value) {
  validateRadius(value);
  setRadiusUnchecked(value);
}

void PointLight::setRadiusUnchecked(const SFFloat &value) { _radius = value; }

std::string PointLight::nodeTypeName() const { return "PointLight"; }

std::string PointLight::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion PointLight::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &PointLight::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ambientIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n)
                              .X3DLightNode::getAmbientIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DLightNode::setAmbientIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n)
                       .X3DLightNode::getAmbientIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "attenuation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).getAttenuation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).setAttenuationUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).getAttenuation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointLight>(n).X3DLightNode::getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DLightNode::setColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DLightNode::getColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "global", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).getGlobal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).setGlobal(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).getGlobal(), &typeid(SFBool)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "intensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointLight>(n).X3DLightNode::getIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DLightNode::setIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DLightNode::getIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "location", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).getLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).setLocation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).getLocation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "on", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).X3DLightNode::getOn());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DLightNode::setOn(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DLightNode::getOn(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "radius", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).getRadius());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).setRadiusUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).getRadius(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "shadowIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointLight>(n).X3DLightNode::getShadowIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DLightNode::setShadowIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const PointLight>(n).X3DLightNode::getShadowIntensity(),
              &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shadows", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointLight>(n).X3DLightNode::getShadows());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DLightNode::setShadows(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DLightNode::getShadows(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointLight>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointLight>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointLight>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void PointLight::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void PointLight::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DLightNode::checkRangesAmbientIntensity(X3DLightNode::getAmbientIntensity(),
                                            nodeTypeName(), getDEF(), out);

  checkRangesAttenuation(getAttenuation(), nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesColor(X3DLightNode::getColor(), nodeTypeName(),
                                 getDEF(), out);

  X3DLightNode::checkRangesIntensity(X3DLightNode::getIntensity(),
                                     nodeTypeName(), getDEF(), out);

  checkRangesRadius(getRadius(), nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesShadowIntensity(X3DLightNode::getShadowIntensity(),
                                           nodeTypeName(), getDEF(), out);
}

void PointLight::checkRangesAttenuation(const SFVec3f &value,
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

void PointLight::checkRangesRadius(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "radius",
        x3d::core::rangeDetail("radius", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createPointLight() {
  return std::make_shared<PointLight>();
}

static void cloneFields(const PointLight &src, PointLight &dst, Remap &remap) {
  dst.X3DLightNode::setAmbientIntensityUnchecked(
      src.X3DLightNode::getAmbientIntensity());
  dst.setAttenuationUnchecked(src.getAttenuation());
  dst.X3DLightNode::setColorUnchecked(src.X3DLightNode::getColor());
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

SFNode clonePointLight(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(PointLight))
    return nullptr;
  auto dst = std::make_shared<PointLight>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const PointLight>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
