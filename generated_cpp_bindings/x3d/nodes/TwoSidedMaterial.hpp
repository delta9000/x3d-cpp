#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DMaterialNode.hpp"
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
 * @class TwoSidedMaterial
 * @brief TwoSidedMaterial specifies surface rendering properties for associated
 * geometry, for outer (front) and inner (back) sides of polygons.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shape.html#TwoSidedMaterial
 */
class TwoSidedMaterial : public virtual X3DMaterialNode {
public:
  TwoSidedMaterial() noexcept;

  ~TwoSidedMaterial();

  static SFFloat getDefaultAmbientIntensity();

  static SFFloat getDefaultBackAmbientIntensity();

  static SFColor getDefaultBackDiffuseColor();

  static SFColor getDefaultBackEmissiveColor();

  static SFFloat getDefaultBackShininess();

  static SFColor getDefaultBackSpecularColor();

  static SFFloat getDefaultBackTransparency();

  static SFColor getDefaultDiffuseColor();

  static SFColor getDefaultEmissiveColor();

  static SFBool getDefaultSeparateBackColor();

  static SFFloat getDefaultShininess();

  static SFColor getDefaultSpecularColor();

  static SFFloat getDefaultTransparency();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "material"; }

  static std::string componentName() { return "Shape"; }

  static int componentLevel() { return 3; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details how much ambient omnidirectional light is reflected from all light
   * sources.
   */
  const SFFloat &getAmbientIntensity() const { return _ambientIntensity; }

  /**
   * Access: inputOutput.
   * @details how much ambient omnidirectional light is reflected from all light
   * sources.
   */
  void setAmbientIntensity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAmbientIntensity() for range validation.
   */

  void setAmbientIntensityUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details how much ambient omnidirectional light is reflected from all light
   * sources.
   */
  const SFFloat &getBackAmbientIntensity() const {
    return _backAmbientIntensity;
  }

  /**
   * Access: inputOutput.
   * @details how much ambient omnidirectional light is reflected from all light
   * sources.
   */
  void setBackAmbientIntensity(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBackAmbientIntensity() for range validation.
   */

  void setBackAmbientIntensityUnchecked(const SFFloat &value);

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details how much direct, angle-dependent light is reflected from all light
   * sources.
   */
  const SFColor &getBackDiffuseColor() const { return _backDiffuseColor; }

  /**
   * Access: inputOutput.
   * @details how much direct, angle-dependent light is reflected from all light
   * sources.
   */
  void setBackDiffuseColor(const SFColor &value);

  void setBackDiffuseColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBackDiffuseColor() for range validation.
   */

  void setBackDiffuseColorUnchecked(const SFColor &value);

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details how much glowing light is emitted from this object.
   */
  const SFColor &getBackEmissiveColor() const { return _backEmissiveColor; }

  /**
   * Access: inputOutput.
   * @details how much glowing light is emitted from this object.
   */
  void setBackEmissiveColor(const SFColor &value);

  void setBackEmissiveColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBackEmissiveColor() for range validation.
   */

  void setBackEmissiveColorUnchecked(const SFColor &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Lower shininess values provide soft specular glows, while higher
   * values result in sharper, smaller highlights.
   */
  const SFFloat &getBackShininess() const { return _backShininess; }

  /**
   * Access: inputOutput.
   * @details Lower shininess values provide soft specular glows, while higher
   * values result in sharper, smaller highlights.
   */
  void setBackShininess(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBackShininess() for range validation.
   */

  void setBackShininessUnchecked(const SFFloat &value);

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details specular highlights are brightness reflections (example: shiny
   * spots on an apple).
   */
  const SFColor &getBackSpecularColor() const { return _backSpecularColor; }

  /**
   * Access: inputOutput.
   * @details specular highlights are brightness reflections (example: shiny
   * spots on an apple).
   */
  void setBackSpecularColor(const SFColor &value);

  void setBackSpecularColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBackSpecularColor() for range validation.
   */

  void setBackSpecularColorUnchecked(const SFColor &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details how "clear" an object is: 1.
   */
  const SFFloat &getBackTransparency() const { return _backTransparency; }

  /**
   * Access: inputOutput.
   * @details how "clear" an object is: 1.
   */
  void setBackTransparency(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBackTransparency() for range validation.
   */

  void setBackTransparencyUnchecked(const SFFloat &value);

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details how much direct, angle-dependent light is reflected from all light
   * sources.
   */
  const SFColor &getDiffuseColor() const { return _diffuseColor; }

  /**
   * Access: inputOutput.
   * @details how much direct, angle-dependent light is reflected from all light
   * sources.
   */
  void setDiffuseColor(const SFColor &value);

  void setDiffuseColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setDiffuseColor() for range validation.
   */

  void setDiffuseColorUnchecked(const SFColor &value);

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details how much glowing light is emitted from this object.
   */
  const SFColor &getEmissiveColor() const { return _emissiveColor; }

  /**
   * Access: inputOutput.
   * @details how much glowing light is emitted from this object.
   */
  void setEmissiveColor(const SFColor &value);

  void setEmissiveColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setEmissiveColor() for range validation.
   */

  void setEmissiveColorUnchecked(const SFColor &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details separateBackColor determines whether separate Material values are
   * used for back faces.
   */
  const SFBool &getSeparateBackColor() const { return _separateBackColor; }

  /**
   * Access: inputOutput.
   * @details separateBackColor determines whether separate Material values are
   * used for back faces.
   */
  void setSeparateBackColor(const SFBool &value) { _separateBackColor = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Lower shininess values provide soft specular glows, while higher
   * values result in sharper, smaller highlights.
   */
  const SFFloat &getShininess() const { return _shininess; }

  /**
   * Access: inputOutput.
   * @details Lower shininess values provide soft specular glows, while higher
   * values result in sharper, smaller highlights.
   */
  void setShininess(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setShininess() for range validation.
   */

  void setShininessUnchecked(const SFFloat &value);

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details specular highlights are brightness reflections (example: shiny
   * spots on an apple).
   */
  const SFColor &getSpecularColor() const { return _specularColor; }

  /**
   * Access: inputOutput.
   * @details specular highlights are brightness reflections (example: shiny
   * spots on an apple).
   */
  void setSpecularColor(const SFColor &value);

  void setSpecularColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSpecularColor() for range validation.
   */

  void setSpecularColorUnchecked(const SFColor &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details how "clear" an object is: 1.
   */
  const SFFloat &getTransparency() const { return _transparency; }

  /**
   * Access: inputOutput.
   * @details how "clear" an object is: 1.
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
  static void checkRangesAmbientIntensity(const SFFloat &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesBackAmbientIntensity(
      const SFFloat &value, const std::string &nodeType,
      const std::string &defName, std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesBackDiffuseColor(const SFColor &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesBackEmissiveColor(const SFColor &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesBackShininess(const SFFloat &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesBackSpecularColor(const SFColor &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesBackTransparency(const SFFloat &value,
                                          const std::string &nodeType,
                                          const std::string &defName,
                                          std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesDiffuseColor(const SFColor &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesEmissiveColor(const SFColor &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesShininess(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSpecularColor(const SFColor &value,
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
  static void validateAmbientIntensity(const SFFloat &value);

  static void validateBackAmbientIntensity(const SFFloat &value);

  static void validateBackDiffuseColor(const SFColor &value);

  static void validateBackEmissiveColor(const SFColor &value);

  static void validateBackShininess(const SFFloat &value);

  static void validateBackSpecularColor(const SFColor &value);

  static void validateBackTransparency(const SFFloat &value);

  static void validateDiffuseColor(const SFColor &value);

  static void validateEmissiveColor(const SFColor &value);

  static void validateShininess(const SFFloat &value);

  static void validateSpecularColor(const SFColor &value);

  static void validateTransparency(const SFFloat &value);

  SFFloat _ambientIntensity;

  SFFloat _backAmbientIntensity;

  SFColor _backDiffuseColor;

  SFColor _backEmissiveColor;

  SFFloat _backShininess;

  SFColor _backSpecularColor;

  SFFloat _backTransparency;

  SFColor _diffuseColor;

  SFColor _emissiveColor;

  SFBool _separateBackColor;

  SFFloat _shininess;

  SFColor _specularColor;

  SFFloat _transparency;
};

} // namespace x3d::nodes
