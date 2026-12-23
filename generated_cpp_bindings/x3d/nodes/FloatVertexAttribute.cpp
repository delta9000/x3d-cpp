#include "x3d/nodes/FloatVertexAttribute.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

FloatVertexAttribute::FloatVertexAttribute() noexcept
    : _numComponents{getDefaultNumComponents()}, _value{} {}

FloatVertexAttribute::~FloatVertexAttribute() = default;

std::string FloatVertexAttribute::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFInt32 FloatVertexAttribute::getDefaultNumComponents() { return 4; }

void FloatVertexAttribute::setValue(const MFFloat &value) { _value = value; }

void FloatVertexAttribute::setValue(MFFloat &&value) {
  _value = std::move(value);
}

std::string FloatVertexAttribute::nodeTypeName() const {
  return "FloatVertexAttribute";
}

std::string FloatVertexAttribute::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion FloatVertexAttribute::introducedIn() const {
  return X3DVersion{3, 1};
}

const FieldTable &FloatVertexAttribute::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FloatVertexAttribute>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FloatVertexAttribute>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FloatVertexAttribute>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const FloatVertexAttribute>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FloatVertexAttribute>(n)
                              .X3DVertexAttributeNode::getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n)
              .X3DVertexAttributeNode::setNameUnchecked(
                  std::any_cast<xs_nmtoken>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FloatVertexAttribute>(n)
                       .X3DVertexAttributeNode::getName(),
                  &typeid(xs_nmtoken)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "numComponents", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FloatVertexAttribute>(n).getNumComponents());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n).setNumComponentsUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FloatVertexAttribute>(n).getNumComponents(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "value", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FloatVertexAttribute>(n).getValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n).setValue(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FloatVertexAttribute>(n).getValue(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FloatVertexAttribute>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FloatVertexAttribute>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FloatVertexAttribute>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FloatVertexAttribute>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FloatVertexAttribute>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FloatVertexAttribute>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FloatVertexAttribute>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FloatVertexAttribute>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FloatVertexAttribute>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FloatVertexAttribute>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FloatVertexAttribute>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void FloatVertexAttribute::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void FloatVertexAttribute::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesNumComponents(getNumComponents(), nodeTypeName(), getDEF(), out);
}

void FloatVertexAttribute::checkRangesNumComponents(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 1)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "numComponents",
        x3d::core::rangeDetail("numComponents", value, "must be at least 1")});
  if (value > 4)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "numComponents",
        x3d::core::rangeDetail("numComponents", value, "must be at most 4")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createFloatVertexAttribute() {
  return std::make_shared<FloatVertexAttribute>();
}

static void cloneFields(const FloatVertexAttribute &src,
                        FloatVertexAttribute &dst, Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DVertexAttributeNode::setNameUnchecked(
      src.X3DVertexAttributeNode::getName());
  dst.setNumComponentsUnchecked(src.getNumComponents());
  dst.shareValue(src);
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneFloatVertexAttribute(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(FloatVertexAttribute))
    return nullptr;
  auto dst = std::make_shared<FloatVertexAttribute>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const FloatVertexAttribute>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
