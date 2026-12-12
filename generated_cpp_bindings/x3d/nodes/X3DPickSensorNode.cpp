#include "x3d/nodes/X3DPickSensorNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DPickSensorNode::X3DPickSensorNode()
    : _intersectionType{getDefaultIntersectionType()},
      _objectType{getDefaultObjectType()}, _pickedGeometry{},
      _pickingGeometry{getDefaultPickingGeometry()}, _pickTarget{},
      _sortOrder{getDefaultSortOrder()} {}

X3DPickSensorNode::~X3DPickSensorNode() {
  releaseNodeRefs(_pickedGeometry);
  releaseNodeRefs(_pickingGeometry);
  releaseNodeRefs(_pickTarget);
}

SFString X3DPickSensorNode::getDefaultIntersectionType() { return "BOUNDS"; }

void X3DPickSensorNode::setIntersectionTypeUnchecked(const SFString &value) {
  _intersectionType = value;
}

PickSensorMatchCriterionChoices X3DPickSensorNode::getDefaultMatchCriterion() {
  return PickSensorMatchCriterionChoices::MATCH_ANY;
}

MFString X3DPickSensorNode::getDefaultObjectType() {
  return std::vector<std::string>{"ALL"};
}

void X3DPickSensorNode::setObjectType(const MFString &value) {
  _objectType = value;
}

void X3DPickSensorNode::setObjectType(MFString &&value) {
  _objectType = std::move(value);
}

const std::vector<std::string> &
X3DPickSensorNode::acceptablePickedGeometryNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void X3DPickSensorNode::emitPickedGeometry(const MFNode &value) {
  _pickedGeometry = value;
}

SFNode X3DPickSensorNode::getDefaultPickingGeometry() { return nullptr; }

const std::vector<std::string> &
X3DPickSensorNode::acceptablePickingGeometryNodeTypes() {
  static const std::vector<std::string> types = {"X3DGeometryNode"};
  return types;
}

void X3DPickSensorNode::setPickingGeometry(const SFNode &value) {
  _pickingGeometry = value;
}

void X3DPickSensorNode::setPickingGeometry(SFNode &&value) {
  _pickingGeometry = std::move(value);
}

const std::vector<std::string> &
X3DPickSensorNode::acceptablePickTargetNodeTypes() {
  static const std::vector<std::string> types = {"X3DGroupingNode",
                                                 "X3DShapeNode", "Inline"};
  return types;
}

void X3DPickSensorNode::setPickTarget(const MFNode &value) {
  _pickTarget = value;
}

void X3DPickSensorNode::setPickTarget(MFNode &&value) {
  _pickTarget = std::move(value);
}

SFString X3DPickSensorNode::getDefaultSortOrder() { return "CLOSEST"; }

void X3DPickSensorNode::setSortOrderUnchecked(const SFString &value) {
  _sortOrder = value;
}

std::string X3DPickSensorNode::nodeTypeName() const {
  return "X3DPickSensorNode";
}

std::string X3DPickSensorNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DPickSensorNode::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &X3DPickSensorNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DPickSensorNode>(n)
                              .X3DSensorNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).X3DSensorNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n)
                       .X3DSensorNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).X3DSensorNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).X3DSensorNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DPickSensorNode>(n).X3DSensorNode::getEnabled(),
              &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "intersectionType", X3DFieldType::SFString, AccessType::InitializeOnly,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).getIntersectionType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).setIntersectionTypeUnchecked(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).getIntersectionType(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(
        FieldInfo{"isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const X3DPickSensorNode>(n)
                                        .X3DSensorNode::getIsActive());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<X3DPickSensorNode>(n).X3DSensorNode::emitIsActive(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const X3DPickSensorNode>(n)
                                 .X3DSensorNode::getIsActive(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "matchCriterion", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).getMatchCriterion());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).setMatchCriterion(
              std::any_cast<PickSensorMatchCriterionChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const X3DPickSensorNode>(n).getMatchCriterion());
        },

        [](X3DNode &n, const std::string &s) {
          PickSensorMatchCriterionChoices ev;
          if (from_string(s, ev))
            nodeCast<X3DPickSensorNode>(n).setMatchCriterion(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).getMatchCriterion(),
                  &typeid(PickSensorMatchCriterionChoices)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<PickSensorMatchCriterionChoices>::values)});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "objectType", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DPickSensorNode>(n).getObjectType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).setObjectType(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).getObjectType(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "pickedGeometry", X3DFieldType::MFNode, AccessType::OutputOnly,
        "pickedGeometry",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).getPickedGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).emitPickedGeometry(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).getPickedGeometry(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "pickingGeometry", X3DFieldType::SFNode, AccessType::InputOutput,
        "pickingGeometry",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).getPickingGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).setPickingGeometry(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).getPickingGeometry(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "pickTarget", X3DFieldType::MFNode, AccessType::InputOutput,
        "pickTarget",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DPickSensorNode>(n).getPickTarget());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).setPickTarget(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).getPickTarget(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "sortOrder", X3DFieldType::SFString, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DPickSensorNode>(n).getSortOrder());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).setSortOrderUnchecked(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).getSortOrder(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DPickSensorNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DPickSensorNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DPickSensorNode>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DPickSensorNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
