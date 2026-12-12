#include "x3d/nodes/X3DGroupingNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DGroupingNode::X3DGroupingNode() noexcept
    : _bboxCenter{getDefaultBboxCenter()},
      _bboxDisplay{getDefaultBboxDisplay()}, _bboxSize{getDefaultBboxSize()},
      _children{}, _visible{getDefaultVisible()} {}

X3DGroupingNode::~X3DGroupingNode() { releaseNodeRefs(_children); }

const std::vector<std::string> &
X3DGroupingNode::acceptableAddChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void X3DGroupingNode::onAddChildren(const MFNode &value) {
  if (_onAddChildrenHandler)
    _onAddChildrenHandler(value);
}

void X3DGroupingNode::setOnAddChildrenHandler(
    std::function<void(const MFNode &)> handler) {
  _onAddChildrenHandler = std::move(handler);
}

SFVec3f X3DGroupingNode::getDefaultBboxCenter() { return SFVec3f{0, 0, 0}; }

SFBool X3DGroupingNode::getDefaultBboxDisplay() { return false; }

SFVec3f X3DGroupingNode::getDefaultBboxSize() { return SFVec3f{-1, -1, -1}; }

const std::vector<std::string> &X3DGroupingNode::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void X3DGroupingNode::setChildren(const MFNode &value) { _children = value; }

void X3DGroupingNode::setChildren(MFNode &&value) {
  _children = std::move(value);
}

const std::vector<std::string> &
X3DGroupingNode::acceptableRemoveChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void X3DGroupingNode::onRemoveChildren(const MFNode &value) {
  if (_onRemoveChildrenHandler)
    _onRemoveChildrenHandler(value);
}

void X3DGroupingNode::setOnRemoveChildrenHandler(
    std::function<void(const MFNode &)> handler) {
  _onRemoveChildrenHandler = std::move(handler);
}

SFBool X3DGroupingNode::getDefaultVisible() { return true; }

std::string X3DGroupingNode::nodeTypeName() const { return "X3DGroupingNode"; }

std::string X3DGroupingNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DGroupingNode::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &X3DGroupingNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{"addChildren", X3DFieldType::MFNode,
                          AccessType::InputOnly, "addChildren",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<X3DGroupingNode>(n).onAddChildren(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DGroupingNode>(n).getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DGroupingNode>(n).getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).setBboxDisplay(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DGroupingNode>(n).getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DGroupingNode>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DGroupingNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DGroupingNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{"removeChildren", X3DFieldType::MFNode,
                          AccessType::InputOnly, "removeChildren",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<X3DGroupingNode>(n).onRemoveChildren(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DGroupingNode>(n).getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).setVisible(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DGroupingNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DGroupingNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DGroupingNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DGroupingNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DGroupingNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DGroupingNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DGroupingNode>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DGroupingNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
