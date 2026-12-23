#include "x3d/nodes/ScreenFontStyle.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ScreenFontStyle::ScreenFontStyle()
    : _family{getDefaultFamily()}, _horizontal{getDefaultHorizontal()},
      _justify{getDefaultJustify()}, _language{},
      _leftToRight{getDefaultLeftToRight()}, _pointSize{getDefaultPointSize()},
      _spacing{getDefaultSpacing()}, _topToBottom{getDefaultTopToBottom()} {}

ScreenFontStyle::~ScreenFontStyle() = default;

std::string ScreenFontStyle::getContainerFieldType() { return "xs:NMTOKEN"; }

MFString ScreenFontStyle::getDefaultFamily() {
  return std::vector<std::string>{"SERIF"};
}

void ScreenFontStyle::setFamily(const MFString &value) { _family = value; }

void ScreenFontStyle::setFamily(MFString &&value) {
  _family = std::move(value);
}

SFBool ScreenFontStyle::getDefaultHorizontal() { return true; }

std::vector<JustifyChoices> ScreenFontStyle::getDefaultJustify() {
  return std::vector<JustifyChoices>{JustifyChoices::BEGIN};
}

void ScreenFontStyle::setJustify(const std::vector<JustifyChoices> &value) {
  _justify = value;
}

void ScreenFontStyle::setJustify(std::vector<JustifyChoices> &&value) {
  _justify = std::move(value);
}

void ScreenFontStyle::setLanguage(const SFString &value) { _language = value; }

void ScreenFontStyle::setLanguage(SFString &&value) {
  _language = std::move(value);
}

SFBool ScreenFontStyle::getDefaultLeftToRight() { return true; }

SFFloat ScreenFontStyle::getDefaultPointSize() { return 12.0f; }

void ScreenFontStyle::validatePointSize(const SFFloat &value) {
  if (value <= 0.0f)
    throw std::out_of_range("pointSize must be greater than 0");
}

void ScreenFontStyle::setPointSize(const SFFloat &value) {
  validatePointSize(value);
  setPointSizeUnchecked(value);
}

void ScreenFontStyle::setPointSizeUnchecked(const SFFloat &value) {
  _pointSize = value;
}

SFFloat ScreenFontStyle::getDefaultSpacing() { return 1.0f; }

void ScreenFontStyle::validateSpacing(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("spacing must be at least 0");
}

void ScreenFontStyle::setSpacing(const SFFloat &value) {
  validateSpacing(value);
  setSpacingUnchecked(value);
}

void ScreenFontStyle::setSpacingUnchecked(const SFFloat &value) {
  _spacing = value;
}

FontStyleChoices ScreenFontStyle::getDefaultStyle() {
  return FontStyleChoices::PLAIN;
}

SFBool ScreenFontStyle::getDefaultTopToBottom() { return true; }

std::string ScreenFontStyle::nodeTypeName() const { return "ScreenFontStyle"; }

std::string ScreenFontStyle::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ScreenFontStyle::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &ScreenFontStyle::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ScreenFontStyle>(n).X3DFontStyleNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).X3DFontStyleNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const ScreenFontStyle>(n).X3DFontStyleNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "family", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).getFamily());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).setFamily(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).getFamily(),
                  &typeid(MFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "horizontal", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).getHorizontal());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).setHorizontal(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).getHorizontal(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ScreenFontStyle>(n).X3DFontStyleNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).X3DFontStyleNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).X3DFontStyleNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ScreenFontStyle>(n).X3DFontStyleNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).X3DFontStyleNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).X3DFontStyleNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "justify", X3DFieldType::MFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).getJustify());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).setJustify(
              std::any_cast<std::vector<JustifyChoices>>(v));
        },

        [](const X3DNode &n) -> std::string {
          const auto &vec = nodeCast<const ScreenFontStyle>(n).getJustify();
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
          nodeCast<ScreenFontStyle>(n).setJustify(std::move(vec));
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).getJustify(),
                  &typeid(std::vector<JustifyChoices>)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(EnumTokens<JustifyChoices>::values)});

    t.push_back(FieldInfo{
        "language", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).getLanguage());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).setLanguage(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).getLanguage(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "leftToRight", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).getLeftToRight());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).setLeftToRight(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).getLeftToRight(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n)
                              .X3DFontStyleNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).X3DFontStyleNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n)
                       .X3DFontStyleNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "pointSize", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).getPointSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).setPointSizeUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).getPointSize(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "spacing", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).getSpacing());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).setSpacingUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).getSpacing(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).setStyle(
              std::any_cast<FontStyleChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(nodeCast<const ScreenFontStyle>(n).getStyle());
        },

        [](X3DNode &n, const std::string &s) {
          FontStyleChoices ev;
          if (from_string(s, ev))
            nodeCast<ScreenFontStyle>(n).setStyle(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).getStyle(),
                  &typeid(FontStyleChoices)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(EnumTokens<FontStyleChoices>::values)});

    t.push_back(FieldInfo{
        "topToBottom", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).getTopToBottom());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).setTopToBottom(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).getTopToBottom(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ScreenFontStyle>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ScreenFontStyle>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ScreenFontStyle>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    return t;
  }();
  return table;
}

void ScreenFontStyle::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ScreenFontStyle::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesPointSize(getPointSize(), nodeTypeName(), getDEF(), out);

  checkRangesSpacing(getSpacing(), nodeTypeName(), getDEF(), out);
}

void ScreenFontStyle::checkRangesPointSize(const SFFloat &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value <= 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "pointSize",
        x3d::core::rangeDetail("pointSize", value, "must be greater than 0")});
}

void ScreenFontStyle::checkRangesSpacing(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "spacing",
        x3d::core::rangeDetail("spacing", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createScreenFontStyle() {
  return std::make_shared<ScreenFontStyle>();
}

static void cloneFields(const ScreenFontStyle &src, ScreenFontStyle &dst,
                        Remap &remap) {
  dst.X3DFontStyleNode::setClass_(src.X3DFontStyleNode::getClass_());
  dst.shareFamily(src);
  dst.setHorizontal(src.getHorizontal());
  dst.X3DFontStyleNode::setId(src.X3DFontStyleNode::getId());
  dst.X3DFontStyleNode::setIS(remap(src.X3DFontStyleNode::getIS()));
  dst.setJustify(src.getJustify());
  dst.setLanguage(src.getLanguage());
  dst.setLeftToRight(src.getLeftToRight());
  dst.X3DFontStyleNode::setMetadata(remap(src.X3DFontStyleNode::getMetadata()));
  dst.setPointSizeUnchecked(src.getPointSize());
  dst.setSpacingUnchecked(src.getSpacing());
  dst.setStyle(src.getStyle());
  dst.setTopToBottom(src.getTopToBottom());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
}

SFNode cloneScreenFontStyle(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ScreenFontStyle))
    return nullptr;
  auto dst = std::make_shared<ScreenFontStyle>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ScreenFontStyle>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
