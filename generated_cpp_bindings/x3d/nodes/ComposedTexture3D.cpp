#include "x3d/nodes/ComposedTexture3D.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ComposedTexture3D::ComposedTexture3D() noexcept : _texture{} {}

ComposedTexture3D::~ComposedTexture3D() { releaseNodeRefs(_texture); }

std::string ComposedTexture3D::getContainerFieldType() {
  return "containerFieldChoicesX3DTexture3DNode";
}

const std::vector<std::string> &
ComposedTexture3D::acceptableTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void ComposedTexture3D::setTexture(const MFNode &value) { _texture = value; }

void ComposedTexture3D::setTexture(MFNode &&value) {
  _texture = std::move(value);
}

std::string ComposedTexture3D::nodeTypeName() const {
  return "ComposedTexture3D";
}

std::string ComposedTexture3D::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ComposedTexture3D::introducedIn() const { return X3DVersion{3, 1}; }

const FieldTable &ComposedTexture3D::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedTexture3D>(n)
                              .X3DTextureNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DTextureNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n)
                       .X3DTextureNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedTexture3D>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedTexture3D>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "repeatR", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedTexture3D>(n)
                              .X3DTexture3DNode::getRepeatR());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DTexture3DNode::setRepeatRUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n)
                       .X3DTexture3DNode::getRepeatR(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "repeatS", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedTexture3D>(n)
                              .X3DTexture3DNode::getRepeatS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DTexture3DNode::setRepeatSUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n)
                       .X3DTexture3DNode::getRepeatS(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "repeatT", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedTexture3D>(n)
                              .X3DTexture3DNode::getRepeatT());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DTexture3DNode::setRepeatTUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n)
                       .X3DTexture3DNode::getRepeatT(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "texture", X3DFieldType::MFNode, AccessType::InputOutput, "texture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedTexture3D>(n).getTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).setTexture(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n).getTexture(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "textureProperties", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "textureProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedTexture3D>(n)
                              .X3DTexture3DNode::getTextureProperties());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n)
              .X3DTexture3DNode::setTexturePropertiesUnchecked(
                  std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n)
                       .X3DTexture3DNode::getTextureProperties(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedTexture3D>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedTexture3D>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedTexture3D>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedTexture3D>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedTexture3D>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedTexture3D>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedTexture3D>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ComposedTexture3D::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createComposedTexture3D() {
  return std::make_shared<ComposedTexture3D>();
}

static void cloneFields(const ComposedTexture3D &src, ComposedTexture3D &dst,
                        Remap &remap) {
  dst.X3DTextureNode::setDescription(src.X3DTextureNode::getDescription());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DTexture3DNode::setRepeatRUnchecked(src.X3DTexture3DNode::getRepeatR());
  dst.X3DTexture3DNode::setRepeatSUnchecked(src.X3DTexture3DNode::getRepeatS());
  dst.X3DTexture3DNode::setRepeatTUnchecked(src.X3DTexture3DNode::getRepeatT());
  dst.setTexture(remap(src.getTexture()));
  dst.X3DTexture3DNode::setTexturePropertiesUnchecked(
      remap(src.X3DTexture3DNode::getTextureProperties()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneComposedTexture3D(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ComposedTexture3D))
    return nullptr;
  auto dst = std::make_shared<ComposedTexture3D>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ComposedTexture3D>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
