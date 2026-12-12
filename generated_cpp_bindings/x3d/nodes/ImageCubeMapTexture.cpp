#include "x3d/nodes/ImageCubeMapTexture.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

namespace x3d::nodes {
using namespace x3d::core;

ImageCubeMapTexture::ImageCubeMapTexture() noexcept
    : _textureProperties{getDefaultTextureProperties()} {}

ImageCubeMapTexture::~ImageCubeMapTexture() {
  releaseNodeRefs(_textureProperties);
}

std::string ImageCubeMapTexture::getContainerFieldType() {
  return "containerFieldChoicesX3DTexture2DNode";
}

SFNode ImageCubeMapTexture::getDefaultTextureProperties() { return nullptr; }

const std::vector<std::string> &
ImageCubeMapTexture::acceptableTexturePropertiesNodeTypes() {
  static const std::vector<std::string> types = {"TextureProperties"};
  return types;
}

void ImageCubeMapTexture::setTexturePropertiesUnchecked(const SFNode &value) {
  _textureProperties = value;
}

std::string ImageCubeMapTexture::nodeTypeName() const {
  return "ImageCubeMapTexture";
}

std::string ImageCubeMapTexture::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ImageCubeMapTexture::introducedIn() const {
  return X3DVersion{3, 1};
}

const FieldTable &ImageCubeMapTexture::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoRefresh", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ImageCubeMapTexture>(n)
                              .X3DUrlObject::getAutoRefresh());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n)
              .X3DUrlObject::setAutoRefreshUnchecked(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ImageCubeMapTexture>(n)
                       .X3DUrlObject::getAutoRefresh(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "autoRefreshTimeLimit", X3DFieldType::SFTime, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ImageCubeMapTexture>(n)
                              .X3DUrlObject::getAutoRefreshTimeLimit());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n)
              .X3DUrlObject::setAutoRefreshTimeLimitUnchecked(
                  std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ImageCubeMapTexture>(n)
                       .X3DUrlObject::getAutoRefreshTimeLimit(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ImageCubeMapTexture>(n)
                              .X3DUrlObject::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DUrlObject::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ImageCubeMapTexture>(n)
                       .X3DUrlObject::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ImageCubeMapTexture>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "load", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).X3DUrlObject::getLoad());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DUrlObject::setLoad(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ImageCubeMapTexture>(n).X3DUrlObject::getLoad(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ImageCubeMapTexture>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "textureProperties", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "textureProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).getTextureProperties());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).setTexturePropertiesUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ImageCubeMapTexture>(n).getTextureProperties(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "url", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).X3DUrlObject::getUrl());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DUrlObject::setUrl(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ImageCubeMapTexture>(n).X3DUrlObject::getUrl(),
              &typeid(MFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ImageCubeMapTexture>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ImageCubeMapTexture>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ImageCubeMapTexture>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ImageCubeMapTexture>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ImageCubeMapTexture>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ImageCubeMapTexture>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ImageCubeMapTexture>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ImageCubeMapTexture::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ImageCubeMapTexture::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DUrlObject::checkRangesAutoRefresh(X3DUrlObject::getAutoRefresh(),
                                       nodeTypeName(), getDEF(), out);

  X3DUrlObject::checkRangesAutoRefreshTimeLimit(
      X3DUrlObject::getAutoRefreshTimeLimit(), nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createImageCubeMapTexture() {
  return std::make_shared<ImageCubeMapTexture>();
}

static void cloneFields(const ImageCubeMapTexture &src,
                        ImageCubeMapTexture &dst, Remap &remap) {
  dst.X3DUrlObject::setAutoRefreshUnchecked(src.X3DUrlObject::getAutoRefresh());
  dst.X3DUrlObject::setAutoRefreshTimeLimitUnchecked(
      src.X3DUrlObject::getAutoRefreshTimeLimit());
  dst.X3DUrlObject::setDescription(src.X3DUrlObject::getDescription());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DUrlObject::setLoad(src.X3DUrlObject::getLoad());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setTexturePropertiesUnchecked(remap(src.getTextureProperties()));
  dst.X3DUrlObject::setUrl(src.X3DUrlObject::getUrl());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneImageCubeMapTexture(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ImageCubeMapTexture))
    return nullptr;
  auto dst = std::make_shared<ImageCubeMapTexture>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ImageCubeMapTexture>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
