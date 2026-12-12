#include "x3d/nodes/ComposedCubeMapTexture.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ComposedCubeMapTexture::ComposedCubeMapTexture() noexcept
    : _backTexture{getDefaultBackTexture()},
      _bottomTexture{getDefaultBottomTexture()},
      _frontTexture{getDefaultFrontTexture()},
      _leftTexture{getDefaultLeftTexture()},
      _rightTexture{getDefaultRightTexture()},
      _textureProperties{getDefaultTextureProperties()},
      _topTexture{getDefaultTopTexture()} {}

ComposedCubeMapTexture::~ComposedCubeMapTexture() {
  releaseNodeRefs(_backTexture);
  releaseNodeRefs(_bottomTexture);
  releaseNodeRefs(_frontTexture);
  releaseNodeRefs(_leftTexture);
  releaseNodeRefs(_rightTexture);
  releaseNodeRefs(_textureProperties);
  releaseNodeRefs(_topTexture);
}

std::string ComposedCubeMapTexture::getContainerFieldType() {
  return "xs:NMTOKEN";
}

SFNode ComposedCubeMapTexture::getDefaultBackTexture() { return nullptr; }

const std::vector<std::string> &
ComposedCubeMapTexture::acceptableBackTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void ComposedCubeMapTexture::setBackTexture(const SFNode &value) {
  _backTexture = value;
}

void ComposedCubeMapTexture::setBackTexture(SFNode &&value) {
  _backTexture = std::move(value);
}

SFNode ComposedCubeMapTexture::getDefaultBottomTexture() { return nullptr; }

const std::vector<std::string> &
ComposedCubeMapTexture::acceptableBottomTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void ComposedCubeMapTexture::setBottomTexture(const SFNode &value) {
  _bottomTexture = value;
}

void ComposedCubeMapTexture::setBottomTexture(SFNode &&value) {
  _bottomTexture = std::move(value);
}

SFNode ComposedCubeMapTexture::getDefaultFrontTexture() { return nullptr; }

const std::vector<std::string> &
ComposedCubeMapTexture::acceptableFrontTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void ComposedCubeMapTexture::setFrontTexture(const SFNode &value) {
  _frontTexture = value;
}

void ComposedCubeMapTexture::setFrontTexture(SFNode &&value) {
  _frontTexture = std::move(value);
}

SFNode ComposedCubeMapTexture::getDefaultLeftTexture() { return nullptr; }

const std::vector<std::string> &
ComposedCubeMapTexture::acceptableLeftTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void ComposedCubeMapTexture::setLeftTexture(const SFNode &value) {
  _leftTexture = value;
}

void ComposedCubeMapTexture::setLeftTexture(SFNode &&value) {
  _leftTexture = std::move(value);
}

SFNode ComposedCubeMapTexture::getDefaultRightTexture() { return nullptr; }

const std::vector<std::string> &
ComposedCubeMapTexture::acceptableRightTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void ComposedCubeMapTexture::setRightTexture(const SFNode &value) {
  _rightTexture = value;
}

void ComposedCubeMapTexture::setRightTexture(SFNode &&value) {
  _rightTexture = std::move(value);
}

SFNode ComposedCubeMapTexture::getDefaultTextureProperties() { return nullptr; }

const std::vector<std::string> &
ComposedCubeMapTexture::acceptableTexturePropertiesNodeTypes() {
  static const std::vector<std::string> types = {"TextureProperties"};
  return types;
}

void ComposedCubeMapTexture::setTexturePropertiesUnchecked(
    const SFNode &value) {
  _textureProperties = value;
}

SFNode ComposedCubeMapTexture::getDefaultTopTexture() { return nullptr; }

const std::vector<std::string> &
ComposedCubeMapTexture::acceptableTopTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode"};
  return types;
}

void ComposedCubeMapTexture::setTopTexture(const SFNode &value) {
  _topTexture = value;
}

void ComposedCubeMapTexture::setTopTexture(SFNode &&value) {
  _topTexture = std::move(value);
}

std::string ComposedCubeMapTexture::nodeTypeName() const {
  return "ComposedCubeMapTexture";
}

std::string ComposedCubeMapTexture::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ComposedCubeMapTexture::introducedIn() const {
  return X3DVersion{3, 1};
}

const FieldTable &ComposedCubeMapTexture::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "backTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "backTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).getBackTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).setBackTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).getBackTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "bottomTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "bottomTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).getBottomTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).setBottomTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).getBottomTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ComposedCubeMapTexture>(n)
                              .X3DTextureNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).X3DTextureNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n)
                       .X3DTextureNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "frontTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "frontTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).getFrontTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).setFrontTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).getFrontTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "leftTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "leftTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).getLeftTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).setLeftTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).getLeftTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "rightTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "rightTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).getRightTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).setRightTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).getRightTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "textureProperties", X3DFieldType::SFNode, AccessType::InitializeOnly,
        "textureProperties",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).getTextureProperties());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).setTexturePropertiesUnchecked(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ComposedCubeMapTexture>(n).getTextureProperties(),
              &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "topTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "topTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).getTopTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).setTopTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).getTopTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 1}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ComposedCubeMapTexture>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ComposedCubeMapTexture>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ComposedCubeMapTexture::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createComposedCubeMapTexture() {
  return std::make_shared<ComposedCubeMapTexture>();
}

static void cloneFields(const ComposedCubeMapTexture &src,
                        ComposedCubeMapTexture &dst, Remap &remap) {
  dst.setBackTexture(remap(src.getBackTexture()));
  dst.setBottomTexture(remap(src.getBottomTexture()));
  dst.X3DTextureNode::setDescription(src.X3DTextureNode::getDescription());
  dst.setFrontTexture(remap(src.getFrontTexture()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLeftTexture(remap(src.getLeftTexture()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRightTexture(remap(src.getRightTexture()));
  dst.setTexturePropertiesUnchecked(remap(src.getTextureProperties()));
  dst.setTopTexture(remap(src.getTopTexture()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneComposedCubeMapTexture(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ComposedCubeMapTexture))
    return nullptr;
  auto dst = std::make_shared<ComposedCubeMapTexture>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ComposedCubeMapTexture>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
