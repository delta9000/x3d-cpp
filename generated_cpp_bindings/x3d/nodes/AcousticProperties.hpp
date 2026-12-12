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
using x3d::core::SFFloat;
using x3d::core::SFString;
using x3d::core::X3DVersion;

/**
 * @class AcousticProperties
 * @brief AcousticProperties specifies the interaction of sound waves with
 * characteristics of geometric objects in the scene.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shape.html#AcousticProperties
 */
class AcousticProperties : public virtual X3DAppearanceChildNode {
public:
  AcousticProperties() noexcept;

  ~AcousticProperties();

  static SFFloat getDefaultAbsorption();

  static SFFloat getDefaultDiffuse();

  static SFBool getDefaultEnabled();

  static SFFloat getDefaultRefraction();

  static SFFloat getDefaultSpecular();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "acousticProperties"; }

  static std::string componentName() { return "Shape"; }

  static int componentLevel() { return 4; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details specifies the sound absorption coefficient of a surface, meaning
   * the ratio of sound intensity not reflected by a surface.
   */
  const SFFloat &getAbsorption() const { return _absorption; }

  /**
   * Access: inputOutput.
   * @details specifies the sound absorption coefficient of a surface, meaning
   * the ratio of sound intensity not reflected by a surface.
   */
  void setAbsorption(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAbsorption() for range validation.
   */

  void setAbsorptionUnchecked(const SFFloat &value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Author-provided prose that describes intended purpose of the url
   * asset.
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details Author-provided prose that describes intended purpose of the url
   * asset.
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details diffuse coefficient of sound reflection indicates how much of the
   * incident sound energy is reflected back in multiple directions.
   */
  const SFFloat &getDiffuse() const { return _diffuse; }

  /**
   * Access: inputOutput.
   * @details diffuse coefficient of sound reflection indicates how much of the
   * incident sound energy is reflected back in multiple directions.
   */
  void setDiffuse(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setDiffuse() for range validation.
   */

  void setDiffuseUnchecked(const SFFloat &value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Enables/disables node operation.
   */
  const SFBool &getEnabled() const { return _enabled; }

  /**
   * Access: inputOutput.
   * @details Enables/disables node operation.
   */
  void setEnabled(const SFBool &value) { _enabled = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details sound refraction coefficient of a medium, which determines change
   * in propagation direction of sound wave when obliquely crossing boundary
   * between two mediums where its speed is different.
   */
  const SFFloat &getRefraction() const { return _refraction; }

  /**
   * Access: inputOutput.
   * @details sound refraction coefficient of a medium, which determines change
   * in propagation direction of sound wave when obliquely crossing boundary
   * between two mediums where its speed is different.
   */
  void setRefraction(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setRefraction() for range validation.
   */

  void setRefractionUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details specular coefficient of sound reflection striking a plane surface,
   * directly reflected back into space, where angle of reflection equals angle
   * of incidence.
   */
  const SFFloat &getSpecular() const { return _specular; }

  /**
   * Access: inputOutput.
   * @details specular coefficient of sound reflection striking a plane surface,
   * directly reflected back into space, where angle of reflection equals angle
   * of incidence.
   */
  void setSpecular(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSpecular() for range validation.
   */

  void setSpecularUnchecked(const SFFloat &value);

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
  static void checkRangesAbsorption(const SFFloat &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesDiffuse(const SFFloat &value,
                                 const std::string &nodeType,
                                 const std::string &defName,
                                 std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesRefraction(const SFFloat &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSpecular(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

private:
  static void validateAbsorption(const SFFloat &value);

  static void validateDiffuse(const SFFloat &value);

  static void validateRefraction(const SFFloat &value);

  static void validateSpecular(const SFFloat &value);

  SFFloat _absorption;

  SFString _description;

  SFFloat _diffuse;

  SFBool _enabled;

  SFFloat _refraction;

  SFFloat _specular;
};

} // namespace x3d::nodes
