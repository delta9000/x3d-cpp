#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DFontStyleNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::FontStyleChoices;
using x3d::core::JustifyChoices;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFString;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class ScreenFontStyle
 * @brief ScreenFontStyle is an X3DFontStyleNode defines the size, family,
 * justification, and other styles used within a screen layout.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/layout.html#ScreenFontStyle
 */
class ScreenFontStyle : public virtual X3DFontStyleNode {
public:
  ScreenFontStyle();

  ~ScreenFontStyle();

  static MFString getDefaultFamily();

  static SFBool getDefaultHorizontal();

  static std::vector<JustifyChoices> getDefaultJustify();

  static SFBool getDefaultLeftToRight();

  static SFFloat getDefaultPointSize();

  static SFFloat getDefaultSpacing();

  static FontStyleChoices getDefaultStyle();

  static SFBool getDefaultTopToBottom();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "fontStyle"; }

  static std::string componentName() { return "Layout"; }

  static int componentLevel() { return 2; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Array of quoted font family names in preference order, browsers
   * use the first supported family.
   */
  const MFString &getFamily() const { return _family.get(); }

  /**
   * Access: inputOutput.
   * @details Array of quoted font family names in preference order, browsers
   * use the first supported family.
   */
  void setFamily(const MFString &value);

  void setFamily(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareFamily(const ScreenFontStyle &source) { _family = source._family; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether text direction is horizontal (true) or vertical (false).
   */
  const SFBool &getHorizontal() const { return _horizontal; }

  /**
   * Access: inputOutput.
   * @details Whether text direction is horizontal (true) or vertical (false).
   */
  void setHorizontal(const SFBool &value) { _horizontal = value; }

  /**
   * std::vector<JustifyChoices>; access: inputOutput. Borrows the stored value.
   * @details The justify field determines horizontal and vertical alignment of
   * text layout, relative to the origin of the object coordinate system.
   */
  const std::vector<JustifyChoices> &getJustify() const { return _justify; }

  /**
   * Access: inputOutput.
   * @details The justify field determines horizontal and vertical alignment of
   * text layout, relative to the origin of the object coordinate system.
   */
  void setJustify(const std::vector<JustifyChoices> &value);

  void setJustify(std::vector<JustifyChoices> &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Language codes consist of a primary code and a (possibly empty)
   * series of subcodes.
   */
  const SFString &getLanguage() const { return _language; }

  /**
   * Access: inputOutput.
   * @details Language codes consist of a primary code and a (possibly empty)
   * series of subcodes.
   */
  void setLanguage(const SFString &value);

  void setLanguage(SFString &&value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether text direction is left-to-right (true) or right-to-left
   * (false).
   */
  const SFBool &getLeftToRight() const { return _leftToRight; }

  /**
   * Access: inputOutput.
   * @details Whether text direction is left-to-right (true) or right-to-left
   * (false).
   */
  void setLeftToRight(const SFBool &value) { _leftToRight = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details pointSize field specifies the size of text in points.
   */
  const SFFloat &getPointSize() const { return _pointSize; }

  /**
   * Access: inputOutput.
   * @details pointSize field specifies the size of text in points.
   */
  void setPointSize(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setPointSize() for range validation.
   */

  void setPointSizeUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Adjustment factor for line spacing between adjacent lines of text.
   */
  const SFFloat &getSpacing() const { return _spacing; }

  /**
   * Access: inputOutput.
   * @details Adjustment factor for line spacing between adjacent lines of text.
   */
  void setSpacing(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSpacing() for range validation.
   */

  void setSpacingUnchecked(const SFFloat &value);

  /**
   * FontStyleChoices; access: inputOutput. Borrows the stored value.
   * @details Pick one of four values for text style
   * (PLAIN|BOLD|ITALIC|BOLDITALIC).
   */
  const FontStyleChoices &getStyle() const { return _style; }

  /**
   * Access: inputOutput.
   * @details Pick one of four values for text style
   * (PLAIN|BOLD|ITALIC|BOLDITALIC).
   */
  void setStyle(const FontStyleChoices &value) { _style = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether text direction is top-to-bottom (true) or bottom-to-top
   * (false).
   */
  const SFBool &getTopToBottom() const { return _topToBottom; }

  /**
   * Access: inputOutput.
   * @details Whether text direction is top-to-bottom (true) or bottom-to-top
   * (false).
   */
  void setTopToBottom(const SFBool &value) { _topToBottom = value; }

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
  static void checkRangesPointSize(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSpacing(const SFFloat &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out);

private:
  static void validatePointSize(const SFFloat &value);

  static void validateSpacing(const SFFloat &value);

  SharedField<MFString> _family;

  SFBool _horizontal;

  std::vector<JustifyChoices> _justify;

  SFString _language;

  SFBool _leftToRight;

  SFFloat _pointSize;

  SFFloat _spacing;

  FontStyleChoices _style{FontStyleChoices::PLAIN};

  SFBool _topToBottom;
};

} // namespace x3d::nodes
