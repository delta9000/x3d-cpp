#include "x3d/nodes/VolumeData.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

VolumeData::VolumeData() noexcept
    : _renderStyle{getDefaultRenderStyle()}, _voxels{getDefaultVoxels()} {}

VolumeData::~VolumeData() {
  releaseNodeRefs(_renderStyle);
  releaseNodeRefs(_voxels);
}

std::string VolumeData::getContainerFieldType() { return "xs:NMTOKEN"; }

SFNode VolumeData::getDefaultRenderStyle() { return nullptr; }

const std::vector<std::string> &VolumeData::acceptableRenderStyleNodeTypes() {
  static const std::vector<std::string> types = {"X3DVolumeRenderStyleNode"};
  return types;
}

void VolumeData::setRenderStyle(const SFNode &value) { _renderStyle = value; }

void VolumeData::setRenderStyle(SFNode &&value) {
  _renderStyle = std::move(value);
}

SFNode VolumeData::getDefaultVoxels() { return nullptr; }

const std::vector<std::string> &VolumeData::acceptableVoxelsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void VolumeData::setVoxels(const SFNode &value) { _voxels = value; }

void VolumeData::setVoxels(SFNode &&value) { _voxels = std::move(value); }

std::string VolumeData::nodeTypeName() const { return "VolumeData"; }

std::string VolumeData::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion VolumeData::introducedIn() const { return X3DVersion{3, 3}; }

const FieldTable &VolumeData::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const VolumeData>(n).X3DVolumeDataNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DVolumeDataNode::setBboxCenterUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const VolumeData>(n).X3DVolumeDataNode::getBboxCenter(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n)
                              .X3DVolumeDataNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DVolumeDataNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n)
                       .X3DVolumeDataNode::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const VolumeData>(n).X3DVolumeDataNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DVolumeDataNode::setBboxSizeUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const VolumeData>(n).X3DVolumeDataNode::getBboxSize(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "dimensions", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const VolumeData>(n).X3DVolumeDataNode::getDimensions());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DVolumeDataNode::setDimensionsUnchecked(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const VolumeData>(n).X3DVolumeDataNode::getDimensions(),
              &typeid(SFVec3f)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "renderStyle", X3DFieldType::SFNode, AccessType::InputOutput,
        "renderStyle",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n).getRenderStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).setRenderStyle(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n).getRenderStyle(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const VolumeData>(n).X3DVolumeDataNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DVolumeDataNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const VolumeData>(n).X3DVolumeDataNode::getVisible(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "voxels", X3DFieldType::SFNode, AccessType::InputOutput, "voxels",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n).getVoxels());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).setVoxels(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n).getVoxels(), &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const VolumeData>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<VolumeData>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const VolumeData>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void VolumeData::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void VolumeData::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DVolumeDataNode::checkRangesDimensions(X3DVolumeDataNode::getDimensions(),
                                           nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createVolumeData() {
  return std::make_shared<VolumeData>();
}

static void cloneFields(const VolumeData &src, VolumeData &dst, Remap &remap) {
  dst.X3DVolumeDataNode::setBboxCenterUnchecked(
      src.X3DVolumeDataNode::getBboxCenter());
  dst.X3DVolumeDataNode::setBboxDisplay(
      src.X3DVolumeDataNode::getBboxDisplay());
  dst.X3DVolumeDataNode::setBboxSizeUnchecked(
      src.X3DVolumeDataNode::getBboxSize());
  dst.X3DVolumeDataNode::setDimensionsUnchecked(
      src.X3DVolumeDataNode::getDimensions());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRenderStyle(remap(src.getRenderStyle()));
  dst.X3DVolumeDataNode::setVisible(src.X3DVolumeDataNode::getVisible());
  dst.setVoxels(remap(src.getVoxels()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneVolumeData(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(VolumeData))
    return nullptr;
  auto dst = std::make_shared<VolumeData>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const VolumeData>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
