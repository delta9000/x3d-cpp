#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFColor;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class X3DBackgroundNode
 * @brief Abstract type from which all backgrounds inherit, also defining a
 * background binding stack.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/environmentalEffects.html#X3DBackgroundNode
 */
class X3DBackgroundNode : public virtual X3DBindableNode {
public:
  X3DBackgroundNode();

  virtual ~X3DBackgroundNode();

  static MFColor getDefaultSkyColor();

  static SFFloat getDefaultTransparency();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "EnvironmentalEffects"; }

  static int componentLevel() { return 1; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFFloat &getGroundAngle() const { return _groundAngle.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setGroundAngle(const MFFloat &value);

  void setGroundAngle(MFFloat &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setGroundAngle() for range validation.
   */

  void setGroundAngleUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareGroundAngle(const X3DBackgroundNode &source) {
    _groundAngle = source._groundAngle;
  }

  /**
   * MFColor; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFColor &getGroundColor() const { return _groundColor.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setGroundColor(const MFColor &value);

  void setGroundColor(MFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setGroundColor() for range validation.
   */

  void setGroundColorUnchecked(const MFColor &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareGroundColor(const X3DBackgroundNode &source) {
    _groundColor = source._groundColor;
  }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFFloat &getSkyAngle() const { return _skyAngle.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setSkyAngle(const MFFloat &value);

  void setSkyAngle(MFFloat &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSkyAngle() for range validation.
   */

  void setSkyAngleUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareSkyAngle(const X3DBackgroundNode &source) {
    _skyAngle = source._skyAngle;
  }

  /**
   * MFColor; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFColor &getSkyColor() const { return _skyColor.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setSkyColor(const MFColor &value);

  void setSkyColor(MFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSkyColor() for range validation.
   */

  void setSkyColorUnchecked(const MFColor &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareSkyColor(const X3DBackgroundNode &source) {
    _skyColor = source._skyColor;
  }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getTransparency() const { return _transparency; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setTransparency(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setTransparency() for range validation.
   */

  void setTransparencyUnchecked(const SFFloat &value);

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
  static void checkRangesGroundAngle(const MFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesGroundColor(const MFColor &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSkyAngle(const MFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSkyColor(const MFColor &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesTransparency(const SFFloat &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out);

private:
  static void validateGroundAngle(const MFFloat &value);

  static void validateGroundColor(const MFColor &value);

  static void validateSkyAngle(const MFFloat &value);

  static void validateSkyColor(const MFColor &value);

  static void validateTransparency(const SFFloat &value);

  SharedField<MFFloat> _groundAngle;

  SharedField<MFColor> _groundColor;

  SharedField<MFFloat> _skyAngle;

  SharedField<MFColor> _skyColor;

  SFFloat _transparency;
};

} // namespace x3d::nodes
