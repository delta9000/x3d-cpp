#include "x3d/nodes/FillProperties.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

FillProperties::FillProperties() noexcept
    : _filled{getDefaultFilled()}, _hatchColor{getDefaultHatchColor()},
      _hatched{getDefaultHatched()}, _hatchStyle{getDefaultHatchStyle()} {}

FillProperties::~FillProperties() = default;

std::string FillProperties::getContainerFieldType() { return "xs:NMTOKEN"; }

SFBool FillProperties::getDefaultFilled() { return true; }

SFColor FillProperties::getDefaultHatchColor() { return SFColor{1, 1, 1}; }

void FillProperties::validateHatchColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("hatchColor.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("hatchColor.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("hatchColor.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("hatchColor.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("hatchColor.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("hatchColor.b must be at most 1");
}

void FillProperties::setHatchColor(const SFColor &value) {
  validateHatchColor(value);
  setHatchColorUnchecked(value);
}

void FillProperties::setHatchColorUnchecked(const SFColor &value) {
  _hatchColor = value;
}

void FillProperties::setHatchColor(SFColor &&value) {
  validateHatchColor(value);
  _hatchColor = std::move(value);
}

SFBool FillProperties::getDefaultHatched() { return true; }

SFInt32 FillProperties::getDefaultHatchStyle() { return 1; }

void FillProperties::validateHatchStyle(const SFInt32 &value) {
  if (value < 0)
    throw std::out_of_range("hatchStyle must be at least 0");
}

void FillProperties::setHatchStyle(const SFInt32 &value) {
  validateHatchStyle(value);
  setHatchStyleUnchecked(value);
}

void FillProperties::setHatchStyleUnchecked(const SFInt32 &value) {
  _hatchStyle = value;
}

std::string FillProperties::nodeTypeName() const { return "FillProperties"; }

std::string FillProperties::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion FillProperties::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &FillProperties::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "filled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FillProperties>(n).getFilled());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).setFilled(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).getFilled(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "hatchColor", X3DFieldType::SFColor, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FillProperties>(n).getHatchColor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).setHatchColorUnchecked(
              std::any_cast<SFColor>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).getHatchColor(),
                  &typeid(SFColor)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "hatched", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FillProperties>(n).getHatched());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).setHatched(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).getHatched(),
                  &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "hatchStyle", X3DFieldType::SFInt32, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FillProperties>(n).getHatchStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).setHatchStyleUnchecked(
              std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).getHatchStyle(),
                  &typeid(SFInt32)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FillProperties>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FillProperties>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FillProperties>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FillProperties>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FillProperties>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const FillProperties>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const FillProperties>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<FillProperties>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const FillProperties>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void FillProperties::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void FillProperties::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesHatchColor(getHatchColor(), nodeTypeName(), getDEF(), out);

  checkRangesHatchStyle(getHatchStyle(), nodeTypeName(), getDEF(), out);
}

void FillProperties::checkRangesHatchColor(const SFColor &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "hatchColor",
        x3d::core::rangeDetail("hatchColor.r", value.r, "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "hatchColor",
        x3d::core::rangeDetail("hatchColor.r", value.r, "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "hatchColor",
        x3d::core::rangeDetail("hatchColor.g", value.g, "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "hatchColor",
        x3d::core::rangeDetail("hatchColor.g", value.g, "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "hatchColor",
        x3d::core::rangeDetail("hatchColor.b", value.b, "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "hatchColor",
        x3d::core::rangeDetail("hatchColor.b", value.b, "must be at most 1")});
}

void FillProperties::checkRangesHatchStyle(const SFInt32 &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out) {
  if (value < 0)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "hatchStyle",
        x3d::core::rangeDetail("hatchStyle", value, "must be at least 0")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createFillProperties() {
  return std::make_shared<FillProperties>();
}

static void cloneFields(const FillProperties &src, FillProperties &dst,
                        Remap &remap) {
  dst.setFilled(src.getFilled());
  dst.setHatchColorUnchecked(src.getHatchColor());
  dst.setHatched(src.getHatched());
  dst.setHatchStyleUnchecked(src.getHatchStyle());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode cloneFillProperties(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(FillProperties))
    return nullptr;
  auto dst = std::make_shared<FillProperties>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const FillProperties>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
