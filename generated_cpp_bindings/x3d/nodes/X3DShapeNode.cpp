#include "x3d/nodes/X3DShapeNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DShapeNode::X3DShapeNode() noexcept
    : _appearance{getDefaultAppearance()}, _bboxCenter{getDefaultBboxCenter()},
      _bboxDisplay{getDefaultBboxDisplay()}, _bboxSize{getDefaultBboxSize()},
      _castShadow{getDefaultCastShadow()}, _geometry{getDefaultGeometry()},
      _visible{getDefaultVisible()} {}

X3DShapeNode::~X3DShapeNode() {
  releaseNodeRefs(_appearance);
  releaseNodeRefs(_geometry);
}

SFNode X3DShapeNode::getDefaultAppearance() { return nullptr; }

const std::vector<std::string> &X3DShapeNode::acceptableAppearanceNodeTypes() {
  static const std::vector<std::string> types = {"X3DAppearanceNode"};
  return types;
}

void X3DShapeNode::setAppearance(const SFNode &value) { _appearance = value; }

void X3DShapeNode::setAppearance(SFNode &&value) {
  _appearance = std::move(value);
}

SFVec3f X3DShapeNode::getDefaultBboxCenter() { return SFVec3f{0, 0, 0}; }

SFBool X3DShapeNode::getDefaultBboxDisplay() { return false; }

SFVec3f X3DShapeNode::getDefaultBboxSize() { return SFVec3f{-1, -1, -1}; }

SFBool X3DShapeNode::getDefaultCastShadow() { return true; }

SFNode X3DShapeNode::getDefaultGeometry() { return nullptr; }

const std::vector<std::string> &X3DShapeNode::acceptableGeometryNodeTypes() {
  static const std::vector<std::string> types = {"X3DGeometryNode"};
  return types;
}

void X3DShapeNode::setGeometry(const SFNode &value) { _geometry = value; }

void X3DShapeNode::setGeometry(SFNode &&value) { _geometry = std::move(value); }

SFBool X3DShapeNode::getDefaultVisible() { return true; }

std::string X3DShapeNode::nodeTypeName() const { return "X3DShapeNode"; }

std::string X3DShapeNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DShapeNode::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &X3DShapeNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "appearance", X3DFieldType::SFNode, AccessType::InputOutput,
        "appearance",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).getAppearance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).setAppearance(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).getAppearance(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).setBboxDisplay(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "castShadow", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).getCastShadow());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).setCastShadow(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).getCastShadow(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "geometry", X3DFieldType::SFNode, AccessType::InputOutput, "geometry",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).getGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).setGeometry(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).getGeometry(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DShapeNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).setVisible(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DShapeNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DShapeNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DShapeNode>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DShapeNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

} // namespace x3d::nodes
