#include "x3d/nodes/Layout.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

Layout::Layout()
    : _align{getDefaultAlign()}, _offset{getDefaultOffset()},
      _offsetUnits{getDefaultOffsetUnits()}, _scaleMode{getDefaultScaleMode()},
      _size{getDefaultSize()}, _sizeUnits{getDefaultSizeUnits()} {}

Layout::~Layout() = default;

std::string Layout::getContainerFieldType() { return "xs:NMTOKEN"; }

std::vector<LayoutAlignChoices> Layout::getDefaultAlign() {
  return std::vector<LayoutAlignChoices>{LayoutAlignChoices::CENTER,
                                         LayoutAlignChoices::CENTER};
}

void Layout::setAlign(const std::vector<LayoutAlignChoices> &value) {
  _align = value;
}

void Layout::setAlign(std::vector<LayoutAlignChoices> &&value) {
  _align = std::move(value);
}

MFFloat Layout::getDefaultOffset() { return std::vector<float>{0, 0}; }

void Layout::setOffset(const MFFloat &value) { _offset = value; }

void Layout::setOffset(MFFloat &&value) { _offset = std::move(value); }

std::vector<LayoutUnitsChoices> Layout::getDefaultOffsetUnits() {
  return std::vector<LayoutUnitsChoices>{LayoutUnitsChoices::WORLD,
                                         LayoutUnitsChoices::WORLD};
}

void Layout::setOffsetUnits(const std::vector<LayoutUnitsChoices> &value) {
  _offsetUnits = value;
}

void Layout::setOffsetUnits(std::vector<LayoutUnitsChoices> &&value) {
  _offsetUnits = std::move(value);
}

std::vector<LayoutScaleModeChoices> Layout::getDefaultScaleMode() {
  return std::vector<LayoutScaleModeChoices>{LayoutScaleModeChoices::NONE,
                                             LayoutScaleModeChoices::NONE};
}

void Layout::setScaleMode(const std::vector<LayoutScaleModeChoices> &value) {
  _scaleMode = value;
}

void Layout::setScaleMode(std::vector<LayoutScaleModeChoices> &&value) {
  _scaleMode = std::move(value);
}

MFFloat Layout::getDefaultSize() { return std::vector<float>{1, 1}; }

void Layout::setSize(const MFFloat &value) { _size = value; }

void Layout::setSize(MFFloat &&value) { _size = std::move(value); }

std::vector<LayoutUnitsChoices> Layout::getDefaultSizeUnits() {
  return std::vector<LayoutUnitsChoices>{LayoutUnitsChoices::WORLD,
                                         LayoutUnitsChoices::WORLD};
}

void Layout::setSizeUnits(const std::vector<LayoutUnitsChoices> &value) {
  _sizeUnits = value;
}

void Layout::setSizeUnits(std::vector<LayoutUnitsChoices> &&value) {
  _sizeUnits = std::move(value);
}

std::string Layout::nodeTypeName() const { return "Layout"; }

std::string Layout::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion Layout::introducedIn() const { return X3DVersion{3, 2}; }

