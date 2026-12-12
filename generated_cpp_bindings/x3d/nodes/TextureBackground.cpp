#include "x3d/nodes/TextureBackground.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

TextureBackground::TextureBackground()
    : _backTexture{getDefaultBackTexture()},
      _bottomTexture{getDefaultBottomTexture()},
      _frontTexture{getDefaultFrontTexture()},
      _leftTexture{getDefaultLeftTexture()},
      _rightTexture{getDefaultRightTexture()},
      _topTexture{getDefaultTopTexture()} {}

TextureBackground::~TextureBackground() {
  releaseNodeRefs(_backTexture);
  releaseNodeRefs(_bottomTexture);
  releaseNodeRefs(_frontTexture);
  releaseNodeRefs(_leftTexture);
  releaseNodeRefs(_rightTexture);
  releaseNodeRefs(_topTexture);
}

std::string TextureBackground::getContainerFieldType() { return "xs:NMTOKEN"; }

SFNode TextureBackground::getDefaultBackTexture() { return nullptr; }

const std::vector<std::string> &
TextureBackground::acceptableBackTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode",
                                                 "MultiTexture"};
  return types;
}

void TextureBackground::setBackTexture(const SFNode &value) {
  _backTexture = value;
}

void TextureBackground::setBackTexture(SFNode &&value) {
  _backTexture = std::move(value);
}

SFNode TextureBackground::getDefaultBottomTexture() { return nullptr; }

const std::vector<std::string> &
TextureBackground::acceptableBottomTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode",
                                                 "MultiTexture"};
  return types;
}

void TextureBackground::setBottomTexture(const SFNode &value) {
  _bottomTexture = value;
}

void TextureBackground::setBottomTexture(SFNode &&value) {
  _bottomTexture = std::move(value);
}

SFNode TextureBackground::getDefaultFrontTexture() { return nullptr; }

const std::vector<std::string> &
TextureBackground::acceptableFrontTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode",
                                                 "MultiTexture"};
  return types;
}

void TextureBackground::setFrontTexture(const SFNode &value) {
  _frontTexture = value;
}

void TextureBackground::setFrontTexture(SFNode &&value) {
  _frontTexture = std::move(value);
}

SFNode TextureBackground::getDefaultLeftTexture() { return nullptr; }

const std::vector<std::string> &
TextureBackground::acceptableLeftTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode",
                                                 "MultiTexture"};
  return types;
}

void TextureBackground::setLeftTexture(const SFNode &value) {
  _leftTexture = value;
}

void TextureBackground::setLeftTexture(SFNode &&value) {
  _leftTexture = std::move(value);
}

SFNode TextureBackground::getDefaultRightTexture() { return nullptr; }

const std::vector<std::string> &
TextureBackground::acceptableRightTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode",
                                                 "MultiTexture"};
  return types;
}

void TextureBackground::setRightTexture(const SFNode &value) {
  _rightTexture = value;
}

void TextureBackground::setRightTexture(SFNode &&value) {
  _rightTexture = std::move(value);
}

SFNode TextureBackground::getDefaultTopTexture() { return nullptr; }

const std::vector<std::string> &
TextureBackground::acceptableTopTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DTexture2DNode",
                                                 "MultiTexture"};
  return types;
}

void TextureBackground::setTopTexture(const SFNode &value) {
  _topTexture = value;
}

void TextureBackground::setTopTexture(SFNode &&value) {
  _topTexture = std::move(value);
}

std::string TextureBackground::nodeTypeName() const {
  return "TextureBackground";
}

