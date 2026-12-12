#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DAppearanceChildNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFColor;
using x3d::core::SFInt32;
using x3d::core::X3DVersion;

/**
 * @class FillProperties
 * @brief FillProperties indicates whether appearance is filled or hatched for
 * associated geometry inside the same Shape.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shape.html#FillProperties
 */
class FillProperties : public virtual X3DAppearanceChildNode {
public:
  FillProperties() noexcept;

  ~FillProperties();

  static SFBool getDefaultFilled();

  static SFColor getDefaultHatchColor();

  static SFBool getDefaultHatched();

  static SFInt32 getDefaultHatchStyle();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "fillProperties"; }

  static std::string componentName() { return "Shape"; }

  static int componentLevel() { return 3; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether or not associated geometry is filled.
   */
  const SFBool &getFilled() const { return _filled; }

  /**
   * Access: inputOutput.
   * @details Whether or not associated geometry is filled.
   */
  void setFilled(const SFBool &value) { _filled = value; }

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details Color of the hatch pattern.
   */
  const SFColor &getHatchColor() const { return _hatchColor; }

  /**
   * Access: inputOutput.
   * @details Color of the hatch pattern.
   */
  void setHatchColor(const SFColor &value);

  void setHatchColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setHatchColor() for range validation.
   */

  void setHatchColorUnchecked(const SFColor &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether or not associated geometry is hatched.
   */
  const SFBool &getHatched() const { return _hatched; }

  /**
   * Access: inputOutput.
   * @details Whether or not associated geometry is hatched.
   */
  void setHatched(const SFBool &value) { _hatched = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details hatchStyle selects a hatch pattern from ISO/IEC 9973 International
   * Register of Graphical Items.
   */
  const SFInt32 &getHatchStyle() const { return _hatchStyle; }

  /**
   * Access: inputOutput.
   * @details hatchStyle selects a hatch pattern from ISO/IEC 9973 International
   * Register of Graphical Items.
   */
  void setHatchStyle(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setHatchStyle() for range validation.
   */

  void setHatchStyleUnchecked(const SFInt32 &value);

  std::string nodeTypeName() const override;

  /**
   * Parent field used when an X3D-XML element omits containerField.
   */
  std::string defaultContainerField() const override;

  /**
   * Earliest X3D version that defines this node type (ADR-0077).
   */
  X3DVersion introducedIn() const override;

  /**
   * Own and inherited fields; the table lives for the lifetime of the program.
   */
  const FieldTable &fields() const override;

  void accept(NodeVisitor &visitor) const override;

  void validateRanges(std::vector<RangeDiagnostic> &out) const override;

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesHatchColor(const SFColor &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesHatchStyle(const SFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

private:
  static void validateHatchColor(const SFColor &value);

  static void validateHatchStyle(const SFInt32 &value);

  SFBool _filled;

  SFColor _hatchColor;

  SFBool _hatched;

  SFInt32 _hatchStyle;
};

} // namespace x3d::nodes
