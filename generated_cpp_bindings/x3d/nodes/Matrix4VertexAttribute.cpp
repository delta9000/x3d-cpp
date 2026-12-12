#include "x3d/nodes/Matrix4VertexAttribute.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Matrix4VertexAttribute::Matrix4VertexAttribute() noexcept : _value{} {}

Matrix4VertexAttribute::~Matrix4VertexAttribute() = default;

std::string Matrix4VertexAttribute::getContainerFieldType() {
  return "xs:NMTOKEN";
}

void Matrix4VertexAttribute::setValue(const MFMatrix4f &value) {
  _value = value;
}

void Matrix4VertexAttribute::setValue(MFMatrix4f &&value) {
  _value = std::move(value);
}

std::string Matrix4VertexAttribute::nodeTypeName() const {
  return "Matrix4VertexAttribute";
}

std::string Matrix4VertexAttribute::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Matrix4VertexAttribute::introducedIn() const {
  return X3DVersion{3, 1};
}

const FieldTable &Matrix4VertexAttribute::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Matrix4VertexAttribute>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Matrix4VertexAttribute>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Matrix4VertexAttribute>(n)
                              .X3DVertexAttributeNode::getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Matrix4VertexAttribute>(n)
              .X3DVertexAttributeNode::setNameUnchecked(
                  std::any_cast<xs_nmtoken>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Matrix4VertexAttribute>(n)
                       .X3DVertexAttributeNode::getName(),
                  &typeid(xs_nmtoken)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "value", X3DFieldType::MFMatrix4f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Matrix4VertexAttribute>(n).getValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Matrix4VertexAttribute>(n).setValue(
              std::any_cast<MFMatrix4f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Matrix4VertexAttribute>(n).getValue(),
                  &typeid(MFMatrix4f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Matrix4VertexAttribute>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Matrix4VertexAttribute>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Matrix4VertexAttribute>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Matrix4VertexAttribute>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Matrix4VertexAttribute>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Matrix4VertexAttribute>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Matrix4VertexAttribute::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createMatrix4VertexAttribute() {
  return std::make_shared<Matrix4VertexAttribute>();
}

static void cloneFields(const Matrix4VertexAttribute &src,
                        Matrix4VertexAttribute &dst, Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DVertexAttributeNode::setNameUnchecked(
      src.X3DVertexAttributeNode::getName());
  dst.setValue(src.getValue());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneMatrix4VertexAttribute(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Matrix4VertexAttribute))
    return nullptr;
  auto dst = std::make_shared<Matrix4VertexAttribute>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Matrix4VertexAttribute>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
