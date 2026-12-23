#include "x3d/nodes/X3DOneSidedMaterialNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DOneSidedMaterialNode::X3DOneSidedMaterialNode() noexcept
    : _emissiveTextureMapping{}, _normalScale{getDefaultNormalScale()},
      _normalTextureMapping{} {}

X3DOneSidedMaterialNode::~X3DOneSidedMaterialNode() = default;

void X3DOneSidedMaterialNode::setEmissiveTextureMapping(const SFString &value) {
  _emissiveTextureMapping = value;
}

void X3DOneSidedMaterialNode::setEmissiveTextureMapping(SFString &&value) {
  _emissiveTextureMapping = std::move(value);
}

SFFloat X3DOneSidedMaterialNode::getDefaultNormalScale() { return 1; }

void X3DOneSidedMaterialNode::validateNormalScale(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("normalScale must be at least 0");
}

void X3DOneSidedMaterialNode::setNormalScale(const SFFloat &value) {
  validateNormalScale(value);
  setNormalScaleUnchecked(value);
}

void X3DOneSidedMaterialNode::setNormalScaleUnchecked(const SFFloat &value) {
  _normalScale = value;
}

void X3DOneSidedMaterialNode::setNormalTextureMapping(const SFString &value) {
  _normalTextureMapping = value;
}

void X3DOneSidedMaterialNode::setNormalTextureMapping(SFString &&value) {
  _normalTextureMapping = std::move(value);
}

std::string X3DOneSidedMaterialNode::nodeTypeName() const {
  return "X3DOneSidedMaterialNode";
}

std::string X3DOneSidedMaterialNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DOneSidedMaterialNode::introducedIn() const {
  return X3DVersion{4, 0};
}

const FieldTable &X3DOneSidedMaterialNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "emissiveTextureMapping", X3DFieldType::SFString,
        AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DOneSidedMaterialNode>(n)
                              .getEmissiveTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).setEmissiveTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DOneSidedMaterialNode>(n)
                       .getEmissiveTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DOneSidedMaterialNode>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DOneSidedMaterialNode>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalScale", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DOneSidedMaterialNode>(n).getNormalScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).setNormalScaleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DOneSidedMaterialNode>(n).getNormalScale(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "normalTextureMapping", X3DFieldType::SFString, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DOneSidedMaterialNode>(n)
                              .getNormalTextureMapping());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).setNormalTextureMapping(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DOneSidedMaterialNode>(n)
                       .getNormalTextureMapping(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DOneSidedMaterialNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DOneSidedMaterialNode>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DOneSidedMaterialNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DOneSidedMaterialNode::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesNormalScale(getNormalScale(), nodeTypeName(), getDEF(), out);
}

void X3DOneSidedMaterialNode::checkRangesNormalScale(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "normalScale",
        x3d::core::rangeDetail("normalScale", value, "must be at least 0")});
}

} // namespace x3d::nodes
