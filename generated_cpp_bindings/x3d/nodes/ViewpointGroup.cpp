#include "x3d/nodes/ViewpointGroup.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ViewpointGroup::ViewpointGroup() noexcept
    : _center{getDefaultCenter()}, _children{}, _description{},
      _displayed{getDefaultDisplayed()},
      _retainUserOffsets{getDefaultRetainUserOffsets()},
      _size{getDefaultSize()} {}

ViewpointGroup::~ViewpointGroup() { releaseNodeRefs(_children); }

std::string ViewpointGroup::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f ViewpointGroup::getDefaultCenter() { return SFVec3f{0, 0, 0}; }

const std::vector<std::string> &ViewpointGroup::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DViewpointNode",
                                                 "ViewpointGroup"};
  return types;
}

void ViewpointGroup::setChildren(const MFNode &value) { _children = value; }

void ViewpointGroup::setChildren(MFNode &&value) {
  _children = std::move(value);
}

void ViewpointGroup::setDescription(const SFString &value) {
  _description = value;
}

void ViewpointGroup::setDescription(SFString &&value) {
  _description = std::move(value);
}

SFBool ViewpointGroup::getDefaultDisplayed() { return true; }

SFBool ViewpointGroup::getDefaultRetainUserOffsets() { return false; }

SFVec3f ViewpointGroup::getDefaultSize() { return SFVec3f{0, 0, 0}; }

std::string ViewpointGroup::nodeTypeName() const { return "ViewpointGroup"; }

std::string ViewpointGroup::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ViewpointGroup::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &ViewpointGroup::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ViewpointGroup>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).setCenter(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).getCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ViewpointGroup>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ViewpointGroup>(n).getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "displayed", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ViewpointGroup>(n).getDisplayed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).setDisplayed(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).getDisplayed(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ViewpointGroup>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ViewpointGroup>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "retainUserOffsets", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ViewpointGroup>(n).getRetainUserOffsets());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).setRetainUserOffsets(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).getRetainUserOffsets(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "size", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ViewpointGroup>(n).getSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).setSize(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).getSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ViewpointGroup>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ViewpointGroup>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ViewpointGroup>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ViewpointGroup>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ViewpointGroup>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ViewpointGroup>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ViewpointGroup>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ViewpointGroup::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createViewpointGroup() {
  return std::make_shared<ViewpointGroup>();
}

static void cloneFields(const ViewpointGroup &src, ViewpointGroup &dst,
                        Remap &remap) {
  dst.setCenter(src.getCenter());
  dst.setChildren(remap(src.getChildren()));
  dst.setDescription(src.getDescription());
  dst.setDisplayed(src.getDisplayed());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRetainUserOffsets(src.getRetainUserOffsets());
  dst.setSize(src.getSize());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneViewpointGroup(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ViewpointGroup))
    return nullptr;
  auto dst = std::make_shared<ViewpointGroup>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ViewpointGroup>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
