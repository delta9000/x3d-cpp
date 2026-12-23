#include "x3d/nodes/IsoSurfaceVolumeData.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

IsoSurfaceVolumeData::IsoSurfaceVolumeData() noexcept
    : _contourStepSize{getDefaultContourStepSize()},
      _gradients{getDefaultGradients()}, _renderStyle{},
      _surfaceTolerance{getDefaultSurfaceTolerance()}, _surfaceValues{},
      _voxels{getDefaultVoxels()} {}

IsoSurfaceVolumeData::~IsoSurfaceVolumeData() {
  releaseNodeRefs(_gradients);
  releaseNodeRefs(_renderStyle);
  releaseNodeRefs(_voxels);
}

std::string IsoSurfaceVolumeData::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFFloat IsoSurfaceVolumeData::getDefaultContourStepSize() { return 0; }

SFNode IsoSurfaceVolumeData::getDefaultGradients() { return nullptr; }

const std::vector<std::string> &
IsoSurfaceVolumeData::acceptableGradientsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void IsoSurfaceVolumeData::setGradients(const SFNode &value) {
  _gradients = value;
}

void IsoSurfaceVolumeData::setGradients(SFNode &&value) {
  _gradients = std::move(value);
}

const std::vector<std::string> &
IsoSurfaceVolumeData::acceptableRenderStyleNodeTypes() {
  static const std::vector<std::string> types = {"X3DVolumeRenderStyleNode"};
  return types;
}

void IsoSurfaceVolumeData::setRenderStyle(const MFNode &value) {
  _renderStyle = value;
}

void IsoSurfaceVolumeData::setRenderStyle(MFNode &&value) {
  _renderStyle = std::move(value);
}

SFFloat IsoSurfaceVolumeData::getDefaultSurfaceTolerance() { return 0; }

void IsoSurfaceVolumeData::validateSurfaceTolerance(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("surfaceTolerance must be at least 0");
}

void IsoSurfaceVolumeData::setSurfaceTolerance(const SFFloat &value) {
  validateSurfaceTolerance(value);
  setSurfaceToleranceUnchecked(value);
}

void IsoSurfaceVolumeData::setSurfaceToleranceUnchecked(const SFFloat &value) {
  _surfaceTolerance = value;
}

void IsoSurfaceVolumeData::setSurfaceValues(const MFFloat &value) {
  _surfaceValues = value;
}

void IsoSurfaceVolumeData::setSurfaceValues(MFFloat &&value) {
  _surfaceValues = std::move(value);
}

SFNode IsoSurfaceVolumeData::getDefaultVoxels() { return nullptr; }

const std::vector<std::string> &
IsoSurfaceVolumeData::acceptableVoxelsNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture3DNode"};
  return types;
}

void IsoSurfaceVolumeData::setVoxels(const SFNode &value) { _voxels = value; }

void IsoSurfaceVolumeData::setVoxels(SFNode &&value) {
  _voxels = std::move(value);
}

std::string IsoSurfaceVolumeData::nodeTypeName() const {
  return "IsoSurfaceVolumeData";
}

std::string IsoSurfaceVolumeData::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion IsoSurfaceVolumeData::introducedIn() const {
  return X3DVersion{3, 3};
}

const FieldTable &IsoSurfaceVolumeData::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "bboxCenter", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IsoSurfaceVolumeData>(n)
                              .X3DVolumeDataNode::getBboxCenter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n)
              .X3DVolumeDataNode::setBboxCenterUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n)
                       .X3DVolumeDataNode::getBboxCenter(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "bboxDisplay", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IsoSurfaceVolumeData>(n)
                              .X3DVolumeDataNode::getBboxDisplay());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).X3DVolumeDataNode::setBboxDisplay(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n)
                       .X3DVolumeDataNode::getBboxDisplay(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bboxSize", X3DFieldType::SFVec3f, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IsoSurfaceVolumeData>(n)
                              .X3DVolumeDataNode::getBboxSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n)
              .X3DVolumeDataNode::setBboxSizeUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n)
                       .X3DVolumeDataNode::getBboxSize(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "contourStepSize", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).getContourStepSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).setContourStepSize(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).getContourStepSize(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "dimensions", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IsoSurfaceVolumeData>(n)
                              .X3DVolumeDataNode::getDimensions());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n)
              .X3DVolumeDataNode::setDimensionsUnchecked(
                  std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n)
                       .X3DVolumeDataNode::getDimensions(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "gradients", X3DFieldType::SFNode, AccessType::InputOutput, "gradients",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).getGradients());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).setGradients(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).getGradients(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "renderStyle", X3DFieldType::MFNode, AccessType::InputOutput,
        "renderStyle",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).getRenderStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).setRenderStyle(
              std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).getRenderStyle(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "surfaceTolerance", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).getSurfaceTolerance());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).setSurfaceToleranceUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const IsoSurfaceVolumeData>(n).getSurfaceTolerance(),
              &typeid(SFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "surfaceValues", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).getSurfaceValues());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).setSurfaceValues(
              std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).getSurfaceValues(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "visible", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IsoSurfaceVolumeData>(n)
                              .X3DVolumeDataNode::getVisible());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).X3DVolumeDataNode::setVisible(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n)
                       .X3DVolumeDataNode::getVisible(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "voxels", X3DFieldType::SFNode, AccessType::InputOutput, "voxels",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const IsoSurfaceVolumeData>(n).getVoxels());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).setVoxels(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).getVoxels(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 3}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<IsoSurfaceVolumeData>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const IsoSurfaceVolumeData>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void IsoSurfaceVolumeData::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void IsoSurfaceVolumeData::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DVolumeDataNode::checkRangesDimensions(X3DVolumeDataNode::getDimensions(),
                                           nodeTypeName(), getDEF(), out);

  checkRangesSurfaceTolerance(getSurfaceTolerance(), nodeTypeName(), getDEF(),
                              out);
}

void IsoSurfaceVolumeData::checkRangesSurfaceTolerance(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "surfaceTolerance",
                        x3d::core::rangeDetail("surfaceTolerance", value,
                                               "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createIsoSurfaceVolumeData() {
  return std::make_shared<IsoSurfaceVolumeData>();
}

static void cloneFields(const IsoSurfaceVolumeData &src,
                        IsoSurfaceVolumeData &dst, Remap &remap) {
  dst.X3DVolumeDataNode::setBboxCenterUnchecked(
      src.X3DVolumeDataNode::getBboxCenter());
  dst.X3DVolumeDataNode::setBboxDisplay(
      src.X3DVolumeDataNode::getBboxDisplay());
  dst.X3DVolumeDataNode::setBboxSizeUnchecked(
      src.X3DVolumeDataNode::getBboxSize());
  dst.setContourStepSize(src.getContourStepSize());
  dst.X3DVolumeDataNode::setDimensionsUnchecked(
      src.X3DVolumeDataNode::getDimensions());
  dst.setGradients(remap(src.getGradients()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRenderStyle(remap(src.getRenderStyle()));
  dst.setSurfaceToleranceUnchecked(src.getSurfaceTolerance());
  dst.shareSurfaceValues(src);
  dst.X3DVolumeDataNode::setVisible(src.X3DVolumeDataNode::getVisible());
  dst.setVoxels(remap(src.getVoxels()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneIsoSurfaceVolumeData(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(IsoSurfaceVolumeData))
    return nullptr;
  auto dst = std::make_shared<IsoSurfaceVolumeData>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const IsoSurfaceVolumeData>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
