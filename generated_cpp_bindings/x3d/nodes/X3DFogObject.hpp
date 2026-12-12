#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FogTypeChoices;
using x3d::core::RangeDiagnostic;
using x3d::core::SFColor;
using x3d::core::SFFloat;

/**
 * @class X3DFogObject
 * @brief Abstract type describing a node that influences the lighting equation
 * through the use of fog semantics.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/environmentalEffects.html#X3DFogOjbect
 */
class X3DFogObject {
public:
  X3DFogObject() noexcept;

  virtual ~X3DFogObject();

  static SFColor getDefaultColor();

  static FogTypeChoices getDefaultFogType();

  static SFFloat getDefaultVisibilityRange();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "EnvironmentalEffects"; }

  static int componentLevel() { return 2; }

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFColor &getColor() const { return _color; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setColor(const SFColor &value);

  void setColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setColor() for range validation.
   */

  void setColorUnchecked(const SFColor &value);

  /**
   * FogTypeChoices; access: inputOutput. Borrows the stored value.
   * @details
   */
  const FogTypeChoices &getFogType() const { return _fogType; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setFogType(const FogTypeChoices &value) { _fogType = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getVisibilityRange() const { return _visibilityRange; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setVisibilityRange(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setVisibilityRange() for range validation.
   */

  void setVisibilityRangeUnchecked(const SFFloat &value);

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesColor(const SFColor &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesVisibilityRange(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out);

private:
  static void validateColor(const SFColor &value);

  static void validateVisibilityRange(const SFFloat &value);

  SFColor _color;

  FogTypeChoices _fogType{FogTypeChoices::LINEAR};

  SFFloat _visibilityRange;
};

} // namespace x3d::nodes
