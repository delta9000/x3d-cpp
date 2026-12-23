#include "x3d/nodes/LineProperties.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>

namespace x3d::nodes {
using namespace x3d::core;

LineProperties::LineProperties() noexcept
    : _applied{getDefaultApplied()}, _linetype{getDefaultLinetype()},
      _linewidthScaleFactor{getDefaultLinewidthScaleFactor()} {}

LineProperties::~LineProperties() = default;

std::string LineProperties::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool LineProperties::getDefaultApplied() { return true; }

SFInt32 LineProperties::getDefaultLinetype() { return 1; }

void LineProperties::validateLinetype(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("linetype must be at least 0");
}

void LineProperties::setLinetype(const SFInt32 &value) {
  validateLinetype(value);
  setLinetypeUnchecked(value);
}

void LineProperties::setLinetypeUnchecked(const SFInt32 &value) {
  _linetype = value;
}

SFFloat LineProperties::getDefaultLinewidthScaleFactor() { return 0; }

std::string LineProperties::nodeTypeName() const { return "LineProperties"; }

std::string LineProperties::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion LineProperties::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &LineProperties::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "applied", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineProperties>(n).getApplied());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).setApplied(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).getApplied(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineProperties>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "linetype", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineProperties>(n).getLinetype());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).setLinetypeUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).getLinetype(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "linewidthScaleFactor", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LineProperties>(n).getLinewidthScaleFactor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).setLinewidthScaleFactor(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).getLinewidthScaleFactor(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LineProperties>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineProperties>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineProperties>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LineProperties>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LineProperties>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LineProperties>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LineProperties>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LineProperties>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void LineProperties::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void LineProperties::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesLinetype(getLinetype(), nodeTypeName(), getDEF(), out);
}

void LineProperties::checkRangesLinetype(const SFInt32 &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "linetype",
        x3d::core::rangeDetail("linetype", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createLineProperties() {
  return std::make_shared<LineProperties>();
}

static void cloneFields(const LineProperties &src, LineProperties &dst,
                        Remap &remap) {
  dst.setApplied(src.getApplied());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLinetypeUnchecked(src.getLinetype());
  dst.setLinewidthScaleFactor(src.getLinewidthScaleFactor());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneLineProperties(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(LineProperties))
    return nullptr;
  auto dst = std::make_shared<LineProperties>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const LineProperties>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
