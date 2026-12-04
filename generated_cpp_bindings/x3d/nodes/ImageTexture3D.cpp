#include "x3d/nodes/ImageTexture3D.hpp"

namespace x3d::nodes {
using namespace x3d::core;

std::string ImageTexture3D::nodeTypeName() const { return "ImageTexture3D"; }

std::string ImageTexture3D::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ImageTexture3D::introducedIn() const { return X3DVersion{3, 1}; }

const FieldTable &ImageTexture3D::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "autoRefresh", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n)
                              .X3DUrlObject::getAutoRefresh());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n)
              .X3DUrlObject::setAutoRefreshUnchecked(std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n)
                       .X3DUrlObject::getAutoRefresh(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "autoRefreshTimeLimit", X3DFieldType::SFTime, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n)
                              .X3DUrlObject::getAutoRefreshTimeLimit());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n)
              .X3DUrlObject::setAutoRefreshTimeLimitUnchecked(
                  std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n)
                       .X3DUrlObject::getAutoRefreshTimeLimit(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "colorDepth", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).getColorDepth());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).emitColorDepth(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).getColorDepth(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "depth", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n).getDepth());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).emitDepth(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).getDepth(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n)
                              .X3DUrlObject::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DUrlObject::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n)
                       .X3DUrlObject::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "height", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n).getHeight());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).emitHeight(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).getHeight(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}

    });

    t.push_back(FieldInfo{
        "load", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).X3DUrlObject::getLoad());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DUrlObject::setLoad(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const ImageTexture3D &>(n).X3DUrlObject::getLoad(),
              &typeid(SFBool)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const ImageTexture3D &>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 1}

    });

    t.push_back(FieldInfo{
        "repeatR", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n)
                              .X3DTexture3DNode::getRepeatR());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n)
              .X3DTexture3DNode::setRepeatRUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n)
                       .X3DTexture3DNode::getRepeatR(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 1}

    });

    t.push_back(FieldInfo{
        "repeatS", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n)
                              .X3DTexture3DNode::getRepeatS());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n)
              .X3DTexture3DNode::setRepeatSUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n)
                       .X3DTexture3DNode::getRepeatS(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 1}

    });

    t.push_back(FieldInfo{
        "repeatT", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n)
                              .X3DTexture3DNode::getRepeatT());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n)
              .X3DTexture3DNode::setRepeatTUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n)
                       .X3DTexture3DNode::getRepeatT(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 1}

    });

    t.push_back(FieldInfo{
        "textureProperties", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "textureProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n)
                              .X3DTexture3DNode::getTextureProperties());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n)
              .X3DTexture3DNode::setTexturePropertiesUnchecked(
                  std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n)
                       .X3DTexture3DNode::getTextureProperties(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}

    });

    t.push_back(FieldInfo{
        "url", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).X3DUrlObject::getUrl());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DUrlObject::setUrl(
              std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const ImageTexture3D &>(n).X3DUrlObject::getUrl(),
              &typeid(MFString)};
        },

        X3DVersion{3, 1}

    });

    t.push_back(FieldInfo{
        "width", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const ImageTexture3D &>(n).getWidth());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).emitWidth(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).getWidth(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 1}

    });

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}

    });

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}

    });

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}

    });

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const ImageTexture3D &>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<ImageTexture3D &>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const ImageTexture3D &>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    return t;
  }();
  return table;
}

void ImageTexture3D::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ImageTexture3D::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DUrlObject::checkRangesAutoRefresh(X3DUrlObject::getAutoRefresh(),
                                       nodeTypeName(), "", out);

  X3DUrlObject::checkRangesAutoRefreshTimeLimit(
      X3DUrlObject::getAutoRefreshTimeLimit(), nodeTypeName(), "", out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createImageTexture3D() {
  return std::make_shared<ImageTexture3D>();
}
} // namespace factory_detail

} // namespace x3d::nodes
