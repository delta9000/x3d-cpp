#include "x3d/nodes/LayoutGroup.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

LayoutGroup::LayoutGroup() noexcept
    : _children{}, _layout{getDefaultLayout()},
      _viewport{getDefaultViewport()} {}

LayoutGroup::~LayoutGroup() {
  releaseNodeRefs(_children);
  releaseNodeRefs(_layout);
  releaseNodeRefs(_viewport);
}

std::string LayoutGroup::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &LayoutGroup::acceptableAddChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void LayoutGroup::onAddChildren(const MFNode &value) {
  if (_onAddChildrenHandler)
    _onAddChildrenHandler(value);
}

void LayoutGroup::setOnAddChildrenHandler(
    std::function<void(const MFNode &)> handler) {
  _onAddChildrenHandler = std::move(handler);
}

const std::vector<std::string> &LayoutGroup::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void LayoutGroup::setChildren(const MFNode &value) { _children = value; }

void LayoutGroup::setChildren(MFNode &&value) { _children = std::move(value); }

SFNode LayoutGroup::getDefaultLayout() { return nullptr; }

const std::vector<std::string> &LayoutGroup::acceptableLayoutNodeTypes() {
  static const std::vector<std::string> types = {"X3DLayoutNode"};
  return types;
}

void LayoutGroup::setLayout(const SFNode &value) { _layout = value; }

void LayoutGroup::setLayout(SFNode &&value) { _layout = std::move(value); }

const std::vector<std::string> &
LayoutGroup::acceptableRemoveChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void LayoutGroup::onRemoveChildren(const MFNode &value) {
  if (_onRemoveChildrenHandler)
    _onRemoveChildrenHandler(value);
}

void LayoutGroup::setOnRemoveChildrenHandler(
    std::function<void(const MFNode &)> handler) {
  _onRemoveChildrenHandler = std::move(handler);
}

SFNode LayoutGroup::getDefaultViewport() { return nullptr; }

const std::vector<std::string> &LayoutGroup::acceptableViewportNodeTypes() {
  static const std::vector<std::string> types = {"X3DViewportNode"};
  return types;
}

void LayoutGroup::setViewport(const SFNode &value) { _viewport = value; }

void LayoutGroup::setViewport(SFNode &&value) { _viewport = std::move(value); }

std::string LayoutGroup::nodeTypeName() const { return "LayoutGroup"; }

std::string LayoutGroup::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion LayoutGroup::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &LayoutGroup::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{"addChildren", X3DFieldType::MFNode,
                          AccessType::InputOnly, "addChildren",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<LayoutGroup>(n).onAddChildren(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutGroup>(n).X3DGroupingNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DGroupingNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const LayoutGroup>(n).X3DGroupingNode::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutGroup>(n).X3DGroupingNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DGroupingNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const LayoutGroup>(n).X3DGroupingNode::getBboxDisplay(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutGroup>(n).X3DGroupingNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DGroupingNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const LayoutGroup>(n).X3DGroupingNode::getBboxSize(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutGroup>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutGroup>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "layout", X3DFieldType::SFNode, AccessType::InputOutput, "layout",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutGroup>(n).getLayout());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).setLayout(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).getLayout(), &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutGroup>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{"removeChildren", X3DFieldType::MFNode,
                          AccessType::InputOnly, "removeChildren",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<LayoutGroup>(n).onRemoveChildren(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "viewport", X3DFieldType::SFNode, AccessType::InputOutput, "viewport",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutGroup>(n).getViewport());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).setViewport(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).getViewport(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutGroup>(n).X3DGroupingNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DGroupingNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).X3DGroupingNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutGroup>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutGroup>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutGroup>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutGroup>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutGroup>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutGroup>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutGroup>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void LayoutGroup::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createLayoutGroup() {
  return std::make_shared<LayoutGroup>();
}

static void cloneFields(const LayoutGroup &src, LayoutGroup &dst,
                        Remap &remap) {
  dst.X3DGroupingNode::setBboxCenterUnchecked(
      src.X3DGroupingNode::getBboxCenter());
  dst.X3DGroupingNode::setBboxDisplay(src.X3DGroupingNode::getBboxDisplay());
  dst.X3DGroupingNode::setBboxSizeUnchecked(src.X3DGroupingNode::getBboxSize());
  dst.setChildren(remap(src.getChildren()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLayout(remap(src.getLayout()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setViewport(remap(src.getViewport()));
  dst.X3DGroupingNode::setVisible(src.X3DGroupingNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneLayoutGroup(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(LayoutGroup))
    return nullptr;
  auto dst = std::make_shared<LayoutGroup>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const LayoutGroup>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
