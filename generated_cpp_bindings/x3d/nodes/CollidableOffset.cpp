#include "x3d/nodes/CollidableOffset.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

CollidableOffset::CollidableOffset() noexcept
    : _collidable{getDefaultCollidable()} {}

CollidableOffset::~CollidableOffset() { releaseNodeRefs(_collidable); }

std::string CollidableOffset::getContainerFieldType() { return "xs:NMTOKEN"; }

SFNode CollidableOffset::getDefaultCollidable() { return nullptr; }

const std::vector<std::string> &
CollidableOffset::acceptableCollidableNodeTypes() {
  static const std::vector<std::string> types = {"X3DNBodyCollidableNode"};
  return types;
}

void CollidableOffset::setCollidableUnchecked(const SFNode &value) {
  _collidable = value;
}

std::string CollidableOffset::nodeTypeName() const {
  return "CollidableOffset";
}

std::string CollidableOffset::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion CollidableOffset::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &CollidableOffset::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n)
                              .X3DNBodyCollidableNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n)
              .X3DNBodyCollidableNode::setBboxCenterUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n)
                       .X3DNBodyCollidableNode::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n)
                              .X3DNBodyCollidableNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNBodyCollidableNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n)
                       .X3DNBodyCollidableNode::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n)
                              .X3DNBodyCollidableNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n)
              .X3DNBodyCollidableNode::setBboxSizeUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n)
                       .X3DNBodyCollidableNode::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "collidable", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "collidable",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n).getCollidable());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).setCollidableUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n).getCollidable(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n)
                              .X3DNBodyCollidableNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNBodyCollidableNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n)
                       .X3DNBodyCollidableNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollidableOffset>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "rotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n)
                              .X3DNBodyCollidableNode::getRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNBodyCollidableNode::setRotation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n)
                       .X3DNBodyCollidableNode::getRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "translation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n)
                              .X3DNBodyCollidableNode::getTranslation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNBodyCollidableNode::setTranslation(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n)
                       .X3DNBodyCollidableNode::getTranslation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n)
                              .X3DNBodyCollidableNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNBodyCollidableNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n)
                       .X3DNBodyCollidableNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollidableOffset>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollidableOffset>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollidableOffset>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollidableOffset>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollidableOffset>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollidableOffset>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollidableOffset>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void CollidableOffset::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCollidableOffset() {
  return std::make_shared<CollidableOffset>();
}

static void cloneFields(const CollidableOffset &src, CollidableOffset &dst,
                        Remap &remap) {
  dst.X3DNBodyCollidableNode::setBboxCenterUnchecked(
      src.X3DNBodyCollidableNode::getBboxCenter());
  dst.X3DNBodyCollidableNode::setBboxDisplay(
      src.X3DNBodyCollidableNode::getBboxDisplay());
  dst.X3DNBodyCollidableNode::setBboxSizeUnchecked(
      src.X3DNBodyCollidableNode::getBboxSize());
  dst.setCollidableUnchecked(remap(src.getCollidable()));
  dst.X3DNBodyCollidableNode::setEnabled(
      src.X3DNBodyCollidableNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DNBodyCollidableNode::setRotation(
      src.X3DNBodyCollidableNode::getRotation());
  dst.X3DNBodyCollidableNode::setTranslation(
      src.X3DNBodyCollidableNode::getTranslation());
  dst.X3DNBodyCollidableNode::setVisible(
      src.X3DNBodyCollidableNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneCollidableOffset(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(CollidableOffset))
    return nullptr;
  auto dst = std::make_shared<CollidableOffset>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const CollidableOffset>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
