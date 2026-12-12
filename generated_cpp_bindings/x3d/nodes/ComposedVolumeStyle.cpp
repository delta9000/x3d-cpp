#include "x3d/nodes/ComposedVolumeStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ComposedVolumeStyle::ComposedVolumeStyle() noexcept : _renderStyle{} {}

ComposedVolumeStyle::~ComposedVolumeStyle() { releaseNodeRefs(_renderStyle); }

std::string ComposedVolumeStyle::getContainerFieldType() {
  return "xs:NMTOKEN";
}

const std::vector<std::string> &
ComposedVolumeStyle::acceptableRenderStyleNodeTypes() {
  static const std::vector<std::string> types = {
      "X3DComposableVolumeRenderStyleNode"};
  return types;
}

void ComposedVolumeStyle::setRenderStyle(const MFNode &value) {
  _renderStyle = value;
}

void ComposedVolumeStyle::setRenderStyle(MFNode &&value) {
  _renderStyle = std::move(value);
}

std::string ComposedVolumeStyle::nodeTypeName() const {
  return "ComposedVolumeStyle";
}

std::string ComposedVolumeStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ComposedVolumeStyle::introducedIn() const {
  return X3DVersion{3, 3};
}

const FieldTable &ComposedVolumeStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedVolumeStyle>(n)
                              .X3DVolumeRenderStyleNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedVolumeStyle>(n).X3DVolumeRenderStyleNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedVolumeStyle>(n)
                       .X3DVolumeRenderStyleNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedVolumeStyle>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedVolumeStyle>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedVolumeStyle>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedVolumeStyle>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedVolumeStyle>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ComposedVolumeStyle>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "renderStyle", X3DFieldType::MFNode, AccessType::InputOutput,
        "renderStyle",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedVolumeStyle>(n).getRenderStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedVolumeStyle>(n).setRenderStyle(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedVolumeStyle>(n).getRenderStyle(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedVolumeStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedVolumeStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedVolumeStyle>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedVolumeStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedVolumeStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedVolumeStyle>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedVolumeStyle>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedVolumeStyle>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedVolumeStyle>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedVolumeStyle>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedVolumeStyle>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedVolumeStyle>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedVolumeStyle>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedVolumeStyle>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedVolumeStyle>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ComposedVolumeStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createComposedVolumeStyle() {
  return std::make_shared<ComposedVolumeStyle>();
}

static void cloneFields(const ComposedVolumeStyle &src,
                        ComposedVolumeStyle &dst, Remap &remap) {
  dst.X3DVolumeRenderStyleNode::setEnabled(
      src.X3DVolumeRenderStyleNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRenderStyle(remap(src.getRenderStyle()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneComposedVolumeStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ComposedVolumeStyle))
    return nullptr;
  auto dst = std::make_shared<ComposedVolumeStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ComposedVolumeStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
