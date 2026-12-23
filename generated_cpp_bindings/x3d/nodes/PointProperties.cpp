#include "x3d/nodes/PointProperties.hpp"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <stdexcept>

namespace x3d::nodes {
using namespace x3d::core;

PointProperties::PointProperties() noexcept
    : _attenuation{getDefaultAttenuation()},
      _pointSizeMaxValue{getDefaultPointSizeMaxValue()},
      _pointSizeMinValue{getDefaultPointSizeMinValue()},
      _pointSizeScaleFactor{getDefaultPointSizeScaleFactor()} {}

PointProperties::~PointProperties() = default;

std::string PointProperties::getContainerFieldType() { return "xs:NMTOKEN"; }

SFVec3f PointProperties::getDefaultAttenuation() { return SFVec3f{1, 0, 0}; }

SFFloat PointProperties::getDefaultPointSizeMaxValue() { return 1; }

void PointProperties::validatePointSizeMaxValue(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("pointSizeMaxValue must be at least 0");
}

void PointProperties::setPointSizeMaxValue(const SFFloat &value) {
  validatePointSizeMaxValue(value);
  setPointSizeMaxValueUnchecked(value);
}

void PointProperties::setPointSizeMaxValueUnchecked(const SFFloat &value) {
  _pointSizeMaxValue = value;
}

SFFloat PointProperties::getDefaultPointSizeMinValue() { return 1; }

void PointProperties::validatePointSizeMinValue(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("pointSizeMinValue must be at least 0");
}

void PointProperties::setPointSizeMinValue(const SFFloat &value) {
  validatePointSizeMinValue(value);
  setPointSizeMinValueUnchecked(value);
}

void PointProperties::setPointSizeMinValueUnchecked(const SFFloat &value) {
  _pointSizeMinValue = value;
}

SFFloat PointProperties::getDefaultPointSizeScaleFactor() { return 1; }

void PointProperties::validatePointSizeScaleFactor(const SFFloat &value) {
  if (value < 1.0f)
    throw std::out_of_range("pointSizeScaleFactor must be at least 1");
}

void PointProperties::setPointSizeScaleFactor(const SFFloat &value) {
  validatePointSizeScaleFactor(value);
  setPointSizeScaleFactorUnchecked(value);
}

void PointProperties::setPointSizeScaleFactorUnchecked(const SFFloat &value) {
  _pointSizeScaleFactor = value;
}

std::string PointProperties::nodeTypeName() const { return "PointProperties"; }

std::string PointProperties::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion PointProperties::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &PointProperties::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "attenuation", X3DFieldType::SFVec3f, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointProperties>(n).getAttenuation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).setAttenuation(
              std::any_cast<SFVec3f>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).getAttenuation(),
                  &typeid(SFVec3f)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointProperties>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointProperties>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "pointSizeMaxValue", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointProperties>(n).getPointSizeMaxValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).setPointSizeMaxValueUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).getPointSizeMaxValue(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "pointSizeMinValue", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointProperties>(n).getPointSizeMinValue());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).setPointSizeMinValueUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).getPointSizeMinValue(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "pointSizeScaleFactor", X3DFieldType::SFFloat, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointProperties>(n).getPointSizeScaleFactor());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).setPointSizeScaleFactorUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).getPointSizeScaleFactor(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointProperties>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointProperties>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointProperties>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const PointProperties>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const PointProperties>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<PointProperties>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const PointProperties>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void PointProperties::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void PointProperties::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesPointSizeMaxValue(getPointSizeMaxValue(), nodeTypeName(), getDEF(),
                               out);

  checkRangesPointSizeMinValue(getPointSizeMinValue(), nodeTypeName(), getDEF(),
                               out);

  checkRangesPointSizeScaleFactor(getPointSizeScaleFactor(), nodeTypeName(),
                                  getDEF(), out);
}

void PointProperties::checkRangesPointSizeMaxValue(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "pointSizeMaxValue",
                        x3d::core::rangeDetail("pointSizeMaxValue", value,
                                               "must be at least 0")});
}

void PointProperties::checkRangesPointSizeMinValue(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "pointSizeMinValue",
                        x3d::core::rangeDetail("pointSizeMinValue", value,
                                               "must be at least 0")});
}

void PointProperties::checkRangesPointSizeScaleFactor(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "pointSizeScaleFactor",
                        x3d::core::rangeDetail("pointSizeScaleFactor", value,
                                               "must be at least 1")});
}

namespace factory_detail {
std::shared_ptr<X3DNode> createPointProperties() {
  return std::make_shared<PointProperties>();
}

static void cloneFields(const PointProperties &src, PointProperties &dst,
                        Remap &remap) {
  dst.setAttenuation(src.getAttenuation());
  dst.X3DNode::setIS(remap(src.X3DNode::getIS()));
  dst.X3DNode::setMetadata(remap(src.X3DNode::getMetadata()));
  dst.setPointSizeMaxValueUnchecked(src.getPointSizeMaxValue());
  dst.setPointSizeMinValueUnchecked(src.getPointSizeMinValue());
  dst.setPointSizeScaleFactorUnchecked(src.getPointSizeScaleFactor());
  dst.X3DNode::setDEF(src.X3DNode::getDEF());
  dst.X3DNode::setUSE(src.X3DNode::getUSE());
  dst.X3DNode::setClass_(src.X3DNode::getClass_());
  dst.X3DNode::setId(src.X3DNode::getId());
  dst.X3DNode::setStyle(src.X3DNode::getStyle());
}

SFNode clonePointProperties(const X3DNode &src, Remap &remap) {
  if (typeid(src) != typeid(PointProperties))
    return nullptr;
  auto dst = std::make_shared<PointProperties>();
  remap.bind(src, dst);
  cloneFields(nodeCast<const PointProperties>(src), *dst, remap);
  return dst;
}
} // namespace factory_detail

} // namespace x3d::nodes
