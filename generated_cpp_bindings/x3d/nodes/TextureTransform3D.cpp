#include "x3d/nodes/TextureTransform3D.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

TextureTransform3D::TextureTransform3D() noexcept
    : _center{getDefaultCenter()}, _rotation{getDefaultRotation()},
      _scale{getDefaultScale()}, _translation{getDefaultTranslation()} {}

TextureTransform3D::~TextureTransform3D() = default;

std::string TextureTransform3D::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f TextureTransform3D::getDefaultCenter() { return SFVec3f{0, 0, 0}; }

SFRotation TextureTransform3D::getDefaultRotation() {
  return SFRotation{0, 0, 1, 0};
}

SFVec3f TextureTransform3D::getDefaultScale() { return SFVec3f{1, 1, 1}; }

SFVec3f TextureTransform3D::getDefaultTranslation() { return SFVec3f{0, 0, 0}; }

std::string TextureTransform3D::nodeTypeName() const {
  return "TextureTransform3D";
}

std::string TextureTransform3D::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TextureTransform3D::introducedIn() const { return X3DVersion{3, 1}; }

const FieldTable &TextureTransform3D::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureTransform3D>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).setCenter(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).getCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureTransform3D>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "mapping", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureTransform3D>(n)
                              .X3DSingleTextureTransformNode::getMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n)
              .X3DSingleTextureTransformNode::setMapping(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n)
                       .X3DSingleTextureTransformNode::getMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureTransform3D>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "rotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureTransform3D>(n).getRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).setRotation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).getRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "scale", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureTransform3D>(n).getScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).setScale(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).getScale(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "translation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureTransform3D>(n).getTranslation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).setTranslation(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).getTranslation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureTransform3D>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureTransform3D>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureTransform3D>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureTransform3D>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureTransform3D>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureTransform3D>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureTransform3D>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TextureTransform3D::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTextureTransform3D() {
  return std::make_shared<TextureTransform3D>();
}

static void cloneFields(const TextureTransform3D &src, TextureTransform3D &dst,
                        Remap &remap) {
  dst.setCenter(src.getCenter());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSingleTextureTransformNode::setMapping(
      src.X3DSingleTextureTransformNode::getMapping());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRotation(src.getRotation());
  dst.setScale(src.getScale());
  dst.setTranslation(src.getTranslation());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTextureTransform3D(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TextureTransform3D))
    return nullptr;
  auto dst = std::make_shared<TextureTransform3D>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TextureTransform3D>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
