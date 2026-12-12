#include "x3d/nodes/Transform.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

Transform::Transform() noexcept
    : _center{getDefaultCenter()}, _rotation{getDefaultRotation()},
      _scale{getDefaultScale()},
      _scaleOrientation{getDefaultScaleOrientation()},
      _translation{getDefaultTranslation()} {}

Transform::~Transform() = default;

std::string Transform::getContainerFieldType() {
  return "containerFieldChoicesGroupLODShapeTransformSwitch";
}

SFVec3f Transform::getDefaultCenter() { return SFVec3f{0, 0, 0}; }

SFRotation Transform::getDefaultRotation() { return SFRotation{0, 0, 1, 0}; }

SFVec3f Transform::getDefaultScale() { return SFVec3f{1, 1, 1}; }

SFRotation Transform::getDefaultScaleOrientation() {
  return SFRotation{0, 0, 1, 0};
}

SFVec3f Transform::getDefaultTranslation() { return SFVec3f{0, 0, 0}; }

std::string Transform::nodeTypeName() const { return "Transform"; }

std::string Transform::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Transform::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Transform::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(
        FieldInfo{"addChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "addChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<Transform>(n).X3DGroupingNode::onAddChildren(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Transform>(n).X3DGroupingNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DGroupingNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Transform>(n).X3DGroupingNode::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Transform>(n).X3DGroupingNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DGroupingNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const Transform>(n).X3DGroupingNode::getBboxDisplay(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Transform>(n).X3DGroupingNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DGroupingNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DGroupingNode::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).setCenter(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).getCenter(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Transform>(n).X3DGroupingNode::getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DGroupingNode::setChildren(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DGroupingNode::getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"removeChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "removeChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<Transform>(n).X3DGroupingNode::onRemoveChildren(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).getRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).setRotation(std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).getRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scale", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).getScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).setScale(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).getScale(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "scaleOrientation", X3DFieldType::SFRotation, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).getScaleOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).setScaleOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).getScaleOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "translation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).getTranslation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).setTranslation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).getTranslation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const Transform>(n).X3DGroupingNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DGroupingNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DGroupingNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Transform>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Transform>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Transform>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Transform::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTransform() {
  return std::make_shared<Transform>();
}

static void cloneFields(const Transform &src, Transform &dst, Remap &remap) {
  dst.X3DGroupingNode::setBboxCenterUnchecked(
      src.X3DGroupingNode::getBboxCenter());
  dst.X3DGroupingNode::setBboxDisplay(src.X3DGroupingNode::getBboxDisplay());
  dst.X3DGroupingNode::setBboxSizeUnchecked(src.X3DGroupingNode::getBboxSize());
  dst.setCenter(src.getCenter());
  dst.X3DGroupingNode::setChildren(remap(src.X3DGroupingNode::getChildren()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRotation(src.getRotation());
  dst.setScale(src.getScale());
  dst.setScaleOrientation(src.getScaleOrientation());
  dst.setTranslation(src.getTranslation());
  dst.X3DGroupingNode::setVisible(src.X3DGroupingNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTransform(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Transform))
    return nullptr;
  auto dst = std::make_shared<Transform>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Transform>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
