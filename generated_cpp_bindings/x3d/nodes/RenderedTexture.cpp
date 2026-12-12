#include "x3d/nodes/RenderedTexture.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

RenderedTexture::RenderedTexture()
    : _children{}, _colorDepth{getDefaultColorDepth()},
      _depthMap{getDefaultDepthMap()}, _dimensions{getDefaultDimensions()},
      _enabled{getDefaultEnabled()}, _height{getDefaultHeight()}, _isActive{},
      _maxNumberFrames{getDefaultMaxNumberFrames()},
      _replaceImage{getDefaultReplaceImage()},
      _singleFrame{getDefaultSingleFrame()}, _update{getDefaultUpdate()},
      _updateInterval{getDefaultUpdateInterval()}, _width{getDefaultWidth()} {}

RenderedTexture::~RenderedTexture() { releaseNodeRefs(_children); }

std::string RenderedTexture::getContainerFieldType() {
  return "containerFieldChoicesX3DTexture2DNode";
}

const std::vector<std::string> &RenderedTexture::acceptableChildrenNodeTypes() {
  static const std::vector<std::string> types = {
      "X3DBackgroundNode", "X3DFogObject", "X3DViewpointNode", "X3DChildNode"};
  return types;
}

void RenderedTexture::setChildren(const MFNode &value) { _children = value; }

void RenderedTexture::setChildren(MFNode &&value) {
  _children = std::move(value);
}

SFInt32 RenderedTexture::getDefaultColorDepth() { return 4; }

SFBool RenderedTexture::getDefaultDepthMap() { return false; }

MFInt32 RenderedTexture::getDefaultDimensions() {
  return std::vector<int>{128, 128, 4};
}

void RenderedTexture::setDimensions(const MFInt32 &value) {
  _dimensions = value;
}

void RenderedTexture::setDimensions(MFInt32 &&value) {
  _dimensions = std::move(value);
}

SFBool RenderedTexture::getDefaultEnabled() { return true; }

SFInt32 RenderedTexture::getDefaultHeight() { return 128; }

SFInt32 RenderedTexture::getDefaultMaxNumberFrames() { return 1000; }

SFBool RenderedTexture::getDefaultReplaceImage() { return true; }

SFBool RenderedTexture::getDefaultSingleFrame() { return true; }

SFString RenderedTexture::getDefaultUpdate() { return "NONE"; }

void RenderedTexture::setUpdate(const SFString &value) { _update = value; }

void RenderedTexture::setUpdate(SFString &&value) {
  _update = std::move(value);
}

SFTime RenderedTexture::getDefaultUpdateInterval() { return 0.1; }

SFInt32 RenderedTexture::getDefaultWidth() { return 128; }

std::string RenderedTexture::nodeTypeName() const { return "RenderedTexture"; }

std::string RenderedTexture::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion RenderedTexture::introducedIn() const { return X3DVersion{4, 1}; }

const FieldTable &RenderedTexture::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "colorDepth", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getColorDepth());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setColorDepth(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getColorDepth(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "depthMap", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getDepthMap());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setDepthMap(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getDepthMap(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n)
                              .X3DTextureNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DTextureNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n)
                       .X3DTextureNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "dimensions", X3DFieldType::MFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getDimensions());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setDimensions(std::any_cast<MFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getDimensions(),
                  &typeid(MFInt32)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setEnabled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "height", X3DFieldType::SFInt32, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getHeight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setHeightUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getHeight(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).emitIsActive(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "maxNumberFrames", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RenderedTexture>(n).getMaxNumberFrames());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setMaxNumberFrames(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getMaxNumberFrames(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RenderedTexture>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "repeatS", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n)
                              .X3DTexture2DNode::getRepeatS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DTexture2DNode::setRepeatSUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n)
                       .X3DTexture2DNode::getRepeatS(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "repeatT", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n)
                              .X3DTexture2DNode::getRepeatT());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DTexture2DNode::setRepeatTUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n)
                       .X3DTexture2DNode::getRepeatT(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "replaceImage", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getReplaceImage());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setReplaceImage(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getReplaceImage(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "singleFrame", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getSingleFrame());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setSingleFrame(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getSingleFrame(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "textureProperties", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "textureProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n)
                              .X3DTexture2DNode::getTextureProperties());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n)
              .X3DTexture2DNode::setTexturePropertiesUnchecked(
                  std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n)
                       .X3DTexture2DNode::getTextureProperties(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "update", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getUpdate());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setUpdate(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getUpdate(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "updateInterval", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RenderedTexture>(n).getUpdateInterval());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setUpdateInterval(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getUpdateInterval(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "url", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RenderedTexture>(n).X3DUrlOutputObject::getUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DUrlOutputObject::setUrl(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const RenderedTexture>(n).X3DUrlOutputObject::getUrl(),
              &typeid(MFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "width", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).getWidth());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).setWidth(std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).getWidth(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RenderedTexture>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const RenderedTexture>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const RenderedTexture>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<RenderedTexture>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const RenderedTexture>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 1}});

    return t;
  }();
  return table;
}

void RenderedTexture::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createRenderedTexture() {
  return std::make_shared<RenderedTexture>();
}

static void cloneFields(const RenderedTexture &src, RenderedTexture &dst,
                        Remap &remap) {
  dst.setChildren(remap(src.getChildren()));
  dst.setColorDepth(src.getColorDepth());
  dst.setDepthMap(src.getDepthMap());
  dst.X3DTextureNode::setDescription(src.X3DTextureNode::getDescription());
  dst.setDimensions(src.getDimensions());
  dst.setEnabled(src.getEnabled());
  dst.setHeightUnchecked(src.getHeight());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.emitIsActive(src.getIsActive());
  dst.setMaxNumberFrames(src.getMaxNumberFrames());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DTexture2DNode::setRepeatSUnchecked(src.X3DTexture2DNode::getRepeatS());
  dst.X3DTexture2DNode::setRepeatTUnchecked(src.X3DTexture2DNode::getRepeatT());
  dst.setReplaceImage(src.getReplaceImage());
  dst.setSingleFrame(src.getSingleFrame());
  dst.X3DTexture2DNode::setTexturePropertiesUnchecked(
      remap(src.X3DTexture2DNode::getTextureProperties()));
  dst.setUpdate(src.getUpdate());
  dst.setUpdateInterval(src.getUpdateInterval());
  dst.X3DUrlOutputObject::setUrl(src.X3DUrlOutputObject::getUrl());
  dst.setWidth(src.getWidth());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneRenderedTexture(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(RenderedTexture))
    return nullptr;
  auto dst = std::make_shared<RenderedTexture>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const RenderedTexture>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
