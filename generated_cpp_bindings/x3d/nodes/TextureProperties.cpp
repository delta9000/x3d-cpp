#include "x3d/nodes/TextureProperties.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

TextureProperties::TextureProperties() noexcept
    : _anisotropicDegree{getDefaultAnisotropicDegree()},
      _borderColor{getDefaultBorderColor()},
      _borderWidth{getDefaultBorderWidth()},
      _generateMipMaps{getDefaultGenerateMipMaps()},
      _texturePriority{getDefaultTexturePriority()} {}

TextureProperties::~TextureProperties() = default;

std::string TextureProperties::getContainerFieldType() { return "xs:NMTOKEN"; }

SFFloat TextureProperties::getDefaultAnisotropicDegree() { return 1; }

void TextureProperties::validateAnisotropicDegree(const SFFloat &value) {
  if (value < 1.0f)
    throw std::out_of_range("anisotropicDegree must be at least 1");
}

void TextureProperties::setAnisotropicDegree(const SFFloat &value) {
  validateAnisotropicDegree(value);
  setAnisotropicDegreeUnchecked(value);
}

void TextureProperties::setAnisotropicDegreeUnchecked(const SFFloat &value) {
  _anisotropicDegree = value;
}

SFColorRGBA TextureProperties::getDefaultBorderColor() {
  return SFColorRGBA{0, 0, 0, 0};
}

void TextureProperties::validateBorderColor(const SFColorRGBA &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("borderColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("borderColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("borderColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("borderColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("borderColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("borderColor.b must be at most 1");

  if (value.a < 0.0f)
    throw std::out_of_range("borderColor.a must be at least 0");
  if (value.a > 1.0f)
    throw std::out_of_range("borderColor.a must be at most 1");
}

void TextureProperties::setBorderColor(const SFColorRGBA &value) {
  validateBorderColor(value);
  setBorderColorUnchecked(value);
}

void TextureProperties::setBorderColorUnchecked(const SFColorRGBA &value) {
  _borderColor = value;
}

void TextureProperties::setBorderColor(SFColorRGBA &&value) {
  validateBorderColor(value);
  _borderColor = std::move(value);
}

SFInt32 TextureProperties::getDefaultBorderWidth() { return 0; }

void TextureProperties::validateBorderWidth(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("borderWidth must be at least 0");
}

void TextureProperties::setBorderWidth(const SFInt32 &value) {
  validateBorderWidth(value);
  setBorderWidthUnchecked(value);
}

void TextureProperties::setBorderWidthUnchecked(const SFInt32 &value) {
  _borderWidth = value;
}

TextureBoundaryModeChoices TextureProperties::getDefaultBoundaryModeR() {
  return TextureBoundaryModeChoices::REPEAT;
}

TextureBoundaryModeChoices TextureProperties::getDefaultBoundaryModeS() {
  return TextureBoundaryModeChoices::REPEAT;
}

TextureBoundaryModeChoices TextureProperties::getDefaultBoundaryModeT() {
  return TextureBoundaryModeChoices::REPEAT;
}

SFBool TextureProperties::getDefaultGenerateMipMaps() { return false; }

TextureMagnificationModeChoices
TextureProperties::getDefaultMagnificationFilter() {
  return TextureMagnificationModeChoices::DEFAULT;
}

TextureMinificationModeChoices
TextureProperties::getDefaultMinificationFilter() {
  return TextureMinificationModeChoices::DEFAULT;
}

TextureCompressionModeChoices
TextureProperties::getDefaultTextureCompression() {
  return TextureCompressionModeChoices::DEFAULT;
}

SFFloat TextureProperties::getDefaultTexturePriority() { return 0; }

void TextureProperties::validateTexturePriority(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("texturePriority must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("texturePriority must be at most 1");
}

void TextureProperties::setTexturePriority(const SFFloat &value) {
  validateTexturePriority(value);
  setTexturePriorityUnchecked(value);
}

void TextureProperties::setTexturePriorityUnchecked(const SFFloat &value) {
  _texturePriority = value;
}

std::string TextureProperties::nodeTypeName() const {
  return "TextureProperties";
}

std::string TextureProperties::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion TextureProperties::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &TextureProperties::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "anisotropicDegree", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getAnisotropicDegree());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setAnisotropicDegreeUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getAnisotropicDegree(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "borderColor", X3DFieldType::SFColorRGBA, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getBorderColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setBorderColorUnchecked(
              std::any_cast<SFColorRGBA>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getBorderColor(),
                  &typeid(SFColorRGBA)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "borderWidth", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getBorderWidth());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setBorderWidthUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getBorderWidth(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "boundaryModeR", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getBoundaryModeR());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setBoundaryModeR(
              std::any_cast<TextureBoundaryModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const TextureProperties>(n).getBoundaryModeR());
        },

        [](X3DNode &n, const std::string &s) {
          TextureBoundaryModeChoices ev;
          if (from_string(s, ev))
            nodeCast<TextureProperties>(n).setBoundaryModeR(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getBoundaryModeR(),
                  &typeid(TextureBoundaryModeChoices)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<TextureBoundaryModeChoices>::values)});

    t.push_back(FieldInfo{
        "boundaryModeS", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getBoundaryModeS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setBoundaryModeS(
              std::any_cast<TextureBoundaryModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const TextureProperties>(n).getBoundaryModeS());
        },

        [](X3DNode &n, const std::string &s) {
          TextureBoundaryModeChoices ev;
          if (from_string(s, ev))
            nodeCast<TextureProperties>(n).setBoundaryModeS(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getBoundaryModeS(),
                  &typeid(TextureBoundaryModeChoices)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<TextureBoundaryModeChoices>::values)});

    t.push_back(FieldInfo{
        "boundaryModeT", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getBoundaryModeT());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setBoundaryModeT(
              std::any_cast<TextureBoundaryModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const TextureProperties>(n).getBoundaryModeT());
        },

        [](X3DNode &n, const std::string &s) {
          TextureBoundaryModeChoices ev;
          if (from_string(s, ev))
            nodeCast<TextureProperties>(n).setBoundaryModeT(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getBoundaryModeT(),
                  &typeid(TextureBoundaryModeChoices)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<TextureBoundaryModeChoices>::values)});

    t.push_back(FieldInfo{
        "generateMipMaps", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getGenerateMipMaps());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setGenerateMipMapsUnchecked(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getGenerateMipMaps(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "magnificationFilter", X3DFieldType::SFEnum, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getMagnificationFilter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setMagnificationFilter(
              std::any_cast<TextureMagnificationModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const TextureProperties>(n).getMagnificationFilter());
        },

        [](X3DNode &n, const std::string &s) {
          TextureMagnificationModeChoices ev;
          if (from_string(s, ev))
            nodeCast<TextureProperties>(n).setMagnificationFilter(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const TextureProperties>(n).getMagnificationFilter(),
              &typeid(TextureMagnificationModeChoices)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<TextureMagnificationModeChoices>::values)});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "minificationFilter", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getMinificationFilter());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setMinificationFilter(
              std::any_cast<TextureMinificationModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const TextureProperties>(n).getMinificationFilter());
        },

        [](X3DNode &n, const std::string &s) {
          TextureMinificationModeChoices ev;
          if (from_string(s, ev))
            nodeCast<TextureProperties>(n).setMinificationFilter(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getMinificationFilter(),
                  &typeid(TextureMinificationModeChoices)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<TextureMinificationModeChoices>::values)});

    t.push_back(FieldInfo{
        "textureCompression", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getTextureCompression());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setTextureCompression(
              std::any_cast<TextureCompressionModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              nodeCast<const TextureProperties>(n).getTextureCompression());
        },

        [](X3DNode &n, const std::string &s) {
          TextureCompressionModeChoices ev;
          if (from_string(s, ev))
            nodeCast<TextureProperties>(n).setTextureCompression(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getTextureCompression(),
                  &typeid(TextureCompressionModeChoices)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<TextureCompressionModeChoices>::values)});

    t.push_back(FieldInfo{
        "texturePriority", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).getTexturePriority());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).setTexturePriorityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).getTexturePriority(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const TextureProperties>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<TextureProperties>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const TextureProperties>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void TextureProperties::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void TextureProperties::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesAnisotropicDegree(getAnisotropicDegree(), nodeTypeName(), getDEF(),
                               out);

  checkRangesBorderColor(getBorderColor(), nodeTypeName(), getDEF(), out);

  checkRangesBorderWidth(getBorderWidth(), nodeTypeName(), getDEF(), out);

  checkRangesTexturePriority(getTexturePriority(), nodeTypeName(), getDEF(),
                             out);
}

