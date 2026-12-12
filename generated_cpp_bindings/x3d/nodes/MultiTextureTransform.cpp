#include "x3d/nodes/MultiTextureTransform.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

MultiTextureTransform::MultiTextureTransform() noexcept : _textureTransform{} {}

MultiTextureTransform::~MultiTextureTransform() {
  releaseNodeRefs(_textureTransform);
}

std::string MultiTextureTransform::getContainerFieldType() {
  return "xs:NMTOKEN";
}

const std::vector<std::string> &
MultiTextureTransform::acceptableTextureTransformNodeTypes() {
  static const std::vector<std::string> types = {
      "X3DSingleTextureTransformNode"};
  return types;
}

void MultiTextureTransform::setTextureTransform(const MFNode &value) {
  _textureTransform = value;
}

void MultiTextureTransform::setTextureTransform(MFNode &&value) {
  _textureTransform = std::move(value);
}

std::string MultiTextureTransform::nodeTypeName() const {
  return "MultiTextureTransform";
}

std::string MultiTextureTransform::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion MultiTextureTransform::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &MultiTextureTransform::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTextureTransform>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTextureTransform>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTextureTransform>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTextureTransform>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTextureTransform>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const MultiTextureTransform>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "textureTransform", X3DFieldType::MFNode, AccessType::InputOutput,
        "textureTransform",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTextureTransform>(n).getTextureTransform());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTextureTransform>(n).setTextureTransform(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const MultiTextureTransform>(n).getTextureTransform(),
              &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTextureTransform>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTextureTransform>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTextureTransform>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTextureTransform>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTextureTransform>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTextureTransform>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTextureTransform>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTextureTransform>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const MultiTextureTransform>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTextureTransform>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTextureTransform>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTextureTransform>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTextureTransform>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTextureTransform>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTextureTransform>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void MultiTextureTransform::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createMultiTextureTransform() {
  return std::make_shared<MultiTextureTransform>();
}

static void cloneFields(const MultiTextureTransform &src,
                        MultiTextureTransform &dst, Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setTextureTransform(remap(src.getTextureTransform()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneMultiTextureTransform(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(MultiTextureTransform))
    return nullptr;
  auto dst = std::make_shared<MultiTextureTransform>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const MultiTextureTransform>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
