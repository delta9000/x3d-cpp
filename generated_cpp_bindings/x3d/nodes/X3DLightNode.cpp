#include "x3d/nodes/X3DLightNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DLightNode::X3DLightNode() noexcept
    : _ambientIntensity{getDefaultAmbientIntensity()},
      _color{getDefaultColor()}, _intensity{getDefaultIntensity()},
      _on{getDefaultOn()}, _shadowIntensity{getDefaultShadowIntensity()},
      _shadows{getDefaultShadows()} {}

X3DLightNode::~X3DLightNode() = default;

SFFloat X3DLightNode::getDefaultAmbientIntensity() { return 0; }

void X3DLightNode::validateAmbientIntensity(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("ambientIntensity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("ambientIntensity must be at most 1");
}

void X3DLightNode::setAmbientIntensity(const SFFloat &value) {
  validateAmbientIntensity(value);
  setAmbientIntensityUnchecked(value);
}

void X3DLightNode::setAmbientIntensityUnchecked(const SFFloat &value) {
  _ambientIntensity = value;
}

SFColor X3DLightNode::getDefaultColor() { return SFColor{1, 1, 1}; }

void X3DLightNode::validateColor(const SFColor &value) {
  if (value.r < 0.0f)
    throw std::out_of_range("color.r must be at least 0");
  if (value.r > 1.0f)
    throw std::out_of_range("color.r must be at most 1");

  if (value.g < 0.0f)
    throw std::out_of_range("color.g must be at least 0");
  if (value.g > 1.0f)
    throw std::out_of_range("color.g must be at most 1");

  if (value.b < 0.0f)
    throw std::out_of_range("color.b must be at least 0");
  if (value.b > 1.0f)
    throw std::out_of_range("color.b must be at most 1");
}

void X3DLightNode::setColor(const SFColor &value) {
  validateColor(value);
  setColorUnchecked(value);
}

void X3DLightNode::setColorUnchecked(const SFColor &value) { _color = value; }

void X3DLightNode::setColor(SFColor &&value) {
  validateColor(value);
  _color = std::move(value);
}

SFFloat X3DLightNode::getDefaultIntensity() { return 1; }

void X3DLightNode::validateIntensity(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("intensity must be at least 0");
}

void X3DLightNode::setIntensity(const SFFloat &value) {
  validateIntensity(value);
  setIntensityUnchecked(value);
}

void X3DLightNode::setIntensityUnchecked(const SFFloat &value) {
  _intensity = value;
}

SFBool X3DLightNode::getDefaultOn() { return true; }

SFFloat X3DLightNode::getDefaultShadowIntensity() { return 1; }

void X3DLightNode::validateShadowIntensity(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("shadowIntensity must be at least 0");
  if (value > 1.0f)
    throw std::out_of_range("shadowIntensity must be at most 1");
}

void X3DLightNode::setShadowIntensity(const SFFloat &value) {
  validateShadowIntensity(value);
  setShadowIntensityUnchecked(value);
}

void X3DLightNode::setShadowIntensityUnchecked(const SFFloat &value) {
  _shadowIntensity = value;
}

SFBool X3DLightNode::getDefaultShadows() { return false; }

std::string X3DLightNode::nodeTypeName() const { return "X3DLightNode"; }

std::string X3DLightNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DLightNode::introducedIn() const { return X3DVersion{3, 0}; }

const FieldTable &X3DLightNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "ambientIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DLightNode>(n).getAmbientIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).setAmbientIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).getAmbientIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(
        FieldInfo{"color", X3DFieldType::SFColor, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(nodeCast<const X3DLightNode>(n).getColor());
                  },

                  [](X3DNode &n, const std::any &v) {
                    nodeCast<X3DLightNode>(n).setColorUnchecked(
                        std::any_cast<SFColor>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&nodeCast<const X3DLightNode>(n).getColor(),
                            &typeid(SFColor)};
                  },

                  X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "intensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).getIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).setIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).getIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).X3DNode::setIS(std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DLightNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "on", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).getOn());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).setOn(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).getOn(), &typeid(SFBool)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "shadowIntensity", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).getShadowIntensity());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).setShadowIntensityUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).getShadowIntensity(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "shadows", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).getShadows());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).setShadows(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).getShadows(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).X3DNode::setDEF(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).X3DNode::setUSE(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 0}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).X3DNode::setId(std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DLightNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DLightNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DLightNode>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DLightNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DLightNode::validateRanges(std::vector<RangeDiagnostic> &out) const {

  checkRangesAmbientIntensity(getAmbientIntensity(), nodeTypeName(), getDEF(),
                              out);

  checkRangesColor(getColor(), nodeTypeName(), getDEF(), out);

  checkRangesIntensity(getIntensity(), nodeTypeName(), getDEF(), out);

  checkRangesShadowIntensity(getShadowIntensity(), nodeTypeName(), getDEF(),
                             out);
}

void X3DLightNode::checkRangesAmbientIntensity(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "ambientIntensity",
                        x3d::core::rangeDetail("ambientIntensity", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "ambientIntensity",
                        x3d::core::rangeDetail("ambientIntensity", value,
                                               "must be at most 1")});
}

void X3DLightNode::checkRangesColor(const SFColor &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out) {
  if (value.r < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.r", value.r, "must be at least 0")});
  if (value.r > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.r", value.r, "must be at most 1")});

  if (value.g < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.g", value.g, "must be at least 0")});
  if (value.g > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.g", value.g, "must be at most 1")});

  if (value.b < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.b", value.b, "must be at least 0")});
  if (value.b > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "color",
        x3d::core::rangeDetail("color.b", value.b, "must be at most 1")});
}

void X3DLightNode::checkRangesIntensity(const SFFloat &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "intensity",
        x3d::core::rangeDetail("intensity", value, "must be at least 0")});
}

void X3DLightNode::checkRangesShadowIntensity(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "shadowIntensity",
                        x3d::core::rangeDetail("shadowIntensity", value,
                                               "must be at least 0")});
  if (value > 1.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "shadowIntensity",
        x3d::core::rangeDetail("shadowIntensity", value, "must be at most 1")});
}

} // namespace x3d::nodes
