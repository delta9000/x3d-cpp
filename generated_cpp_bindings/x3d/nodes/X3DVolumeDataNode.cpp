#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DVolumeDataNode::X3DVolumeDataNode() noexcept
    : _bboxCenter{getDefaultBboxCenter()},
      _bboxDisplay{getDefaultBboxDisplay()}, _bboxSize{getDefaultBboxSize()},
      _dimensions{getDefaultDimensions()}, _visible{getDefaultVisible()} {}

X3DVolumeDataNode::~X3DVolumeDataNode() = default;

SFVec3f X3DVolumeDataNode::getDefaultBboxCenter() { return SFVec3f{0, 0, 0}; }

SFBool X3DVolumeDataNode::getDefaultBboxDisplay() { return false; }

SFVec3f X3DVolumeDataNode::getDefaultBboxSize() { return SFVec3f{-1, -1, -1}; }

SFVec3f X3DVolumeDataNode::getDefaultDimensions() { return SFVec3f{1, 1, 1}; }

void X3DVolumeDataNode::validateDimensions(const SFVec3f &value) {
  if (value.x <= 0.0f)
    throw std::out_of_range("dimensions.x must be greater than 0");

  if (value.y <= 0.0f)
    throw std::out_of_range("dimensions.y must be greater than 0");

  if (value.z <= 0.0f)
    throw std::out_of_range("dimensions.z must be greater than 0");
}

void X3DVolumeDataNode::setDimensions(const SFVec3f &value) {
  validateDimensions(value);
  setDimensionsUnchecked(value);
}

void X3DVolumeDataNode::setDimensionsUnchecked(const SFVec3f &value) {
  _dimensions = value;
}

void X3DVolumeDataNode::setDimensions(SFVec3f &&value) {
  validateDimensions(value);
  _dimensions = std::move(value);
}

SFBool X3DVolumeDataNode::getDefaultVisible() { return true; }

std::string X3DVolumeDataNode::nodeTypeName() const {
  return "X3DVolumeDataNode";
}

std::string X3DVolumeDataNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DVolumeDataNode::introducedIn() const { return X3DVersion{3, 3}; }

const FieldTable &X3DVolumeDataNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DVolumeDataNode>(n).getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DVolumeDataNode>(n).getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DVolumeDataNode>(n).getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "dimensions", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DVolumeDataNode>(n).getDimensions());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).setDimensionsUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).getDimensions(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DVolumeDataNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DVolumeDataNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DVolumeDataNode>(n).getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).setVisible(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DVolumeDataNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DVolumeDataNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DVolumeDataNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DVolumeDataNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DVolumeDataNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DVolumeDataNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DVolumeDataNode>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DVolumeDataNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DVolumeDataNode::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesDimensions(getDimensions(), nodeTypeName(), getDEF(), out);
}

void X3DVolumeDataNode::checkRangesDimensions(
    const SFVec3f &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.x <= 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "dimensions",
                        x3d::core::rangeDetail("dimensions.x", value.x,
                                               "must be greater than 0")});

  if (value.y <= 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "dimensions",
                        x3d::core::rangeDetail("dimensions.y", value.y,
                                               "must be greater than 0")});

  if (value.z <= 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "dimensions",
                        x3d::core::rangeDetail("dimensions.z", value.z,
                                               "must be greater than 0")});
}

} // namespace x3d::nodes
