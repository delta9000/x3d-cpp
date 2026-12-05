#include "x3d/nodes/FontStyle.hpp"

namespace x3d::nodes {
using namespace x3d::core;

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
              dynamic_cast<const FontStyle &>(n).X3DFontStyleNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).X3DFontStyleNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &dynamic_cast<const FontStyle &>(n).X3DFontStyleNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "family", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).getFamily());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).setFamily(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).getFamily(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "horizontal", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).getHorizontal());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).setHorizontal(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).getHorizontal(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const FontStyle &>(n).X3DFontStyleNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).X3DFontStyleNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).X3DFontStyleNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const FontStyle &>(n).X3DFontStyleNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).X3DFontStyleNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).X3DFontStyleNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "justify", X3DFieldType::MFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).getJustify());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).setJustify(
              std::any_cast<std::vector<JustifyChoices>>(v));
        },

        [](const X3DNode &n) -> std::string {
          const auto &vec = dynamic_cast<const FontStyle &>(n).getJustify();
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
          dynamic_cast<FontStyle &>(n).setJustify(std::move(vec));
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).getJustify(),
                  &typeid(std::vector<JustifyChoices>)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<JustifyChoices>::values)});

    t.push_back(FieldInfo{
        "language", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).getLanguage());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).setLanguage(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).getLanguage(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "leftToRight", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).getLeftToRight());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).setLeftToRight(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).getLeftToRight(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n)
                              .X3DFontStyleNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).X3DFontStyleNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n)
                       .X3DFontStyleNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "size", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).getSize());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).setSizeUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).getSize(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "spacing", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).getSpacing());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).setSpacingUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).getSpacing(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).setStyle(
              std::any_cast<FontStyleChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(dynamic_cast<const FontStyle &>(n).getStyle());
        },

        [](X3DNode &n, const std::string &s) {
          FontStyleChoices ev;
          if (from_string(s, ev))
            dynamic_cast<FontStyle &>(n).setStyle(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).getStyle(),
                  &typeid(FontStyleChoices)};
        },

        X3DVersion{3, 0},
        std::span<const char *const>(EnumTokens<FontStyleChoices>::values)});

    t.push_back(FieldInfo{
        "topToBottom", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).getTopToBottom());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).setTopToBottom(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).getTopToBottom(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const FontStyle &>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<FontStyle &>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const FontStyle &>(n).X3DNode::getUSE(),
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
    out.push_back(RangeDiagnostic{nodeType, defName, "size",
                                  "size not above exclusive minimum of 0"});
}

void FontStyle::checkRangesSpacing(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "spacing",
                                  "spacing below minimum of 0"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createFontStyle() {
  return std::make_shared<FontStyle>();
}
} // namespace factory_detail

} // namespace x3d::nodes
