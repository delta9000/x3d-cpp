#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::MFString;
using x3d::core::MFVec2f;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SFVec2f;
using x3d::core::SFVec3f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Text
 * @brief Text is a 2D (flat) geometry node that can contain multiple lines of
 * string values.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/text.html#Text
 */
class Text : public virtual X3DGeometryNode {
public:
  Text() noexcept;

  ~Text();

  static SFNode getDefaultFontStyle();

  static SFFloat getDefaultMaxExtent();

  static SFBool getDefaultSolid();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Text"; }

  static int componentLevel() { return 1; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The fontStyle field can contain a FontStyle or ScreenFontStyle
   * node defining size, family, and style for presented text.
   */
  const SFNode &getFontStyle() const { return _fontStyle; }

  /**
   * @details Permitted X3D node types: "X3DFontStyleNode"
   */
  static const std::vector<std::string> &acceptableFontStyleNodeTypes();

  /**
   * Access: inputOutput.
   * @details The fontStyle field can contain a FontStyle or ScreenFontStyle
   * node defining size, family, and style for presented text.
   */
  void setFontStyle(const SFNode &value);

  void setFontStyle(SFNode &&value);

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details Array of length values for each text string in the local
   * coordinate system.
   */
  const MFFloat &getLength() const { return _length.get(); }

  /**
   * Access: inputOutput.
   * @details Array of length values for each text string in the local
   * coordinate system.
   */
  void setLength(const MFFloat &value);

  void setLength(MFFloat &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setLength() for range validation.
   */

  void setLengthUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareLength(const Text &source) { _length = source._length; }

  /**
   * MFVec2f; access: outputOnly. Borrows the stored value.
   * @details Array of 2D bounding box values for each line of text in the local
   * coordinate system.
   */
  const MFVec2f &getLineBounds() const { return _lineBounds.get(); }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Array of 2D bounding box values for each line of text in the local
   * coordinate system.
   */
  void emitLineBounds(const MFVec2f &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareLineBounds(const Text &source) { _lineBounds = source._lineBounds; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Limits/compresses all text strings if max string length is longer
   * than maxExtent, as measured in local coordinate system.
   */
  const SFFloat &getMaxExtent() const { return _maxExtent; }

  /**
   * Access: inputOutput.
   * @details Limits/compresses all text strings if max string length is longer
   * than maxExtent, as measured in local coordinate system.
   */
  void setMaxExtent(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMaxExtent() for range validation.
   */

  void setMaxExtentUnchecked(const SFFloat &value);

  /**
   * SFVec3f; access: outputOnly. Borrows the stored value.
   * @details origin of the text local coordinate system, in units of the
   * coordinate system in which the Text node is embedded.
   */
  const SFVec3f &getOrigin() const { return _origin; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details origin of the text local coordinate system, in units of the
   * coordinate system in which the Text node is embedded.
   */
  void emitOrigin(const SFVec3f &value) { _origin = value; }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details Setting solid true means draw only one side of polygons (backface
   * culling on), setting solid false means draw both sides of polygons
   * (backface culling off).
   */
  const SFBool &getSolid() const { return _solid; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSolidUnchecked(const SFBool &value) { _solid = value; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Single or multiple string values to present as Text.
   */
  const MFString &getString() const { return _string.get(); }

  /**
   * Access: inputOutput.
   * @details Single or multiple string values to present as Text.
   */
  void setString(const MFString &value);

  void setString(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareString(const Text &source) { _string = source._string; }

  /**
   * SFVec2f; access: outputOnly. Borrows the stored value.
   * @details 2D bounding box value for all lines of text in the local
   * coordinate system.
   */
  const SFVec2f &getTextBounds() const { return _textBounds; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details 2D bounding box value for all lines of text in the local
   * coordinate system.
   */
  void emitTextBounds(const SFVec2f &value) { _textBounds = value; }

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
  static void checkRangesLength(const MFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMaxExtent(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

private:
  static void validateLength(const MFFloat &value);

  static void validateMaxExtent(const SFFloat &value);

  SFNode _fontStyle;

  SharedField<MFFloat> _length;

  SharedField<MFVec2f> _lineBounds;

  SFFloat _maxExtent;

  SFVec3f _origin;

  SFBool _solid;

  SharedField<MFString> _string;

  SFVec2f _textBounds;
};

} // namespace x3d::nodes
