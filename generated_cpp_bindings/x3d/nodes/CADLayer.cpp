#include "x3d/nodes/CADLayer.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

CADLayer::CADLayer() noexcept : _name{} {}

CADLayer::~CADLayer() = default;

std::string CADLayer::getContainerFieldType() { return "xs:NMTOKEN"; }

void CADLayer::setName(const SFString &value) { _name = value; }

void CADLayer::setName(SFString &&value) { _name = std::move(value); }

std::string CADLayer::nodeTypeName() const { return "CADLayer"; }

std::string CADLayer::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion CADLayer::introducedIn() const { return X3DVersion{3, 1}; }

const FieldTable &CADLayer::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(
        FieldInfo{"addChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "addChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<CADLayer>(n).X3DGroupingNode::onAddChildren(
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
              nodeCast<const CADLayer>(n).X3DGroupingNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DGroupingNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DGroupingNode::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CADLayer>(n).X3DGroupingNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DGroupingNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const CADLayer>(n).X3DGroupingNode::getBboxDisplay(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CADLayer>(n).X3DGroupingNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DGroupingNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DGroupingNode::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CADLayer>(n).X3DGroupingNode::getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DGroupingNode::setChildren(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DGroupingNode::getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADLayer>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADLayer>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "name", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADLayer>(n).getName());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).setName(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).getName(), &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(
        FieldInfo{"removeChildren", X3DFieldType::MFNode, AccessType::InputOnly,
                  "removeChildren",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<CADLayer>(n).X3DGroupingNode::onRemoveChildren(
                        std::any_cast<MFNode>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const CADLayer>(n).X3DGroupingNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DGroupingNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DGroupingNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADLayer>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADLayer>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADLayer>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADLayer>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const CADLayer>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<CADLayer>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const CADLayer>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void CADLayer::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createCADLayer() {
  return std::make_shared<CADLayer>();
}

static void cloneFields(const CADLayer &src, CADLayer &dst, Remap &remap) {
  dst.X3DGroupingNode::setBboxCenterUnchecked(
      src.X3DGroupingNode::getBboxCenter());
  dst.X3DGroupingNode::setBboxDisplay(src.X3DGroupingNode::getBboxDisplay());
  dst.X3DGroupingNode::setBboxSizeUnchecked(src.X3DGroupingNode::getBboxSize());
  dst.X3DGroupingNode::setChildren(remap(src.X3DGroupingNode::getChildren()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setName(src.getName());
  dst.X3DGroupingNode::setVisible(src.X3DGroupingNode::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneCADLayer(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(CADLayer))
    return nullptr;
  auto dst = std::make_shared<CADLayer>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const CADLayer>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
