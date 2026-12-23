#include "x3d/nodes/X3DParticleEmitterNode.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>

namespace x3d::nodes {
using namespace x3d::core;

X3DParticleEmitterNode::X3DParticleEmitterNode() noexcept
    : _mass{getDefaultMass()}, _on{getDefaultOn()}, _speed{getDefaultSpeed()},
      _surfaceArea{getDefaultSurfaceArea()}, _variation{getDefaultVariation()} {
}

X3DParticleEmitterNode::~X3DParticleEmitterNode() = default;

SFFloat X3DParticleEmitterNode::getDefaultMass() { return 0; }

void X3DParticleEmitterNode::validateMass(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("mass must be at least 0");
}

void X3DParticleEmitterNode::setMass(const SFFloat &value) {
  validateMass(value);
  setMassUnchecked(value);
}

void X3DParticleEmitterNode::setMassUnchecked(const SFFloat &value) {
  _mass = value;
}

SFBool X3DParticleEmitterNode::getDefaultOn() { return true; }

SFFloat X3DParticleEmitterNode::getDefaultSpeed() { return 0; }

void X3DParticleEmitterNode::validateSpeed(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("speed must be at least 0");
}

void X3DParticleEmitterNode::setSpeed(const SFFloat &value) {
  validateSpeed(value);
  setSpeedUnchecked(value);
}

void X3DParticleEmitterNode::setSpeedUnchecked(const SFFloat &value) {
  _speed = value;
}

SFFloat X3DParticleEmitterNode::getDefaultSurfaceArea() { return 0; }

void X3DParticleEmitterNode::validateSurfaceArea(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("surfaceArea must be at least 0");
}

void X3DParticleEmitterNode::setSurfaceArea(const SFFloat &value) {
  validateSurfaceArea(value);
  setSurfaceAreaUnchecked(value);
}

void X3DParticleEmitterNode::setSurfaceAreaUnchecked(const SFFloat &value) {
  _surfaceArea = value;
}

SFFloat X3DParticleEmitterNode::getDefaultVariation() { return 0.25f; }

void X3DParticleEmitterNode::validateVariation(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("variation must be at least 0");
}

void X3DParticleEmitterNode::setVariation(const SFFloat &value) {
  validateVariation(value);
  setVariationUnchecked(value);
}

void X3DParticleEmitterNode::setVariationUnchecked(const SFFloat &value) {
  _variation = value;
}

std::string X3DParticleEmitterNode::nodeTypeName() const {
  return "X3DParticleEmitterNode";
}

std::string X3DParticleEmitterNode::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion X3DParticleEmitterNode::introducedIn() const {
  return X3DVersion{3, 2};
}

const FieldTable &X3DParticleEmitterNode::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "mass", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DParticleEmitterNode>(n).getMass());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).setMassUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DParticleEmitterNode>(n).getMass(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getMetadata(),
              &typeid(SFNode)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "on", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DParticleEmitterNode>(n).getOn());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).setOn(std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DParticleEmitterNode>(n).getOn(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "speed", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(nodeCast<const X3DParticleEmitterNode>(n).getSpeed());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).setSpeedUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DParticleEmitterNode>(n).getSpeed(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "surfaceArea", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DParticleEmitterNode>(n).getSurfaceArea());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).setSurfaceAreaUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DParticleEmitterNode>(n).getSurfaceArea(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "variation", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DParticleEmitterNode>(n).getVariation());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).setVariationUnchecked(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DParticleEmitterNode>(n).getVariation(),
                  &typeid(SFFloat)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getClass_(),
              &typeid(SFString)};
        },

        X3DVersion{3, 2}});

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          nodeCast<X3DParticleEmitterNode>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {
              &nodeCast<const X3DParticleEmitterNode>(n).X3DNode::getStyle(),
              &typeid(SFString)};
        },

        X3DVersion{4, 0}});

    return t;
  }();
  return table;
}

void X3DParticleEmitterNode::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void X3DParticleEmitterNode::validateRanges(
    std::vector<RangeDiagnostic> &out) const {

  checkRangesMass(getMass(), nodeTypeName(), getDEF(), out);

  checkRangesSpeed(getSpeed(), nodeTypeName(), getDEF(), out);

  checkRangesSurfaceArea(getSurfaceArea(), nodeTypeName(), getDEF(), out);

  checkRangesVariation(getVariation(), nodeTypeName(), getDEF(), out);
}

void X3DParticleEmitterNode::checkRangesMass(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "mass",
        x3d::core::rangeDetail("mass", value, "must be at least 0")});
}

void X3DParticleEmitterNode::checkRangesSpeed(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "speed",
        x3d::core::rangeDetail("speed", value, "must be at least 0")});
}

void X3DParticleEmitterNode::checkRangesSurfaceArea(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "surfaceArea",
        x3d::core::rangeDetail("surfaceArea", value, "must be at least 0")});
}

void X3DParticleEmitterNode::checkRangesVariation(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(RangeDiagnostic{
        nodeType, defName, "variation",
        x3d::core::rangeDetail("variation", value, "must be at least 0")});
}

} // namespace x3d::nodes
