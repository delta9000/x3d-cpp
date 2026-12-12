#include "x3d/nodes/OpacityMapVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

OpacityMapVolumeStyle::OpacityMapVolumeStyle() noexcept
    : _transferFunction{getDefaultTransferFunction()} {}

OpacityMapVolumeStyle::~OpacityMapVolumeStyle() {
  releaseNodeRefs(_transferFunction);
}

std::string OpacityMapVolumeStyle::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFNode OpacityMapVolumeStyle::getDefaultTransferFunction() { return nullptr; }

const std::vector<std::string> &
OpacityMapVolumeStyle::acceptableTransferFunctionNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode",
                                                 "X3DTexture3DNode"};
  return types;
}

void OpacityMapVolumeStyle::setTransferFunction(const SFNode &value) {
  _transferFunction = value;
}

void OpacityMapVolumeStyle::setTransferFunction(SFNode &&value) {
  _transferFunction = std::move(value);
}

std::string OpacityMapVolumeStyle::nodeTypeName() const {
  return "OpacityMapVolumeStyle";
}

std::string OpacityMapVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion OpacityMapVolumeStyle::introducedIn() const {
  return X3DVersion{3, 3};
}

const FieldTable &OpacityMapVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const OpacityMapVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OpacityMapVolumeStyle>(n)
              .X3DVolumeRenderStyleNode::setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OpacityMapVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OpacityMapVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OpacityMapVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "transferFunction", X3DFieldType::SFNode, AccessType::InputOutput,
        "transferFunction",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OpacityMapVolumeStyle>(n).getTransferFunction());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OpacityMapVolumeStyle>(n).setTransferFunction(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const OpacityMapVolumeStyle>(n).getTransferFunction(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OpacityMapVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OpacityMapVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OpacityMapVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OpacityMapVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<OpacityMapVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const OpacityMapVolumeStyle>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void OpacityMapVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createOpacityMapVolumeStyle() {
  return std::make_shared<OpacityMapVolumeStyle>();
}

static void cloneFields(const OpacityMapVolumeStyle &src,
                        OpacityMapVolumeStyle &dst, Remap &remap) {
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setTransferFunction(remap(src.getTransferFunction()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneOpacityMapVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(OpacityMapVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<OpacityMapVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const OpacityMapVolumeStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
