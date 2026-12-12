#include "x3d/nodes/LayoutLayer.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

LayoutLayer::LayoutLayer() : _children{}, _layout{getDefaultLayout()} {}

LayoutLayer::~LayoutLayer() {
  releaseNodeRefs(_children);
  releaseNodeRefs(_layout);
}

std::string LayoutLayer::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &LayoutLayer::acceptableAddChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void LayoutLayer::onAddChildren(const MFNode &value) {
  if (_onAddChildrenHandler)
    _onAddChildrenHandler(value);
}

void LayoutLayer::setOnAddChildrenHandler(
    std::function<void(const MFNode &)> handler) {
  _onAddChildrenHandler = std::move(handler);
}

const std::vector<std::string> &LayoutLayer::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void LayoutLayer::setChildren(const MFNode &value) { _children = value; }

void LayoutLayer::setChildren(MFNode &&value) { _children = std::move(value); }

SFNode LayoutLayer::getDefaultLayout() { return nullptr; }

const std::vector<std::string> &LayoutLayer::acceptableLayoutNodeTypes() {
  static const std::vector<std::string> types = {"X3DLayoutNode"};
  return types;
}

void LayoutLayer::setLayout(const SFNode &value) { _layout = value; }

void LayoutLayer::setLayout(SFNode &&value) { _layout = std::move(value); }

const std::vector<std::string> &
LayoutLayer::acceptableRemoveChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void LayoutLayer::onRemoveChildren(const MFNode &value) {
  if (_onRemoveChildrenHandler)
    _onRemoveChildrenHandler(value);
}

void LayoutLayer::setOnRemoveChildrenHandler(
    std::function<void(const MFNode &)> handler) {
  _onRemoveChildrenHandler = std::move(handler);
}

std::string LayoutLayer::nodeTypeName() const { return "LayoutLayer"; }

std::string LayoutLayer::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion LayoutLayer::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &LayoutLayer::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{"addChildren", X3DFieldType::MFNode,
                          AccessType::InputOnly, "addChildren",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<LayoutLayer>(n).onAddChildren(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutLayer>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutLayer>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "layout", X3DFieldType::SFNode, AccessType::InputOutput, "layout",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutLayer>(n).getLayout());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).setLayout(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).getLayout(), &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutLayer>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "objectType", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutLayer>(n).X3DLayerNode::getObjectType());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DLayerNode::setObjectType(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DLayerNode::getObjectType(),
                  &typeid(MFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "pickable", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutLayer>(n).X3DLayerNode::getPickable());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DLayerNode::setPickable(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DLayerNode::getPickable(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{"removeChildren", X3DFieldType::MFNode,
                          AccessType::InputOnly, "removeChildren",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<LayoutLayer>(n).onRemoveChildren(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "viewport", X3DFieldType::SFNode, AccessType::InputOutput, "viewport",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutLayer>(n).X3DLayerNode::getViewport());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DLayerNode::setViewport(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DLayerNode::getViewport(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const LayoutLayer>(n).X3DLayerNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DLayerNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DLayerNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutLayer>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutLayer>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutLayer>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutLayer>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const LayoutLayer>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<LayoutLayer>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const LayoutLayer>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void LayoutLayer::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createLayoutLayer() {
  return std::make_shared<LayoutLayer>();
}

static void cloneFields(const LayoutLayer &src, LayoutLayer &dst,
                        Remap &remap) {
  dst.setChildren(remap(src.getChildren()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLayout(remap(src.getLayout()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DLayerNode::setObjectType(src.X3DLayerNode::getObjectType());
  dst.X3DLayerNode::setPickable(src.X3DLayerNode::getPickable());
  dst.X3DLayerNode::setViewport(remap(src.X3DLayerNode::getViewport()));
  dst.X3DLayerNode::setVisible(src.X3DLayerNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneLayoutLayer(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(LayoutLayer))
    return nullptr;
  auto dst = std::make_shared<LayoutLayer>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const LayoutLayer>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
