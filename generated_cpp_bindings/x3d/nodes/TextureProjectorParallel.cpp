#include "x3d/nodes/TextureProjectorParallel.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

TextureProjectorParallel::TextureProjectorParallel() noexcept
    : _fieldOfView{getDefaultFieldOfView()} {}

TextureProjectorParallel::~TextureProjectorParallel() = default;

std::string TextureProjectorParallel::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFVec4f TextureProjectorParallel::getDefaultFieldOfView() {
  return SFVec4f{-1, -1, 1, 1};
}

std::string TextureProjectorParallel::nodeTypeName() const {
  return "TextureProjectorParallel";
}

std::string TextureProjectorParallel::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TextureProjectorParallel::introducedIn() const {
  return X3DVersion{4, 0};
}

const FieldTable &TextureProjectorParallel::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ambientIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DLightNode::getAmbientIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DLightNode::setAmbientIntensityUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DLightNode::getAmbientIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "aspectRatio", X3DFieldType::SFFloat, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DTextureProjectorNode::getAspectRatio());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DTextureProjectorNode::emitAspectRatio(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DTextureProjectorNode::getAspectRatio(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "color", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DLightNode::getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).X3DLightNode::setColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DLightNode::getColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DTextureProjectorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DTextureProjectorNode::setDescription(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DTextureProjectorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "direction", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DTextureProjectorNode::getDirection());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DTextureProjectorNode::setDirection(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DTextureProjectorNode::getDirection(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "farDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DTextureProjectorNode::getFarDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DTextureProjectorNode::setFarDistanceUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DTextureProjectorNode::getFarDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "fieldOfView", X3DFieldType::SFVec4f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjectorParallel>(n).getFieldOfView());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).setFieldOfView(
              std::any_cast<SFVec4f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n).getFieldOfView(),
                  &typeid(SFVec4f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "global", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DTextureProjectorNode::getGlobal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DTextureProjectorNode::setGlobal(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DTextureProjectorNode::getGlobal(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "intensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DLightNode::getIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DLightNode::setIntensityUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DLightNode::getIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjectorParallel>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "location", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DTextureProjectorNode::getLocation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DTextureProjectorNode::setLocation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DTextureProjectorNode::getLocation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "nearDistance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DTextureProjectorNode::getNearDistance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DTextureProjectorNode::setNearDistanceUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DTextureProjectorNode::getNearDistance(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(
        FieldInfo{"on", X3DFieldType::SFBool, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const TextureProjectorParallel>(n)
                                        .X3DLightNode::getOn());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<TextureProjectorParallel>(n).X3DLightNode::setOn(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const TextureProjectorParallel>(n)
                                 .X3DLightNode::getOn(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shadowIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DLightNode::getShadowIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DLightNode::setShadowIntensityUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DLightNode::getShadowIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shadows", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DLightNode::getShadows());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).X3DLightNode::setShadows(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DLightNode::getShadows(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "texture", X3DFieldType::SFNode, AccessType::InputOutput, "texture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DTextureProjectorNode::getTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DTextureProjectorNode::setTexture(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DTextureProjectorNode::getTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "upVector", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureProjectorParallel>(n)
                              .X3DTextureProjectorNode::getUpVector());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n)
              .X3DTextureProjectorNode::setUpVector(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n)
                       .X3DTextureProjectorNode::getUpVector(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjectorParallel>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureProjectorParallel>(n).X3DNode::getDEF(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjectorParallel>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureProjectorParallel>(n).X3DNode::getUSE(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjectorParallel>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureProjectorParallel>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjectorParallel>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProjectorParallel>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProjectorParallel>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProjectorParallel>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureProjectorParallel>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TextureProjectorParallel::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void TextureProjectorParallel::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DLightNode::checkRangesAmbientIntensity(X3DLightNode::getAmbientIntensity(),
                                            nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesColor(X3DLightNode::getColor(), nodeTypeName(),
                                 getDEF(), out);

  X3DTextureProjectorNode::checkRangesFarDistance(
      X3DTextureProjectorNode::getFarDistance(), nodeTypeName(), getDEF(), out);

  X3DLightNode::checkRangesIntensity(X3DLightNode::getIntensity(),
                                     nodeTypeName(), getDEF(), out);

  X3DTextureProjectorNode::checkRangesNearDistance(
      X3DTextureProjectorNode::getNearDistance(), nodeTypeName(), getDEF(),
      out);

  X3DLightNode::checkRangesShadowIntensity(X3DLightNode::getShadowIntensity(),
                                           nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTextureProjectorParallel() {
  return std::make_shared<TextureProjectorParallel>();
}

static void cloneFields(const TextureProjectorParallel &src,
                        TextureProjectorParallel &dst, Remap &remap) {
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
  dst.setFieldOfView(src.getFieldOfView());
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

SFNode cloneTextureProjectorParallel(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TextureProjectorParallel))
    return nullptr;
  auto dst = std::make_shared<TextureProjectorParallel>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TextureProjectorParallel>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