void TextureProperties::checkRangesAnisotropicDegree(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "anisotropicDegree",
                        x3d::core::rangeDetail("anisotropicDegree", value,
                                               "must be at least 1")});
}

void TextureProperties::checkRangesBorderColor(
    const SFColorRGBA &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "borderColor",
                        x3d::core::rangeDetail("borderColor.r", value.r,
                                               "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "borderColor",
        x3d::core::rangeDetail("borderColor.r", value.r, "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "borderColor",
                        x3d::core::rangeDetail("borderColor.g", value.g,
                                               "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "borderColor",
        x3d::core::rangeDetail("borderColor.g", value.g, "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "borderColor",
                        x3d::core::rangeDetail("borderColor.b", value.b,
                                               "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "borderColor",
        x3d::core::rangeDetail("borderColor.b", value.b, "must be at most 1")});

  if (value.a < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "borderColor",
                        x3d::core::rangeDetail("borderColor.a", value.a,
                                               "must be at least 0")});
  if (value.a > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "borderColor",
        x3d::core::rangeDetail("borderColor.a", value.a, "must be at most 1")});
}

void TextureProperties::checkRangesBorderWidth(
    const SFInt32 &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "borderWidth",
        x3d::core::rangeDetail("borderWidth", value, "must be at least 0")});
}

void TextureProperties::checkRangesTexturePriority(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "texturePriority",
                        x3d::core::rangeDetail("texturePriority", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "texturePriority",
        x3d::core::rangeDetail("texturePriority", value, "must be at most 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createTextureProperties() {
  return std::make_shared<TextureProperties>();
}

static void cloneFields(const TextureProperties &src, TextureProperties &dst,
                        Remap &remap) {
  dst.setAnisotropicDegreeUnchecked(src.getAnisotropicDegree());
  dst.setBorderColorUnchecked(src.getBorderColor());
  dst.setBorderWidthUnchecked(src.getBorderWidth());
  dst.setBoundaryModeR(src.getBoundaryModeR());
  dst.setBoundaryModeS(src.getBoundaryModeS());
  dst.setBoundaryModeT(src.getBoundaryModeT());
  dst.setGenerateMipMapsUnchecked(src.getGenerateMipMaps());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setMagnificationFilter(src.getMagnificationFilter());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setMinificationFilter(src.getMinificationFilter());
  dst.setTextureCompression(src.getTextureCompression());
  dst.setTexturePriorityUnchecked(src.getTexturePriority());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneTextureProperties(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(TextureProperties))
    return nullptr;
  auto dst = std::make_shared<TextureProperties>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const TextureProperties>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