std::string TextureBackground::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TextureBackground::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &TextureBackground::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "backTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "backTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).getBackTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).setBackTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).getBackTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bindTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureBackground>(n)
                              .X3DBindableNode::getBindTime());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).X3DBindableNode::emitBindTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n)
                       .X3DBindableNode::getBindTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "bottomTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "bottomTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).getBottomTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).setBottomTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).getBottomTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "frontTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "frontTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).getFrontTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).setFrontTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).getFrontTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "groundAngle", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureBackground>(n)
                              .X3DBackgroundNode::getGroundAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n)
              .X3DBackgroundNode::setGroundAngleUnchecked(
                  std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n)
                       .X3DBackgroundNode::getGroundAngle(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "groundColor", X3DFieldType::MFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureBackground>(n)
                              .X3DBackgroundNode::getGroundColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n)
              .X3DBackgroundNode::setGroundColorUnchecked(
                  std::any_cast<MFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n)
                       .X3DBackgroundNode::getGroundColor(),
                  &typeid(MFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"isBound", X3DFieldType::SFBool, AccessType::OutputOnly, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const TextureBackground>(n)
                                        .X3DBindableNode::getIsBound());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<TextureBackground>(n).X3DBindableNode::emitIsBound(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const TextureBackground>(n)
                                 .X3DBindableNode::getIsBound(),
                            &typeid(SFBool)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "leftTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "leftTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).getLeftTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).setLeftTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).getLeftTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "rightTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "rightTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).getRightTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).setRightTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).getRightTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"set_bind", X3DFieldType::SFBool, AccessType::InputOnly, "",

                  nullptr,

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<TextureBackground>(n).X3DBindableNode::onSet_bind(
                        std::any_cast<SFBool>(v));
                  },

                  nullptr, nullptr

                  ,

                  nullptr,

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skyAngle", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureBackground>(n)
                              .X3DBackgroundNode::getSkyAngle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n)
              .X3DBackgroundNode::setSkyAngleUnchecked(
                  std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n)
                       .X3DBackgroundNode::getSkyAngle(),
                  &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "skyColor", X3DFieldType::MFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureBackground>(n)
                              .X3DBackgroundNode::getSkyColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n)
              .X3DBackgroundNode::setSkyColorUnchecked(
                  std::any_cast<MFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n)
                       .X3DBackgroundNode::getSkyColor(),
                  &typeid(MFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "topTexture", X3DFieldType::SFNode, AccessType::InputOutput,
        "topTexture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureBackground>(n).getTopTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).setTopTexture(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).getTopTexture(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "transparency", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const TextureBackground>(n)
                              .X3DBackgroundNode::getTransparency());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n)
              .X3DBackgroundNode::setTransparencyUnchecked(
                  std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n)
                       .X3DBackgroundNode::getTransparency(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureBackground>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureBackground>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureBackground>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TextureBackground::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void TextureBackground::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  X3DBackgroundNode::checkRangesGroundAngle(X3DBackgroundNode::getGroundAngle(),
                                            nodeTypeName(), getDEF(), out);

  X3DBackgroundNode::checkRangesGroundColor(X3DBackgroundNode::getGroundColor(),
                                            nodeTypeName(), getDEF(), out);

  X3DBackgroundNode::checkRangesSkyAngle(X3DBackgroundNode::getSkyAngle(),
                                         nodeTypeName(), getDEF(), out);

  X3DBackgroundNode::checkRangesSkyColor(X3DBackgroundNode::getSkyColor(),
                                         nodeTypeName(), getDEF(), out);

  X3DBackgroundNode::checkRangesTransparency(
      X3DBackgroundNode::getTransparency(), nodeTypeName(), getDEF(), out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTextureBackground() {
  return std::make_shared<TextureBackground>();
}

static void cloneFields(const TextureBackground &src, TextureBackground &dst,
                        Remap &remap) {
  dst.setBackTexture(remap(src.getBackTexture()));
  dst.X3DBindableNode::emitBindTime(src.X3DBindableNode::getBindTime());
  dst.setBottomTexture(remap(src.getBottomTexture()));
  dst.setFrontTexture(remap(src.getFrontTexture()));
  dst.X3DBackgroundNode::setGroundAngleUnchecked(
      src.X3DBackgroundNode::getGroundAngle());
  dst.X3DBackgroundNode::setGroundColorUnchecked(
      src.X3DBackgroundNode::getGroundColor());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DBindableNode::emitIsBound(src.X3DBindableNode::getIsBound());
  dst.setLeftTexture(remap(src.getLeftTexture()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setRightTexture(remap(src.getRightTexture()));
  dst.X3DBackgroundNode::setSkyAngleUnchecked(
      src.X3DBackgroundNode::getSkyAngle());
  dst.X3DBackgroundNode::setSkyColorUnchecked(
      src.X3DBackgroundNode::getSkyColor());
  dst.setTopTexture(remap(src.getTopTexture()));
  dst.X3DBackgroundNode::setTransparencyUnchecked(
      src.X3DBackgroundNode::getTransparency());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTextureBackground(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TextureBackground))
    return nullptr;
  auto dst = std::make_shared<TextureBackground>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TextureBackground>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
