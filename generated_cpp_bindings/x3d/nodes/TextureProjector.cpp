#include "x3d/nodes/TextureProjector.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>

namespace x3d::nodes {
using namespace x3d::core;

TextureProjector::TextureProjector() noexcept
    : _fieldOfView{getDefaultFieldOfView()} {}

TextureProjector::~TextureProjector() = default;

std::string TextureProjector::getContainerFieldType() { return "xs:NMTOKEN"; }

SFFloat TextureProjector::getDefaultFieldOfView() { return 0.7854f; }

void TextureProjector::validateFieldOfView(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("fieldOfView must be at least 0");
  if (value > 3.1416f)
    throw std::out_of_range("fieldOfView must be at most 3.1416");
}

void TextureProjector::setFieldOfView(const SFFloat &value) {
  validateFieldOfView(value);
  setFieldOfViewUnchecked(value);
}

void TextureProjector::setFieldOfViewUnchecked(const SFFloat &value) {
  _fieldOfView = value;
}

std::string TextureProjector::nodeTypeName() const {
  return "TextureProjector";
}

std::string TextureProjector::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TextureProjector::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &TextureProjector::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ambientIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DLightNode::getAmbientIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n)
              .X3DLightNode::setAmbientIntensityUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DLightNode::getAmbientIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "aspectRatio", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DTextureProjectorNode::getAspectRatio());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n)
              .X3DTextureProjectorNode::emitAspectRatio(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DTextureProjectorNode::getAspectRatio(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjector>(n).X3DLightNode::getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DLightNode::setColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).X3DLightNode::getColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DTextureProjectorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DTextureProjectorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DTextureProjectorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "direction", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DTextureProjectorNode::getDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DTextureProjectorNode::setDirection(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DTextureProjectorNode::getDirection(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "farDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DTextureProjectorNode::getFarDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n)
              .X3DTextureProjectorNode::setFarDistanceUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DTextureProjectorNode::getFarDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "fieldOfView", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n).getFieldOfView());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).setFieldOfViewUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).getFieldOfView(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "global", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DTextureProjectorNode::getGlobal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DTextureProjectorNode::setGlobal(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DTextureProjectorNode::getGlobal(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "intensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjector>(n).X3DLightNode::getIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DLightNode::setIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureProjector>(n).X3DLightNode::getIntensity(),
              &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "location", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DTextureProjectorNode::getLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DTextureProjectorNode::setLocation(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DTextureProjectorNode::getLocation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjector>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "nearDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DTextureProjectorNode::getNearDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n)
              .X3DTextureProjectorNode::setNearDistanceUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DTextureProjectorNode::getNearDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "on", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjector>(n).X3DLightNode::getOn());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DLightNode::setOn(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).X3DLightNode::getOn(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shadowIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DLightNode::getShadowIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n)
              .X3DLightNode::setShadowIntensityUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DLightNode::getShadowIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shadows", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjector>(n).X3DLightNode::getShadows());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DLightNode::setShadows(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureProjector>(n).X3DLightNode::getShadows(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "texture", X3DFieldType::SFNode, AccessType::InputOutput, "texture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DTextureProjectorNode::getTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DTextureProjectorNode::setTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DTextureProjectorNode::getTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "upVector", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n)
                              .X3DTextureProjectorNode::getUpVector());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DTextureProjectorNode::setUpVector(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n)
                       .X3DTextureProjectorNode::getUpVector(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjector>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjector>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjector>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjector>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjector>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjector>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjector>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TextureProjector::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void TextureProjector::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DLightNode::checkRangesAmbientIntensity(X3DLightNode::getAmbientIntensity(),
                                            nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesColor(X3DLightNode::getColor(), nodeTypeName(),
                                 getDEF(), out);

  X3DTextureProjectorNode::checkRangesFarDistance(
      X3DTextureProjectorNode::getFarDistance(), nodeTypeName(), getDEF(), out);

  checkRangesFieldOfView(getFieldOfView(), nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesIntensity(X3DLightNode::getIntensity(),
                                     nodeTypeName(), getDEF(), out);

  X3DTextureProjectorNode::checkRangesNearDistance(
      X3DTextureProjectorNode::getNearDistance(), nodeTypeName(), getDEF(),
      out);

  X3DLightNode::checkRangesShadowIntensity(X3DLightNode::getShadowIntensity(),
                                           nodeTypeName(), getDEF(), out);
}

void TextureProjector::checkRangesFieldOfView(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "fieldOfView",
        x3d::core::rangeDetail("fieldOfView", value, "must be at least 0")});
  if (value > 3.1416f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "fieldOfView",
                        x3d::core::rangeDetail("fieldOfView", value,
                                               "must be at most 3.1416")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTextureProjector() {
  return std::make_shared<TextureProjector>();
}

static void cloneFields(const TextureProjector &src, TextureProjector &dst,
                        Remap &remap) {
  dst.X3DLightNode::setAmbientIntensityUnchecked(
      src.X3DLightNode::getAmbientIntensity());
  dst.X3DTextureProjectorNode::emitAspectRatio(
      src.X3DTextureProjectorNode::getAspectRatio());
  dst.X3DLightNode::setColorUnchecked(src.X3DLightNode::getColor());
  dst.X3DTextureProjectorNode::setDescription(
      src.X3DTextureProjectorNode::getDescription());
  dst.X3DTextureProjectorNode::setDirection(
      src.X3DTextureProjectorNode::getDirection());
  dst.X3DTextureProjectorNode::setFarDistanceUnchecked(
      src.X3DTextureProjectorNode::getFarDistance());
  dst.setFieldOfViewUnchecked(src.getFieldOfView());
  dst.X3DTextureProjectorNode::setGlobal(
      src.X3DTextureProjectorNode::getGlobal());
  dst.X3DLightNode::setIntensityUnchecked(src.X3DLightNode::getIntensity());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DTextureProjectorNode::setLocation(
      src.X3DTextureProjectorNode::getLocation());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DTextureProjectorNode::setNearDistanceUnchecked(
      src.X3DTextureProjectorNode::getNearDistance());
  dst.X3DLightNode::setOn(src.X3DLightNode::getOn());
  dst.X3DLightNode::setShadowIntensityUnchecked(
      src.X3DLightNode::getShadowIntensity());
  dst.X3DLightNode::setShadows(src.X3DLightNode::getShadows());
  dst.X3DTextureProjectorNode::setTexture(
      remap(src.X3DTextureProjectorNode::getTexture()));
  dst.X3DTextureProjectorNode::setUpVector(
      src.X3DTextureProjectorNode::getUpVector());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTextureProjector(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TextureProjector))
    return nullptr;
  auto dst = std::make_shared<TextureProjector>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TextureProjector>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
