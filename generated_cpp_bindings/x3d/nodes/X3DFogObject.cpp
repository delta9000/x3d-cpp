#include "x3d/nodes/X3DFogObject.hpp"

#include "x3d/core/X3DReflection.hpp"
#include <stdexcept>
#include <utility>

namespace x3d::nodes {
using namespace x3d::core;

X3DFogObject::X3DFogObject() noexcept
    : _color{getDefaultColor()}, _visibilityRange{getDefaultVisibilityRange()} {
}

X3DFogObject::~X3DFogObject() = default;

SFColor X3DFogObject::getDefaultColor() { return SFColor{1, 1, 1}; }

void X3DFogObject::validateColor(const SFColor &value) {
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

void X3DFogObject::setColor(const SFColor &value) {
  validateColor(value);
  setColorUnchecked(value);
}

void X3DFogObject::setColorUnchecked(const SFColor &value) { _color = value; }

void X3DFogObject::setColor(SFColor &&value) {
  validateColor(value);
  _color = std::move(value);
}

FogTypeChoices X3DFogObject::getDefaultFogType() {
  return FogTypeChoices::LINEAR;
}

SFFloat X3DFogObject::getDefaultVisibilityRange() { return 0; }

void X3DFogObject::validateVisibilityRange(const SFFloat &value) {
  if (value < 0.0f)
    throw std::out_of_range("visibilityRange must be at least 0");
}

void X3DFogObject::setVisibilityRange(const SFFloat &value) {
  validateVisibilityRange(value);
  setVisibilityRangeUnchecked(value);
}

void X3DFogObject::setVisibilityRangeUnchecked(const SFFloat &value) {
  _visibilityRange = value;
}

void X3DFogObject::checkRangesColor(const SFColor &value,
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

void X3DFogObject::checkRangesVisibilityRange(
    const SFFloat &value, const std::string &nodeType,
    const std::string &defName, std::vector<RangeDiagnostic> &out) {
  if (value < 0.0f)
    out.push_back(
        RangeDiagnostic{nodeType, defName, "visibilityRange",
                        x3d::core::rangeDetail("visibilityRange", value,
                                               "must be at least 0")});
}

} // namespace x3d::nodes
