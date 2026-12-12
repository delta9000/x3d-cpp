#include "x3d/nodes/StaticGroup.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

StaticGroup::StaticGroup() noexcept : _children{} {}

StaticGroup::~StaticGroup() { releaseNodeRefs(_children); }

std::string StaticGroup::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &StaticGroup::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"X3DChildNode"};
  return types;
}

void StaticGroup::setChildrenUnchecked(const MFNode &value) {
  _children = value;
}

std::string StaticGroup::nodeTypeName() const { return "StaticGroup"; }

std::string StaticGroup::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion StaticGroup::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &StaticGroup::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StaticGroup>(n).X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DBoundedObject::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const StaticGroup>(n).X3DBoundedObject::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StaticGroup>(n)
                              .X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StaticGroup>(n)
                       .X3DBoundedObject::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StaticGroup>(n).X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DBoundedObject::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const StaticGroup>(n).X3DBoundedObject::getBboxSize(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InitializeOnly,
        "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StaticGroup>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).setChildrenUnchecked(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StaticGroup>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StaticGroup>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StaticGroup>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StaticGroup>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StaticGroup>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const StaticGroup>(n).X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const StaticGroup>(n).X3DBoundedObject::getVisible(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StaticGroup>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StaticGroup>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StaticGroup>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StaticGroup>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StaticGroup>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StaticGroup>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StaticGroup>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StaticGroup>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const StaticGroup>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<StaticGroup>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const StaticGroup>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void StaticGroup::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createStaticGroup() {
  return std::make_shared<StaticGroup>();
}

static void cloneFields(const StaticGroup &src, StaticGroup &dst,
                        Remap &remap) {
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.setChildrenUnchecked(remap(src.getChildren()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneStaticGroup(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(StaticGroup))
    return nullptr;
  auto dst = std::make_shared<StaticGroup>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const StaticGroup>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
