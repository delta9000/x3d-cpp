#include "x3d/nodes/X3DNBodyCollidableNode.hpp"

#include "x3d/core/X3DReflection.hpp"

namespace x3d::nodes {
using namespace x3d::core;

X3DNBodyCollidableNode::X3DNBodyCollidableNode() noexcept
    : _bboxCenter{getDefaultBboxCenter()},
      _bboxDisplay{getDefaultBboxDisplay()}, _bboxSize{getDefaultBboxSize()},
      _enabled{getDefaultEnabled()}, _rotation{getDefaultRotation()},
      _translation{getDefaultTranslation()}, _visible{getDefaultVisible()} {}

X3DNBodyCollidableNode::~X3DNBodyCollidableNode() = default;

SFVec3f X3DNBodyCollidableNode::getDefaultBboxCenter() {
  return SFVec3f{0, 0, 0};
}

SFBool X3DNBodyCollidableNode::getDefaultBboxDisplay() { return false; }

SFVec3f X3DNBodyCollidableNode::getDefaultBboxSize() {
  return SFVec3f{-1, -1, -1};
}

SFBool X3DNBodyCollidableNode::getDefaultEnabled() { return true; }

SFRotation X3DNBodyCollidableNode::getDefaultRotation() {
  return SFRotation{0, 0, 1, 0};
}

SFVec3f X3DNBodyCollidableNode::getDefaultTranslation() {
  return SFVec3f{0, 0, 0};
}

SFBool X3DNBodyCollidableNode::getDefaultVisible() { return true; }

std::string X3DNBodyCollidableNode::nodeTypeName() const {
  return "X3DNBodyCollidableNode";
}

std::string X3DNBodyCollidableNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DNBodyCollidableNode::introducedIn() const {
  return X3DVersion{3, 2};
}

const FieldTable &X3DNBodyCollidableNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "rotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).getRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).setRotation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).getRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "translation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).getTranslation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).setTranslation(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).getTranslation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DNBodyCollidableNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DNBodyCollidableNode>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DNBodyCollidableNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
