#include "x3d/nodes/NurbsSet.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

NurbsSet::~NurbsSet() { releaseNodeRefs(_geometry); }

std::string NurbsSet::getContainerFieldType() { return "xs:NMTOKEN"; }

const std::vector<std::string> &NurbsSet::acceptableAddGeometryNodeTypes() {
  static const std::vector<std::string> types = {"X3DParametricGeometryNode"};
  return types;
}

void NurbsSet::onAddGeometry(const MFNode &value) {
  if (_onAddGeometryHandler)
    _onAddGeometryHandler(value);
}

void NurbsSet::setOnAddGeometryHandler(
    std::function<void(const MFNode &)> handler) {
  _onAddGeometryHandler = std::move(handler);
}

const std::vector<std::string> &NurbsSet::acceptableGeometryNodeTypes() {
  static const std::vector<std::string> types = {"X3DParametricGeometryNode"};
  return types;
}

void NurbsSet::setGeometry(const MFNode &value) { _geometry = value; }

void NurbsSet::setGeometry(MFNode &&value) { _geometry = std::move(value); }

const std::vector<std::string> &NurbsSet::acceptableRemoveGeometryNodeTypes() {
  static const std::vector<std::string> types = {"X3DParametricGeometryNode"};
  return types;
}

void NurbsSet::onRemoveGeometry(const MFNode &value) {
  if (_onRemoveGeometryHandler)
    _onRemoveGeometryHandler(value);
}

void NurbsSet::setOnRemoveGeometryHandler(
    std::function<void(const MFNode &)> handler) {
  _onRemoveGeometryHandler = std::move(handler);
}

SFFloat NurbsSet::getDefaultTessellationScale() { return 1.0f; }

void NurbsSet::validateTessellationScale(const SFFloat &value) {
  if (value <= 0.0f)
    throw std::out_of_range("tessellationScale must be greater than 0");
}

void NurbsSet::setTessellationScale(const SFFloat &value) {
  validateTessellationScale(value);
  setTessellationScaleUnchecked(value);
}

void NurbsSet::setTessellationScaleUnchecked(const SFFloat &value) {
  _tessellationScale = value;
}

std::string NurbsSet::nodeTypeName() const { return "NurbsSet"; }

std::string NurbsSet::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion NurbsSet::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &NurbsSet::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{"addGeometry", X3DFieldType::MFNode,
                          AccessType::InputOnly, "addGeometry",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<NurbsSet>(n).onAddGeometry(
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
              nodeCast<const NurbsSet>(n).X3DBoundedObject::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DBoundedObject::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsSet>(n).X3DBoundedObject::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSet>(n).X3DBoundedObject::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DBoundedObject::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const NurbsSet>(n).X3DBoundedObject::getBboxDisplay(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSet>(n).X3DBoundedObject::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DBoundedObject::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).X3DBoundedObject::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "geometry", X3DFieldType::MFNode, AccessType::InputOutput, "geometry",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSet>(n).getGeometry());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).setGeometry(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).getGeometry(), &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSet>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSet>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{"removeGeometry", X3DFieldType::MFNode,
                          AccessType::InputOnly, "removeGeometry",

                          nullptr,

                          [](X3DNode &n, const std::any &v) {
                            nodeCast<NurbsSet>(n).onRemoveGeometry(
                                std::any_cast<MFNode>(v));
                          },

                          nullptr, nullptr

                          ,

                          nullptr,

                          X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "tessellationScale", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSet>(n).getTessellationScale());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).setTessellationScaleUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).getTessellationScale(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const NurbsSet>(n).X3DBoundedObject::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DBoundedObject::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).X3DBoundedObject::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSet>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSet>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSet>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSet>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const NurbsSet>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<NurbsSet>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const NurbsSet>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void NurbsSet::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void NurbsSet::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesTessellationScale(getTessellationScale(), nodeTypeName(), getDEF(),
                               out);
}

void NurbsSet::checkRangesTessellationScale(const SFFloat &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  if (value <= 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "tessellationScale",
                        x3d::core::rangeDetail("tessellationScale", value,
                                               "must be greater than 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createNurbsSet() {
  return std::make_shared<NurbsSet>();
}

static void cloneFields(const NurbsSet &src, NurbsSet &dst, Remap &remap) {
  dst.X3DBoundedObject::setBboxCenterUnchecked(
      src.X3DBoundedObject::getBboxCenter());
  dst.X3DBoundedObject::setBboxDisplay(src.X3DBoundedObject::getBboxDisplay());
  dst.X3DBoundedObject::setBboxSizeUnchecked(
      src.X3DBoundedObject::getBboxSize());
  dst.setGeometry(remap(src.getGeometry()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setTessellationScaleUnchecked(src.getTessellationScale());
  dst.X3DBoundedObject::setVisible(src.X3DBoundedObject::getVisible());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneNurbsSet(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(NurbsSet))
    return nullptr;
  auto dst = std::make_shared<NurbsSet>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const NurbsSet>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
