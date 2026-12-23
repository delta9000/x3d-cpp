#include "x3d/nodes/ColorRGBA.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ColorRGBA::ColorRGBA() noexcept : _color{} {}

ColorRGBA::~ColorRGBA() = default;

std::string ColorRGBA::getContainerFieldType() {
  return "containerFieldChoicesColor";
}

void ColorRGBA::validateColor(const MFColorRGBA &value) {
  for (const auto &v : value) {

    if (v.r < 0.0f)
      throw std::out_of_range("color.r must be at least 0");
    if (v.r > 1.0f)
      throw std::out_of_range("color.r must be at most 1");

    if (v.g < 0.0f)
      throw std::out_of_range("color.g must be at least 0");
    if (v.g > 1.0f)
      throw std::out_of_range("color.g must be at most 1");

    if (v.b < 0.0f)
      throw std::out_of_range("color.b must be at least 0");
    if (v.b > 1.0f)
      throw std::out_of_range("color.b must be at most 1");

    if (v.a < 0.0f)
      throw std::out_of_range("color.a must be at least 0");
    if (v.a > 1.0f)
      throw std::out_of_range("color.a must be at most 1");
  }
}

void ColorRGBA::setColor(const MFColorRGBA &value) {
  validateColor(value);
  setColorUnchecked(value);
}

void ColorRGBA::setColorUnchecked(const MFColorRGBA &value) { _color = value; }

void ColorRGBA::setColor(MFColorRGBA &&value) {
  validateColor(value);
  _color = std::move(value);
}

std::string ColorRGBA::nodeTypeName() const { return "ColorRGBA"; }

std::string ColorRGBA::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ColorRGBA::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &ColorRGBA::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "color", X3DFieldType::MFColorRGBA, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorRGBA>(n).getColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorRGBA>(n).setColorUnchecked(
              std::any_cast<MFColorRGBA>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorRGBA>(n).getColor(),
                  &typeid(MFColorRGBA)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorRGBA>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorRGBA>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorRGBA>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorRGBA>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorRGBA>(n).X3DNode::setMetadata(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorRGBA>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorRGBA>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorRGBA>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorRGBA>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorRGBA>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorRGBA>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorRGBA>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorRGBA>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorRGBA>(n).X3DNode::setClass_(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorRGBA>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorRGBA>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorRGBA>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorRGBA>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorRGBA>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorRGBA>(n).X3DNode::setStyle(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorRGBA>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ColorRGBA::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ColorRGBA::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesColor(getColor(), nodeTypeName(), getDEF(), out);
}

void ColorRGBA::checkRangesColor(const MFColorRGBA &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v.r < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "color",
          x3d::core::rangeDetail("color.r", v.r, "must be at least 0")});
    if (v.r > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "color",
          x3d::core::rangeDetail("color.r", v.r, "must be at most 1")});

    if (v.g < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "color",
          x3d::core::rangeDetail("color.g", v.g, "must be at least 0")});
    if (v.g > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "color",
          x3d::core::rangeDetail("color.g", v.g, "must be at most 1")});

    if (v.b < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "color",
          x3d::core::rangeDetail("color.b", v.b, "must be at least 0")});
    if (v.b > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "color",
          x3d::core::rangeDetail("color.b", v.b, "must be at most 1")});

    if (v.a < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "color",
          x3d::core::rangeDetail("color.a", v.a, "must be at least 0")});
    if (v.a > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "color",
          x3d::core::rangeDetail("color.a", v.a, "must be at most 1")});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createColorRGBA() {
  return std::make_shared<ColorRGBA>();
}

static void cloneFields(const ColorRGBA &src, ColorRGBA &dst, Remap &remap) {
  dst.shareColor(src);
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneColorRGBA(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ColorRGBA))
    return nullptr;
  auto dst = std::make_shared<ColorRGBA>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ColorRGBA>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
