#include "x3d/nodes/X3DTextureProjectorNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DTextureProjectorNode::X3DTextureProjectorNode() noexcept
    : _aspectRatio{}, _description{}, _direction{getDefaultDirection()},
      _farDistance{getDefaultFarDistance()}, _global{getDefaultGlobal()},
      _location{getDefaultLocation()}, _nearDistance{getDefaultNearDistance()},
      _texture{getDefaultTexture()}, _upVector{getDefaultUpVector()} {}

X3DTextureProjectorNode::~X3DTextureProjectorNode() {
  releaseNodeRefs(_texture);
}

void X3DTextureProjectorNode::setDescription(const SFString &value) {
  _description = value;
}

void X3DTextureProjectorNode::setDescription(SFString &&value) {
  _description = std::move(value);
}

SFVec3f X3DTextureProjectorNode::getDefaultDirection() {
  return SFVec3f{0, 0, 1};
}

SFFloat X3DTextureProjectorNode::getDefaultFarDistance() { return -1; }

void X3DTextureProjectorNode::validateFarDistance(const SFFloat &value) {
  if (value < -1.0f)
    throw std::out_of_range("farDistance must be at least -1");
}

void X3DTextureProjectorNode::setFarDistance(const SFFloat &value) {
  validateFarDistance(value);
  setFarDistanceUnchecked(value);
}

void X3DTextureProjectorNode::setFarDistanceUnchecked(const SFFloat &value) {
  _farDistance = value;
}

SFBool X3DTextureProjectorNode::getDefaultGlobal() { return true; }

SFVec3f X3DTextureProjectorNode::getDefaultLocation() {
  return SFVec3f{0, 0, 0};
}

SFFloat X3DTextureProjectorNode::getDefaultNearDistance() { return -1; }

void X3DTextureProjectorNode::validateNearDistance(const SFFloat &value) {
  if (value < -1.0f)
    throw std::out_of_range("nearDistance must be at least -1");
}

void X3DTextureProjectorNode::setNearDistance(const SFFloat &value) {
  validateNearDistance(value);
  setNearDistanceUnchecked(value);
}

void X3DTextureProjectorNode::setNearDistanceUnchecked(const SFFloat &value) {
  _nearDistance = value;
}

SFNode X3DTextureProjectorNode::getDefaultTexture() { return nullptr; }

const std::vector<std::string> &
X3DTextureProjectorNode::acceptableTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void X3DTextureProjectorNode::setTexture(const SFNode &value) {
  _texture = value;
}

void X3DTextureProjectorNode::setTexture(SFNode &&value) {
  _texture = std::move(value);
}

SFVec3f X3DTextureProjectorNode::getDefaultUpVector() {
  return SFVec3f{0, 1, 0};
}

std::string X3DTextureProjectorNode::nodeTypeName() const {
  return "X3DTextureProjectorNode";
}

std::string X3DTextureProjectorNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DTextureProjectorNode::introducedIn() const {
  return X3DVersion{4, 0};
}

const FieldTable &X3DTextureProjectorNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ambientIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DTextureProjectorNode>(n)
                              .X3DLightNode::getAmbientIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n)
              .X3DLightNode::setAmbientIntensityUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n)
                       .X3DLightNode::getAmbientIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "aspectRatio", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).getAspectRatio());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).emitAspectRatio(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).getAspectRatio(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DTextureProjectorNode>(n)
                              .X3DLightNode::getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DLightNode::setColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n)
                       .X3DLightNode::getColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "direction", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).getDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).setDirection(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).getDirection(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "farDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).getFarDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).setFarDistanceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).getFarDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "global", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).getGlobal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).setGlobal(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).getGlobal(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "intensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DTextureProjectorNode>(n)
                              .X3DLightNode::getIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n)
              .X3DLightNode::setIntensityUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n)
                       .X3DLightNode::getIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "location", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).getLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).setLocation(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).getLocation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DTextureProjectorNode>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "nearDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).getNearDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).setNearDistanceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).getNearDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "on", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).X3DLightNode::getOn());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DLightNode::setOn(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DTextureProjectorNode>(n).X3DLightNode::getOn(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shadowIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DTextureProjectorNode>(n)
                              .X3DLightNode::getShadowIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n)
              .X3DLightNode::setShadowIntensityUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n)
                       .X3DLightNode::getShadowIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shadows", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DTextureProjectorNode>(n)
                              .X3DLightNode::getShadows());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DLightNode::setShadows(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n)
                       .X3DLightNode::getShadows(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "texture", X3DFieldType::SFNode, AccessType::InputOutput, "texture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).getTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).setTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).getTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "upVector", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).getUpVector());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).setUpVector(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).getUpVector(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DTextureProjectorNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DTextureProjectorNode>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DTextureProjectorNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DTextureProjectorNode::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DLightNode::checkRangesAmbientIntensity(X3DLightNode::getAmbientIntensity(),
                                            nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesColor(X3DLightNode::getColor(), nodeTypeName(),
                                 getDEF(), out);

  checkRangesFarDistance(getFarDistance(), nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesIntensity(X3DLightNode::getIntensity(),
                                     nodeTypeName(), getDEF(), out);

  checkRangesNearDistance(getNearDistance(), nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesShadowIntensity(X3DLightNode::getShadowIntensity(),
                                           nodeTypeName(), getDEF(), out);
}

void X3DTextureProjectorNode::checkRangesFarDistance(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < -1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "farDistance",
        x3d::core::rangeDetail("farDistance", value, "must be at least -1")});
}

void X3DTextureProjectorNode::checkRangesNearDistance(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < -1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "nearDistance",
        x3d::core::rangeDetail("nearDistance", value, "must be at least -1")});
}

} // namespace x3d::nodes
