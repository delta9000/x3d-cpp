#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFColor;
using x3d::core::SFFloat;
using x3d::core::X3DVersion;

/**
 * @class X3DLightNode
 * @brief Light nodes provide illumination for rendering geometry in the scene.
 * Implementing nodes must include a global field with type SFBool and
 * accessType inputOutput.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/lighting.html#X3DLightNode
 */
class X3DLightNode : public virtual X3DChildNode {
public:
  X3DLightNode() noexcept;

  virtual ~X3DLightNode();

  static SFFloat getDefaultAmbientIntensity();

  static SFColor getDefaultColor();

  static SFFloat getDefaultIntensity();

  static SFBool getDefaultOn();

  static SFFloat getDefaultShadowIntensity();

  static SFBool getDefaultShadows();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Lighting"; }

  static int componentLevel() { return 1; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getAmbientIntensity() const { return _ambientIntensity; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setAmbientIntensity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAmbientIntensity() for range validation.
   */

  void setAmbientIntensityUnchecked(const SFFloat &value);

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
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getIntensity() const { return _intensity; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setIntensity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setIntensity() for range validation.
   */

  void setIntensityUnchecked(const SFFloat &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getOn() const { return _on; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setOn(const SFBool &value) { _on = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getShadowIntensity() const { return _shadowIntensity; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setShadowIntensity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setShadowIntensity() for range validation.
   */

  void setShadowIntensityUnchecked(const SFFloat &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getShadows() const { return _shadows; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setShadows(const SFBool &value) { _shadows = value; }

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
  static void checkRangesAmbientIntensity(const SFFloat &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out);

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
  static void checkRangesIntensity(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesShadowIntensity(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out);

private:
  static void validateAmbientIntensity(const SFFloat &value);

  static void validateColor(const SFColor &value);

  static void validateIntensity(const SFFloat &value);

  static void validateShadowIntensity(const SFFloat &value);

  SFFloat _ambientIntensity;

  SFColor _color;

  SFFloat _intensity;

  SFBool _on;

  SFFloat _shadowIntensity;

  SFBool _shadows;
};

} // namespace x3d::nodes
