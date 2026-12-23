#include "x3d/nodes/FontStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

FontStyle::FontStyle()
    : _family{getDefaultFamily()}, _horizontal{getDefaultHorizontal()},
      _justify{getDefaultJustify()}, _language{},
      _leftToRight{getDefaultLeftToRight()}, _size{getDefaultSize()},
      _spacing{getDefaultSpacing()}, _topToBottom{getDefaultTopToBottom()} {}

FontStyle::~FontStyle() = default;

std::string FontStyle::getContainerFieldType() { return "xs:NMTOKEN"; }

MFString FontStyle::getDefaultFamily() {
  return std::vector<std::string>{"SERIF"};
}

void FontStyle::setFamily(const MFString &value) { _family = value; }

void FontStyle::setFamily(MFString &&value) { _family = std::move(value); }

SFBool FontStyle::getDefaultHorizontal() { return true; }

std::vector<JustifyChoices> FontStyle::getDefaultJustify() {
  return std::vector<JustifyChoices>{JustifyChoices::BEGIN};
}

void FontStyle::setJustify(const std::vector<JustifyChoices> &value) {
  _justify = value;
}

void FontStyle::setJustify(std::vector<JustifyChoices> &&value) {
  _justify = std::move(value);
}

void FontStyle::setLanguage(const SFString &value) { _language = value; }

void FontStyle::setLanguage(SFString &&value) { _language = std::move(value); }

SFBool FontStyle::getDefaultLeftToRight() { return true; }

SFFloat FontStyle::getDefaultSize() { return 1.0f; }

void FontStyle::validateSize(const SFFloat &value) {
  if (value <= 0.0f)
    throw std::out_of_range("size must be greater than 0");
}

void FontStyle::setSize(const SFFloat &value) {
  validateSize(value);
  setSizeUnchecked(value);
}

void FontStyle::setSizeUnchecked(const SFFloat &value) { _size = value; }

SFFloat FontStyle::getDefaultSpacing() { return 1.0f; }

void FontStyle::validateSpacing(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("spacing must be at least 0");
}

void FontStyle::setSpacing(const SFFloat &value) {
  validateSpacing(value);
  setSpacingUnchecked(value);
}

void FontStyle::setSpacingUnchecked(const SFFloat &value) { _spacing = value; }

FontStyleChoices FontStyle::getDefaultStyle() {
  return FontStyleChoices::PLAIN;
}

SFBool FontStyle::getDefaultTopToBottom() { return true; }

std::string FontStyle::nodeTypeName() const { return "FontStyle"; }

std::string FontStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion FontStyle::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &FontStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FontStyle>(n).X3DFontStyleNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).X3DFontStyleNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).X3DFontStyleNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "family", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).getFamily());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).setFamily(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).getFamily(), &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "horizontal", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).getHorizontal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).setHorizontal(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).getHorizontal(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FontStyle>(n).X3DFontStyleNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).X3DFontStyleNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).X3DFontStyleNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FontStyle>(n).X3DFontStyleNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).X3DFontStyleNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).X3DFontStyleNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "justify", X3DFieldType::MFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).getJustify());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).setJustify(
              std::any_cast<std::vector<JustifyChoices>>(v));
        },

        [](const X3DNode &n) -> std::string {
          const auto &vec = nodeCast<const FontStyle>(n).getJustify();
          std::string out;
          for (std::size_t i = 0; i < vec.size(); ++i) {
            if (i)
              out += ' ';
            out += to_string(vec[i]);
          }
          return out;
        },

        [](X3DNode &n, const std::string &s) {
          std::vector<JustifyChoices> vec;
          for (const auto &tok : parseEnumTokens(s)) {
            JustifyChoices ev;
            if (from_string(tok, ev))
              vec.push_back(ev);
          }
          nodeCast<FontStyle>(n).setJustify(std::move(vec));
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).getJustify(),
                  &typeid(std::vector<JustifyChoices>)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<JustifyChoices>::values)});

    t.push_back(FieldInfo{
        "language", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).getLanguage());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).setLanguage(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).getLanguage(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "leftToRight", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).getLeftToRight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).setLeftToRight(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).getLeftToRight(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FontStyle>(n).X3DFontStyleNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).X3DFontStyleNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).X3DFontStyleNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "size", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).getSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).setSizeUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).getSize(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "spacing", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).getSpacing());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).setSpacingUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).getSpacing(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).setStyle(std::any_cast<FontStyleChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const FontStyle>(n).getStyle());
        },

        [](X3DNode &n, const std::string &s) {
          FontStyleChoices ev;
          if (from_string(s, ev))
            nodeCast<FontStyle>(n).setStyle(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).getStyle(),
                  &typeid(FontStyleChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<FontStyleChoices>::values)});

    t.push_back(FieldInfo{
        "topToBottom", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).getTopToBottom());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).setTopToBottom(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).getTopToBottom(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FontStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FontStyle>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FontStyle>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    return t;
  }();
  return table;
}

void FontStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void FontStyle::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesSize(getSize(), nodeTypeName(), getDEF(), out);

  checkRangesSpacing(getSpacing(), nodeTypeName(), getDEF(), out);
}

void FontStyle::checkRangesSize(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out) {
  if (value <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "size",
        x3d::core::rangeDetail("size", value, "must be greater than 0")});
}

void FontStyle::checkRangesSpacing(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "spacing",
        x3d::core::rangeDetail("spacing", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createFontStyle() {
  return std::make_shared<FontStyle>();
}

static void cloneFields(const FontStyle &src, FontStyle &dst, Remap &remap) {
  dst.X3DFontStyleNode::setClass_(src.X3DFontStyleNode::getClass_());
  dst.shareFamily(src);
  dst.setHorizontal(src.getHorizontal());
  dst.X3DFontStyleNode::setId(src.X3DFontStyleNode::getId());
  dst.X3DFontStyleNode::setIS(remap(src.X3DFontStyleNode::getIS()));
  dst.setJustify(src.getJustify());
  dst.setLanguage(src.getLanguage());
  dst.setLeftToRight(src.getLeftToRight());
  dst.X3DFontStyleNode::setMetadata(remap(src.X3DFontStyleNode::getMetadata()));
  dst.setSizeUnchecked(src.getSize());
  dst.setSpacingUnchecked(src.getSpacing());
  dst.setStyle(src.getStyle());
  dst.setTopToBottom(src.getTopToBottom());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
}

SFNode cloneFontStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(FontStyle))
    return nullptr;
  auto dst = std::make_shared<FontStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const FontStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
