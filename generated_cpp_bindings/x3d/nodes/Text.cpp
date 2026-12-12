#include "x3d/nodes/Text.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Text::Text() noexcept
    : _fontStyle{getDefaultFontStyle()}, _length{}, _lineBounds{},
      _maxExtent{getDefaultMaxExtent()}, _origin{}, _solid{getDefaultSolid()},
      _string{}, _textBounds{} {}

Text::~Text() { releaseNodeRefs(_fontStyle); }

std::string Text::getContainerFieldType() { return "xs:NMTOKEN"; }

SFNode Text::getDefaultFontStyle() { return nullptr; }

const std::vector<std::string> &Text::acceptableFontStyleNodeTypes() {
  static const std::vector<std::string> types = {"X3DFontStyleNode"};
  return types;
}

void Text::setFontStyle(const SFNode &value) { _fontStyle = value; }

void Text::setFontStyle(SFNode &&value) { _fontStyle = std::move(value); }

void Text::validateLength(const MFFloat &value) {
  for (const auto &v : value) {

    if (v < 0.0f)
      throw std::out_of_range("length below minimum of 0");
  }
}

void Text::setLength(const MFFloat &value) {
  validateLength(value);
  setLengthUnchecked(value);
}

void Text::setLengthUnchecked(const MFFloat &value) { _length = value; }

void Text::setLength(MFFloat &&value) {
  validateLength(value);
  _length = std::move(value);
}

void Text::emitLineBounds(const MFVec2f &value) { _lineBounds = value; }

SFFloat Text::getDefaultMaxExtent() { return 0.0f; }

void Text::validateMaxExtent(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("maxExtent below minimum of 0");
}

void Text::setMaxExtent(const SFFloat &value) {
  validateMaxExtent(value);
  setMaxExtentUnchecked(value);
}

void Text::setMaxExtentUnchecked(const SFFloat &value) { _maxExtent = value; }

SFBool Text::getDefaultSolid() { return false; }

void Text::setString(const MFString &value) { _string = value; }

void Text::setString(MFString &&value) { _string = std::move(value); }

std::string Text::nodeTypeName() const { return "Text"; }

std::string Text::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Text::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &Text::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "fontStyle", X3DFieldType::SFNode, AccessType::InputOutput, "fontStyle",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).getFontStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).setFontStyle(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).getFontStyle(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).X3DNode::getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "length", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).getLength());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).setLengthUnchecked(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).getLength(), &typeid(MFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "lineBounds", X3DFieldType::MFVec2f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).getLineBounds());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).emitLineBounds(std::any_cast<MFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).getLineBounds(), &typeid(MFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "maxExtent", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).getMaxExtent());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).setMaxExtentUnchecked(std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).getMaxExtent(), &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "origin", X3DFieldType::SFVec3f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).getOrigin());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).emitOrigin(std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).getOrigin(), &typeid(SFVec3f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "solid", X3DFieldType::SFBool, AccessType::InitializeOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).getSolid());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).setSolidUnchecked(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).getSolid(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "string", X3DFieldType::MFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).getString());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).setString(std::any_cast<MFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).getString(), &typeid(MFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "textBounds", X3DFieldType::SFVec2f, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).getTextBounds());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).emitTextBounds(std::any_cast<SFVec2f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).getTextBounds(), &typeid(SFVec2f)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).X3DNode::getId(), &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Text>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Text>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Text>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Text::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void Text::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesLength(getLength(), nodeTypeName(), getDEF(), out);

  checkRangesMaxExtent(getMaxExtent(), nodeTypeName(), getDEF(), out);
}

void Text::checkRangesLength(const MFFloat &value, const std::string &nodeType,
                             const std::string &defName,
                             std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v < 0.0f)
      out.push_back(RangeDiagnostic{nodeType, defName, "length",
                                    "length below minimum of 0"});
  }
}

void Text::checkRangesMaxExtent(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{nodeType, defName, "maxExtent",
                                  "maxExtent below minimum of 0"});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createText() { return std::make_shared<Text>(); }

static void cloneFields(const Text &src, Text &dst, Remap &remap) {
  dst.setFontStyle(remap(src.getFontStyle()));
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.setLengthUnchecked(src.getLength());
  dst.emitLineBounds(src.getLineBounds());
  dst.setMaxExtentUnchecked(src.getMaxExtent());
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitOrigin(src.getOrigin());
  dst.setSolidUnchecked(src.getSolid());
  dst.setString(src.getString());
  dst.emitTextBounds(src.getTextBounds());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneText(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Text))
    return nullptr;
  auto dst = std::make_shared<Text>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Text>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
