#include "x3d/nodes/CADPart.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

CADPart::CADPart() noexcept
    : _center{getDefaultCenter()}, _children{}, _rotation{getDefaultRotation()},
      _scale{getDefaultScale()},
      _scaleOrientation{getDefaultScaleOrientation()},
      _translation{getDefaultTranslation()} {}

CADPart::~CADPart() { releaseNodeRefs(_children); }

std::string CADPart::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &CADPart::acceptableAddChildrenNodeTypes() {
  static const std::vector<std::string> types = {"CADFace"};
  return types;
}

void CADPart::onAddChildren(const MFNode &value) {
  if (_onAddChildrenHandler)
    _onAddChildrenHandler(value);
}

void CADPart::setOnAddChildrenHandler(
    std::function<void(const MFNode &)> handler) {
  _onAddChildrenHandler = std::move(handler);
}

SFVec3f CADPart::getDefaultCenter() { return SFVec3f{0, 0, 0}; }

const std::vector<std::string> &CADPart::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {"CADFace"};
  return types;
}

void CADPart::setChildren(const MFNode &value) { _children = value; }

void CADPart::setChildren(MFNode &&value) { _children = std::move(value); }

const std::vector<std::string> &CADPart::acceptableRemoveChildrenNodeTypes() {
  static const std::vector<std::string> types = {"CADFace"};
  return types;
}

void CADPart::onRemoveChildren(const MFNode &value) {
  if (_onRemoveChildrenHandler)
    _onRemoveChildrenHandler(value);
}

void CADPart::setOnRemoveChildrenHandler(
    std::function<void(const MFNode &)> handler) {
  _onRemoveChildrenHandler = std::move(handler);
}

SFRotation CADPart::getDefaultRotation() { return SFRotation{0, 0, 1, 0}; }

SFVec3f CADPart::getDefaultScale() { return SFVec3f{1, 1, 1}; }

SFRotation CADPart::getDefaultScaleOrientation() {
  return SFRotation{0, 0, 1, 0};
}

SFVec3f CADPart::getDefaultTranslation() { return SFVec3f{0, 0, 0}; }

std::string CADPart::nodeTypeName() const { return "CADPart"; }

std::string CADPart::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion CADPart::introducedIn() const { return X3DVersion{3, 1}; }

const FieldTable &CADPart::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{"addChildren", X3DFieldType::MFNode,
                          AccessType::InputOnly, "addChildren",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<CADPart>(n).onAddChildren(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CADPart>(n).X3DGroupingNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DGroupingNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DGroupingNode::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CADPart>(n).X3DGroupingNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DGroupingNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DGroupingNode::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CADPart>(n).X3DGroupingNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DGroupingNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DGroupingNode::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "center", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).getCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).setCenter(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).getCenter(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).getChildren(), &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n)
                              .X3DProductStructureChildNode::getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DProductStructureChildNode::setName(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n)
                       .X3DProductStructureChildNode::getName(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{"removeChildren", X3DFieldType::MFNode,
                          AccessType::InputOnly, "removeChildren",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<CADPart>(n).onRemoveChildren(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "rotation", X3DFieldType::SFRotation, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).getRotation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).setRotation(std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).getRotation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "scale", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).getScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).setScale(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).getScale(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "scaleOrientation", X3DFieldType::SFRotation, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).getScaleOrientation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).setScaleOrientation(
              std::any_cast<SFRotation>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).getScaleOrientation(),
                  &typeid(SFRotation)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "translation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).getTranslation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).setTranslation(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).getTranslation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CADPart>(n).X3DGroupingNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DGroupingNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DGroupingNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADPart>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADPart>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADPart>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void CADPart::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCADPart() { return std::make_shared<CADPart>(); }

static void cloneFields(const CADPart &src, CADPart &dst, Remap &remap) {
  dst.X3DGroupingNode::setBboxCenterUnchecked(
      src.X3DGroupingNode::getBboxCenter());
  dst.X3DGroupingNode::setBboxDisplay(src.X3DGroupingNode::getBboxDisplay());
  dst.X3DGroupingNode::setBboxSizeUnchecked(src.X3DGroupingNode::getBboxSize());
  dst.setCenter(src.getCenter());
  dst.setChildren(remap(src.getChildren()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DProductStructureChildNode::setName(
      src.X3DProductStructureChildNode::getName());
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

SFNode cloneCADPart(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(CADPart))
    return nullptr;
  auto dst = std::make_shared<CADPart>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const CADPart>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