const FieldTable &Layout::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "align", X3DFieldType::MFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).getAlign());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).setAlign(
              std::any_cast<std::vector<LayoutAlignChoices>>(v));
        },

        [](const X3DNode &n) -> std::string {
          const auto &vec = nodeCast<const Layout>(n).getAlign();
          std::string out;
          for (std::size_t i = 0; i < vec.size(); ++i) {
            if (i)
              out += ' ';
            out += to_string(vec[i]);
          }
          return out;
        },

        [](X3DNode &n, const std::string &s) {
          std::vector<LayoutAlignChoices> vec;
          for (const auto &tok : parseEnumTokens(s)) {
            LayoutAlignChoices ev;
            if (from_string(tok, ev))
              vec.push_back(ev);
          }
          nodeCast<Layout>(n).setAlign(std::move(vec));
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).getAlign(),
                  &typeid(std::vector<LayoutAlignChoices>)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(EnumTokens<LayoutAlignChoices>::values)});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).X3DNode::getIS(), &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "offset", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).getOffset());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).setOffset(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).getOffset(), &typeid(MFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "offsetUnits", X3DFieldType::MFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).getOffsetUnits());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).setOffsetUnits(
              std::any_cast<std::vector<LayoutUnitsChoices>>(v));
        },

        [](const X3DNode &n) -> std::string {
          const auto &vec = nodeCast<const Layout>(n).getOffsetUnits();
          std::string out;
          for (std::size_t i = 0; i < vec.size(); ++i) {
            if (i)
              out += ' ';
            out += to_string(vec[i]);
          }
          return out;
        },

        [](X3DNode &n, const std::string &s) {
          std::vector<LayoutUnitsChoices> vec;
          for (const auto &tok : parseEnumTokens(s)) {
            LayoutUnitsChoices ev;
            if (from_string(tok, ev))
              vec.push_back(ev);
          }
          nodeCast<Layout>(n).setOffsetUnits(std::move(vec));
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).getOffsetUnits(),
                  &typeid(std::vector<LayoutUnitsChoices>)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(EnumTokens<LayoutUnitsChoices>::values)});

    t.push_back(FieldInfo{
        "scaleMode", X3DFieldType::MFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).getScaleMode());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).setScaleMode(
              std::any_cast<std::vector<LayoutScaleModeChoices>>(v));
        },

        [](const X3DNode &n) -> std::string {
          const auto &vec = nodeCast<const Layout>(n).getScaleMode();
          std::string out;
          for (std::size_t i = 0; i < vec.size(); ++i) {
            if (i)
              out += ' ';
            out += to_string(vec[i]);
          }
          return out;
        },

        [](X3DNode &n, const std::string &s) {
          std::vector<LayoutScaleModeChoices> vec;
          for (const auto &tok : parseEnumTokens(s)) {
            LayoutScaleModeChoices ev;
            if (from_string(tok, ev))
              vec.push_back(ev);
          }
          nodeCast<Layout>(n).setScaleMode(std::move(vec));
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).getScaleMode(),
                  &typeid(std::vector<LayoutScaleModeChoices>)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(
            EnumTokens<LayoutScaleModeChoices>::values)});

    t.push_back(FieldInfo{
        "size", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).getSize());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).setSize(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).getSize(), &typeid(MFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "sizeUnits", X3DFieldType::MFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).getSizeUnits());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).setSizeUnits(
              std::any_cast<std::vector<LayoutUnitsChoices>>(v));
        },

        [](const X3DNode &n) -> std::string {
          const auto &vec = nodeCast<const Layout>(n).getSizeUnits();
          std::string out;
          for (std::size_t i = 0; i < vec.size(); ++i) {
            if (i)
              out += ' ';
            out += to_string(vec[i]);
          }
          return out;
        },

        [](X3DNode &n, const std::string &s) {
          std::vector<LayoutUnitsChoices> vec;
          for (const auto &tok : parseEnumTokens(s)) {
            LayoutUnitsChoices ev;
            if (from_string(tok, ev))
              vec.push_back(ev);
          }
          nodeCast<Layout>(n).setSizeUnits(std::move(vec));
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).getSizeUnits(),
                  &typeid(std::vector<LayoutUnitsChoices>)};
        },

        X3DVersion{3, 2},
        std::span<const char *const>(EnumTokens<LayoutUnitsChoices>::values)});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const Layout>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<Layout>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const Layout>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void Layout::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createLayout() { return std::make_shared<Layout>(); }

static void cloneFields(const Layout &src, Layout &dst, Remap &remap) {
  dst.setAlign(src.getAlign());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setOffset(src.getOffset());
  dst.setOffsetUnits(src.getOffsetUnits());
  dst.setScaleMode(src.getScaleMode());
  dst.setSize(src.getSize());
  dst.setSizeUnits(src.getSizeUnits());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneLayout(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(Layout))
    return nullptr;
  auto dst = std::make_shared<Layout>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const Layout>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
