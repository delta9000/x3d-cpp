#include "x3d/nodes/CollisionSpace.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

CollisionSpace::CollisionSpace() noexcept
    : _collidables{}, _useGeometry{getDefaultUseGeometry()} {}

CollisionSpace::~CollisionSpace() { releaseNodeRefs(_collidables); }

std::string CollisionSpace::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &
CollisionSpace::acceptableCollidablesNodeTypes() {
  static const std::vector<std::string> types = {"X3DNBodyCollisionSpaceNode",
                                                 "X3DNBodyCollidableNode"};
  return types;
}

void CollisionSpace::setCollidables(const MFNode &value) {
  _collidables = value;
}

void CollisionSpace::setCollidables(MFNode &&value) {
  _collidables = std::move(value);
}

SFBool CollisionSpace::getDefaultUseGeometry() { return false; }

std::string CollisionSpace::nodeTypeName() const { return "CollisionSpace"; }

std::string CollisionSpace::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion CollisionSpace::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &CollisionSpace::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n)
                              .X3DNBodyCollisionSpaceNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n)
              .X3DNBodyCollisionSpaceNode::setBboxCenterUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n)
                       .X3DNBodyCollisionSpaceNode::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n)
                              .X3DNBodyCollisionSpaceNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n)
              .X3DNBodyCollisionSpaceNode::setBboxDisplay(
                  std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n)
                       .X3DNBodyCollisionSpaceNode::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n)
                              .X3DNBodyCollisionSpaceNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n)
              .X3DNBodyCollisionSpaceNode::setBboxSizeUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n)
                       .X3DNBodyCollisionSpaceNode::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "collidables", X3DFieldType::MFNode, AccessType::InputOutput,
        "collidables",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n).getCollidables());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).setCollidables(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n).getCollidables(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n)
                              .X3DNBodyCollisionSpaceNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).X3DNBodyCollisionSpaceNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n)
                       .X3DNBodyCollisionSpaceNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionSpace>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "useGeometry", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n).getUseGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).setUseGeometry(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n).getUseGeometry(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n)
                              .X3DNBodyCollisionSpaceNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).X3DNBodyCollisionSpaceNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n)
                       .X3DNBodyCollisionSpaceNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionSpace>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CollisionSpace>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CollisionSpace>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CollisionSpace>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CollisionSpace>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void CollisionSpace::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCollisionSpace() {
  return std::make_shared<CollisionSpace>();
}

static void cloneFields(const CollisionSpace &src, CollisionSpace &dst,
                        Remap &remap) {
  dst.X3DNBodyCollisionSpaceNode::setBboxCenterUnchecked(
      src.X3DNBodyCollisionSpaceNode::getBboxCenter());
  dst.X3DNBodyCollisionSpaceNode::setBboxDisplay(
      src.X3DNBodyCollisionSpaceNode::getBboxDisplay());
  dst.X3DNBodyCollisionSpaceNode::setBboxSizeUnchecked(
      src.X3DNBodyCollisionSpaceNode::getBboxSize());
  dst.setCollidables(remap(src.getCollidables()));
  dst.X3DNBodyCollisionSpaceNode::setEnabled(
      src.X3DNBodyCollisionSpaceNode::getEnabled());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setUseGeometry(src.getUseGeometry());
  dst.X3DNBodyCollisionSpaceNode::setVisible(
      src.X3DNBodyCollisionSpaceNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneCollisionSpace(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(CollisionSpace))
    return nullptr;
  auto dst = std::make_shared<CollisionSpace>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const CollisionSpace>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
