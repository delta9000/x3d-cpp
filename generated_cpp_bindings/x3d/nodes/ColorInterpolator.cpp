#include "x3d/nodes/ColorInterpolator.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

ColorInterpolator::ColorInterpolator() noexcept
    : _keyValue{}, _value_changed{} {}

ColorInterpolator::~ColorInterpolator() = default;

std::string ColorInterpolator::getContainerFieldType() { return "xs:NMTOKEN"; }

void ColorInterpolator::validateKeyValue(const MFColor &value) {
  for (const auto &v : value) {

    if (v.r < 0.0f)
      throw std::out_of_range("keyValue.r must be at least 0");
    if (v.r > 1.0f)
      throw std::out_of_range("keyValue.r must be at most 1");

    if (v.g < 0.0f)
      throw std::out_of_range("keyValue.g must be at least 0");
    if (v.g > 1.0f)
      throw std::out_of_range("keyValue.g must be at most 1");

    if (v.b < 0.0f)
      throw std::out_of_range("keyValue.b must be at least 0");
    if (v.b > 1.0f)
      throw std::out_of_range("keyValue.b must be at most 1");
  }
}

void ColorInterpolator::setKeyValue(const MFColor &value) {
  validateKeyValue(value);
  setKeyValueUnchecked(value);
}

void ColorInterpolator::setKeyValueUnchecked(const MFColor &value) {
  _keyValue = value;
}

void ColorInterpolator::setKeyValue(MFColor &&value) {
  validateKeyValue(value);
  _keyValue = std::move(value);
}

std::string ColorInterpolator::nodeTypeName() const {
  return "ColorInterpolator";
}

std::string ColorInterpolator::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion ColorInterpolator::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &ColorInterpolator::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorInterpolator>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorInterpolator>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"key", X3DFieldType::MFFloat, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const ColorInterpolator>(n)
                                        .X3DInterpolatorNode::getKey());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<ColorInterpolator>(n).X3DInterpolatorNode::setKey(
                        std::any_cast<MFFloat>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const ColorInterpolator>(n)
                                 .X3DInterpolatorNode::getKey(),
                            &typeid(MFFloat)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "keyValue", X3DFieldType::MFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const ColorInterpolator>(n).getKeyValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).setKeyValueUnchecked(
              std::any_cast<MFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorInterpolator>(n).getKeyValue(),
                  &typeid(MFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorInterpolator>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorInterpolator>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "set_fraction", X3DFieldType::SFFloat, AccessType::InputOnly, "",

        nullptr,

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).X3DInterpolatorNode::onSet_fraction(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        nullptr,

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "value_changed", X3DFieldType::SFColor, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorInterpolator>(n).getValue_changed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).emitValue_changed(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorInterpolator>(n).getValue_changed(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorInterpolator>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorInterpolator>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorInterpolator>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorInterpolator>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorInterpolator>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorInterpolator>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorInterpolator>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorInterpolator>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const ColorInterpolator>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<ColorInterpolator>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const ColorInterpolator>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void ColorInterpolator::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void ColorInterpolator::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesKeyValue(getKeyValue(), nodeTypeName(), getDEF(), out);
}

void ColorInterpolator::checkRangesKeyValue(const MFColor &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out) {
  for (const auto &v : value) {

    if (v.r < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "keyValue",
          x3d::core::rangeDetail("keyValue.r", v.r, "must be at least 0")});
    if (v.r > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "keyValue",
          x3d::core::rangeDetail("keyValue.r", v.r, "must be at most 1")});

    if (v.g < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "keyValue",
          x3d::core::rangeDetail("keyValue.g", v.g, "must be at least 0")});
    if (v.g > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "keyValue",
          x3d::core::rangeDetail("keyValue.g", v.g, "must be at most 1")});

    if (v.b < 0.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "keyValue",
          x3d::core::rangeDetail("keyValue.b", v.b, "must be at least 0")});
    if (v.b > 1.0f)
      out.push_back(RangeDiagnostic{
          nodeType, defName, "keyValue",
          x3d::core::rangeDetail("keyValue.b", v.b, "must be at most 1")});
  }
}

namespace factory_detail {
std::shared_ptr<X3DNode> createColorInterpolator() {
  return std::make_shared<ColorInterpolator>();
}

static void cloneFields(const ColorInterpolator &src, ColorInterpolator &dst,
                        Remap &remap) {
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DInterpolatorNode::shareKey(src);
  dst.shareKeyValue(src);
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.emitValue_changed(src.getValue_changed());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneColorInterpolator(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(ColorInterpolator))
    return nullptr;
  auto dst = std::make_shared<ColorInterpolator>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const ColorInterpolator>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
