#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DOneSidedMaterialNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFColor;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SFString;
using x3d::core::X3DVersion;

/**
 * @class Material
 * @brief Material specifies surface rendering properties for associated
 * geometry.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shape.html#Material
 */
class Material : public virtual X3DOneSidedMaterialNode {
public:
  Material() noexcept;

  ~Material();

  static SFFloat getDefaultAmbientIntensity();

  static SFNode getDefaultAmbientTexture();

  static SFColor getDefaultDiffuseColor();

  static SFNode getDefaultDiffuseTexture();

  static SFColor getDefaultEmissiveColor();

  static SFNode getDefaultEmissiveTexture();

  static SFNode getDefaultNormalTexture();

  static SFFloat getDefaultOcclusionStrength();

  static SFNode getDefaultOcclusionTexture();

  static SFFloat getDefaultShininess();

  static SFNode getDefaultShininessTexture();

  static SFColor getDefaultSpecularColor();

  static SFNode getDefaultSpecularTexture();

  static SFFloat getDefaultTransparency();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "material"; }

  static std::string componentName() { return "Shape"; }

  static int componentLevel() { return 1; }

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
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details When applying ambientIntensity for this material node, the
   * contained texture provides Physically Based Rendering (PBR) modulation for
   * each pixel.
   */
  const SFNode &getAmbientTexture() const { return _ambientTexture; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &acceptableAmbientTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details When applying ambientIntensity for this material node, the
   * contained texture provides Physically Based Rendering (PBR) modulation for
   * each pixel.
   */
  void setAmbientTexture(const SFNode &value);

  void setAmbientTexture(SFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  const SFString &getAmbientTextureMapping() const {
    return _ambientTextureMapping;
  }

  /**
   * Access: inputOutput.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  void setAmbientTextureMapping(const SFString &value);

  void setAmbientTextureMapping(SFString &&value);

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
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details When applying diffuseColor for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  const SFNode &getDiffuseTexture() const { return _diffuseTexture; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &acceptableDiffuseTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details When applying diffuseColor for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  void setDiffuseTexture(const SFNode &value);

  void setDiffuseTexture(SFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  const SFString &getDiffuseTextureMapping() const {
    return _diffuseTextureMapping;
  }

  /**
   * Access: inputOutput.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  void setDiffuseTextureMapping(const SFString &value);

  void setDiffuseTextureMapping(SFString &&value);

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
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details When applying emissiveColor for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  const SFNode &getEmissiveTexture() const { return _emissiveTexture; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &acceptableEmissiveTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details When applying emissiveColor for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  void setEmissiveTexture(const SFNode &value);

  void setEmissiveTexture(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details When applying normalScale for this material node, the contained
   * texture modulates the texture across the surface.
   */
  const SFNode &getNormalTexture() const { return _normalTexture; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &acceptableNormalTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details When applying normalScale for this material node, the contained
   * texture modulates the texture across the surface.
   */
  void setNormalTexture(const SFNode &value);

  void setNormalTexture(SFNode &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details occlusionStrength indicates areas of indirect lighting, typically
   * called ambient occlusion.
   */
  const SFFloat &getOcclusionStrength() const { return _occlusionStrength; }

  /**
   * Access: inputOutput.
   * @details occlusionStrength indicates areas of indirect lighting, typically
   * called ambient occlusion.
   */
  void setOcclusionStrength(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setOcclusionStrength() for range validation.
   */

  void setOcclusionStrengthUnchecked(const SFFloat &value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details When applying occlusionStrength for this material node, the
   * contained texture provides Physically Based Rendering (PBR) modulation for
   * each pixel.
   */
  const SFNode &getOcclusionTexture() const { return _occlusionTexture; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &acceptableOcclusionTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details When applying occlusionStrength for this material node, the
   * contained texture provides Physically Based Rendering (PBR) modulation for
   * each pixel.
   */
  void setOcclusionTexture(const SFNode &value);

  void setOcclusionTexture(SFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  const SFString &getOcclusionTextureMapping() const {
    return _occlusionTextureMapping;
  }

  /**
   * Access: inputOutput.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  void setOcclusionTextureMapping(const SFString &value);

  void setOcclusionTextureMapping(SFString &&value);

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
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details When applying shininess for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  const SFNode &getShininessTexture() const { return _shininessTexture; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &acceptableShininessTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details When applying shininess for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  void setShininessTexture(const SFNode &value);

  void setShininessTexture(SFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  const SFString &getShininessTextureMapping() const {
    return _shininessTextureMapping;
  }

  /**
   * Access: inputOutput.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  void setShininessTextureMapping(const SFString &value);

  void setShininessTextureMapping(SFString &&value);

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
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details When applying specularColor for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  const SFNode &getSpecularTexture() const { return _specularTexture; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &acceptableSpecularTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details When applying specularColor for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  void setSpecularTexture(const SFNode &value);

  void setSpecularTexture(SFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  const SFString &getSpecularTextureMapping() const {
    return _specularTextureMapping;
  }

  /**
   * Access: inputOutput.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  void setSpecularTextureMapping(const SFString &value);

  void setSpecularTextureMapping(SFString &&value);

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
  static void checkRangesOcclusionStrength(const SFFloat &value,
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

  static void validateDiffuseColor(const SFColor &value);

  static void validateEmissiveColor(const SFColor &value);

  static void validateOcclusionStrength(const SFFloat &value);

  static void validateShininess(const SFFloat &value);

  static void validateSpecularColor(const SFColor &value);

  static void validateTransparency(const SFFloat &value);

  SFFloat _ambientIntensity;

  SFNode _ambientTexture;

  SFString _ambientTextureMapping;

  SFColor _diffuseColor;

  SFNode _diffuseTexture;

  SFString _diffuseTextureMapping;

  SFColor _emissiveColor;

  SFNode _emissiveTexture;

  SFNode _normalTexture;

  SFFloat _occlusionStrength;

  SFNode _occlusionTexture;

  SFString _occlusionTextureMapping;

  SFFloat _shininess;

  SFNode _shininessTexture;

  SFString _shininessTextureMapping;

  SFColor _specularColor;

  SFNode _specularTexture;

  SFString _specularTextureMapping;

  SFFloat _transparency;
};

} // namespace x3d::nodes
