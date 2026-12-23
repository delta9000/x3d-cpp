#include "x3d/nodes/MultiTexture.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

MultiTexture::MultiTexture() noexcept
    : _alpha{getDefaultAlpha()}, _color{getDefaultColor()}, _function{},
      _mode{}, _source{}, _texture{} {}

MultiTexture::~MultiTexture() { releaseNodeRefs(_texture); }

std::string MultiTexture::getContainerFieldType() {
  return "containerFieldChoicesX3DTexture2DNode";
}

SFFloat MultiTexture::getDefaultAlpha() { return 1; }

void MultiTexture::validateAlpha(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("alpha must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("alpha must be at most 1");
}

void MultiTexture::setAlpha(const SFFloat &value) {
  validateAlpha(value);
  setAlphaUnchecked(value);
}

void MultiTexture::setAlphaUnchecked(const SFFloat &value) { _alpha = value; }

SFColor MultiTexture::getDefaultColor() { return SFColor{1, 1, 1}; }

void MultiTexture::validateColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("color.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("color.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("color.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("color.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("color.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("color.b must be at most 1");
}

void MultiTexture::setColor(const SFColor &value) {
  validateColor(value);
  setColorUnchecked(value);
}

void MultiTexture::setColorUnchecked(const SFColor &value) { _color = value; }

void MultiTexture::setColor(SFColor &&value) {
  validateColor(value);
  _color = std::move(value);
}

void MultiTexture::setFunction(const MFString &value) { _function = value; }

void MultiTexture::setFunction(MFString &&value) {
  _function = std::move(value);
}

void MultiTexture::setMode(const MFString &value) { _mode = value; }

void MultiTexture::setMode(MFString &&value) { _mode = std::move(value); }

void MultiTexture::setSource(const MFString &value) { _source = value; }

void MultiTexture::setSource(MFString &&value) { _source = std::move(value); }

const std::vector<std::string> &MultiTexture::acceptableTextureNodeTypes() {
  static const std::vector<std::string> types = {"X3DSingleTextureNode"};
  return types;
}

void MultiTexture::setTexture(const MFNode &value) { _texture = value; }

void MultiTexture::setTexture(MFNode &&value) { _texture = std::move(value); }

std::string MultiTexture::nodeTypeName() const { return "MultiTexture"; }

std::string MultiTexture::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion MultiTexture::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &MultiTexture::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(
        FieldInfo{"alpha", X3DFieldType::SFFloat, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const MultiTexture>(n).getAlpha());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<MultiTexture>(n).setAlphaUnchecked(
                        std::any_cast<SFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const MultiTexture>(n).getAlpha(),
                            &typeid(SFFloat)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"color", X3DFieldType::SFColor, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const MultiTexture>(n).getColor());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<MultiTexture>(n).setColorUnchecked(
                        std::any_cast<SFColor>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const MultiTexture>(n).getColor(),
                            &typeid(SFColor)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTexture>(n).X3DTextureNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).X3DTextureNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const MultiTexture>(n).X3DTextureNode::getDescription(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "function", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).getFunction());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).setFunction(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).getFunction(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const MultiTexture>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "mode", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).getMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).setMode(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).getMode(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "source", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).getSource());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).setSource(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).getSource(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "texture", X3DFieldType::MFNode, AccessType::InputOutput, "texture",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).getTexture());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).setTexture(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).getTexture(),
                  &typeid(MFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const MultiTexture>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<MultiTexture>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const MultiTexture>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void MultiTexture::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void MultiTexture::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesAlpha(getAlpha(), nodeTypeName(), getDEF(), out);

  checkRangesColor(getColor(), nodeTypeName(), getDEF(), out);
}

void MultiTexture::checkRangesAlpha(const SFFloat &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "alpha",
        x3d::core::rangeDetail("alpha", value, "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "alpha",
        x3d::core::rangeDetail("alpha", value, "must be at most 1")});
}

void MultiTexture::checkRangesColor(const SFColor &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.r", value.r, "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.r", value.r, "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.g", value.g, "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.g", value.g, "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.b", value.b, "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.b", value.b, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createMultiTexture() {
  return std::make_shared<MultiTexture>();
}

static void cloneFields(const MultiTexture &src, MultiTexture &dst,
                        Remap &remap) {
  dst.setAlphaUnchecked(src.getAlpha());
  dst.setColorUnchecked(src.getColor());
  dst.X3DTextureNode::setDescription(src.X3DTextureNode::getDescription());
  dst.shareFunction(src);
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.shareMode(src);
  dst.shareSource(src);
  dst.setTexture(remap(src.getTexture()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneMultiTexture(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(MultiTexture))
    return nullptr;
  auto dst = std::make_shared<MultiTexture>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const MultiTexture>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
