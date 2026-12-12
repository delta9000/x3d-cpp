#include "x3d/nodes/TextureCoordinate4D.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

TextureCoordinate4D::TextureCoordinate4D() noexcept : _point{} {}

TextureCoordinate4D::~TextureCoordinate4D() = default;

std::string TextureCoordinate4D::getContainerFieldType() {
  return "xs:NMTOKEN";
}

void TextureCoordinate4D::setPoint(const MFVec4f &value) { _point = value; }

void TextureCoordinate4D::setPoint(MFVec4f &&value) {
  _point = std::move(value);
}

std::string TextureCoordinate4D::nodeTypeName() const {
  return "TextureCoordinate4D";
}

std::string TextureCoordinate4D::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TextureCoordinate4D::introducedIn() const {
  return X3DVersion{3, 1};
}

const FieldTable &TextureCoordinate4D::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinate4D>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinate4D>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinate4D>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "mapping", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureCoordinate4D>(n)
                              .X3DSingleTextureCoordinateNode::getMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinate4D>(n)
              .X3DSingleTextureCoordinateNode::setMapping(
                  std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinate4D>(n)
                       .X3DSingleTextureCoordinateNode::getMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinate4D>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinate4D>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureCoordinate4D>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "point", X3DFieldType::MFVec4f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureCoordinate4D>(n).getPoint());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinate4D>(n).setPoint(std::any_cast<MFVec4f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinate4D>(n).getPoint(),
                  &typeid(MFVec4f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinate4D>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinate4D>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinate4D>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinate4D>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinate4D>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinate4D>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinate4D>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinate4D>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinate4D>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinate4D>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinate4D>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinate4D>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureCoordinate4D>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureCoordinate4D>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureCoordinate4D>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TextureCoordinate4D::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTextureCoordinate4D() {
  return std::make_shared<TextureCoordinate4D>();
}

static void cloneFields(const TextureCoordinate4D &src,
                        TextureCoordinate4D &dst, Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DSingleTextureCoordinateNode::setMapping(
      src.X3DSingleTextureCoordinateNode::getMapping());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setPoint(src.getPoint());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTextureCoordinate4D(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TextureCoordinate4D))
    return nullptr;
  auto dst = std::make_shared<TextureCoordinate4D>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TextureCoordinate4D>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
