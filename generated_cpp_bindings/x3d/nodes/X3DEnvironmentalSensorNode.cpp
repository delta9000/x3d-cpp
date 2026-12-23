#include "x3d/nodes/X3DEnvironmentalSensorNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DEnvironmentalSensorNode::X3DEnvironmentalSensorNode() noexcept
    : _size{getDefaultSize()} {}

X3DEnvironmentalSensorNode::~X3DEnvironmentalSensorNode() = default;

SFVec3f X3DEnvironmentalSensorNode::getDefaultSize() {
  return SFVec3f{0, 0, 0};
}

void X3DEnvironmentalSensorNode::validateSize(const SFVec3f &value) {
  if (value.x == -1.0f && value.y == -1.0f && value.z == -1.0f)
    return; // unbounded

  if (value.x < 0.0f)
    throw std::out_of_range("size.x must be at least 0");

  if (value.y < 0.0f)
    throw std::out_of_range("size.y must be at least 0");

  if (value.z < 0.0f)
    throw std::out_of_range("size.z must be at least 0");
}

void X3DEnvironmentalSensorNode::setSize(const SFVec3f &value) {
  validateSize(value);
  setSizeUnchecked(value);
}

void X3DEnvironmentalSensorNode::setSizeUnchecked(const SFVec3f &value) {
  _size = value;
}

void X3DEnvironmentalSensorNode::setSize(SFVec3f &&value) {
  validateSize(value);
  _size = std::move(value);
}

std::string X3DEnvironmentalSensorNode::nodeTypeName() const {
  return "X3DEnvironmentalSensorNode";
}

std::string X3DEnvironmentalSensorNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DEnvironmentalSensorNode::introducedIn() const {
  return X3DVersion{3, 0};
}

const FieldTable &X3DEnvironmentalSensorNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DEnvironmentalSensorNode>(n)
                              .X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DEnvironmentalSensorNode>(n)
                       .X3DSensorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DEnvironmentalSensorNode>(n)
                              .X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DEnvironmentalSensorNode>(n)
                       .X3DSensorNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DEnvironmentalSensorNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DEnvironmentalSensorNode>(n).X3DNode::getIS(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DEnvironmentalSensorNode>(n)
                              .X3DSensorNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DSensorNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DEnvironmentalSensorNode>(n)
                       .X3DSensorNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DEnvironmentalSensorNode>(n)
                              .X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DEnvironmentalSensorNode>(n)
                       .X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "size", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DEnvironmentalSensorNode>(n).getSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).setSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DEnvironmentalSensorNode>(n).getSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DEnvironmentalSensorNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DEnvironmentalSensorNode>(n).X3DNode::getDEF(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DEnvironmentalSensorNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DEnvironmentalSensorNode>(n).X3DNode::getUSE(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DEnvironmentalSensorNode>(n)
                              .X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DEnvironmentalSensorNode>(n)
                       .X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DEnvironmentalSensorNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DEnvironmentalSensorNode>(n).X3DNode::getId(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DEnvironmentalSensorNode>(n)
                              .X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DEnvironmentalSensorNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DEnvironmentalSensorNode>(n)
                       .X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DEnvironmentalSensorNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DEnvironmentalSensorNode::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesSize(getSize(), nodeTypeName(), getDEF(), out);
}

void X3DEnvironmentalSensorNode::checkRangesSize(
    const SFVec3f &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.x == -1.0f && value.y == -1.0f && value.z == -1.0f)
    return; // unbounded

  if (value.x < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "size",
        x3d::core::rangeDetail("size.x", value.x, "must be at least 0")});

  if (value.y < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "size",
        x3d::core::rangeDetail("size.y", value.y, "must be at least 0")});

  if (value.z < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "size",
        x3d::core::rangeDetail("size.z", value.z, "must be at least 0")});
}

} // namespace x3d::nodes
