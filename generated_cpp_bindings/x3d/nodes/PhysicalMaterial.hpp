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
 * @class PhysicalMaterial
 * @brief PhysicalMaterial specifies Physically Based Rendering (PBR) properties
 * for associated geometry.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shape.html#PhysicalMaterial
 */
class PhysicalMaterial : public virtual X3DOneSidedMaterialNode {
public:
  PhysicalMaterial() noexcept;

  ~PhysicalMaterial();

  static SFColor getDefaultBaseColor();

  static SFNode getDefaultBaseTexture();

  static SFColor getDefaultEmissiveColor();

  static SFNode getDefaultEmissiveTexture();

  static SFFloat getDefaultMetallic();

  static SFNode getDefaultMetallicRoughnessTexture();

  static SFNode getDefaultNormalTexture();

  static SFFloat getDefaultOcclusionStrength();

  static SFNode getDefaultOcclusionTexture();

  static SFFloat getDefaultRoughness();

  static SFFloat getDefaultTransparency();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "material"; }

  static std::string componentName() { return "Shape"; }

  static int componentLevel() { return 2; }

  /**
   * SFColor; access: inputOutput. Borrows the stored value.
   * @details similar to diffuseColor, TODO define more precisely.
   */
  const SFColor &getBaseColor() const { return _baseColor; }

  /**
   * Access: inputOutput.
   * @details similar to diffuseColor, TODO define more precisely.
   */
  void setBaseColor(const SFColor &value);

  void setBaseColor(SFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setBaseColor() for range validation.
   */

  void setBaseColorUnchecked(const SFColor &value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details When applying baseColor for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  const SFNode &getBaseTexture() const { return _baseTexture; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &acceptableBaseTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details When applying baseColor for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  void setBaseTexture(const SFNode &value);

  void setBaseTexture(SFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  const SFString &getBaseTextureMapping() const { return _baseTextureMapping; }

  /**
   * Access: inputOutput.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  void setBaseTextureMapping(const SFString &value);

  void setBaseTextureMapping(SFString &&value);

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
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details metallic is a PBR parameter (TODO elaborate).
   */
  const SFFloat &getMetallic() const { return _metallic; }

  /**
   * Access: inputOutput.
   * @details metallic is a PBR parameter (TODO elaborate).
   */
  void setMetallic(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMetallic() for range validation.
   */

  void setMetallicUnchecked(const SFFloat &value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details When applying metallic for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  const SFNode &getMetallicRoughnessTexture() const {
    return _metallicRoughnessTexture;
  }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureNode"
   */
  static const std::vector<std::string> &
  acceptableMetallicRoughnessTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details When applying metallic for this material node, the contained
   * texture provides Physically Based Rendering (PBR) modulation for each
   * pixel.
   */
  void setMetallicRoughnessTexture(const SFNode &value);

  void setMetallicRoughnessTexture(SFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  const SFString &getMetallicRoughnessTextureMapping() const {
    return _metallicRoughnessTextureMapping;
  }

  /**
   * Access: inputOutput.
   * @details The mapping label identifies which texture coordinates and
   * transformations are used to compute texture effects from corresponding
   * geometry on a given material.
   */
  void setMetallicRoughnessTextureMapping(const SFString &value);

  void setMetallicRoughnessTextureMapping(SFString &&value);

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
   * @details roughness is a PBR parameter (TODO elaborate).
   */
  const SFFloat &getRoughness() const { return _roughness; }

  /**
   * Access: inputOutput.
   * @details roughness is a PBR parameter (TODO elaborate).
   */
  void setRoughness(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setRoughness() for range validation.
   */

  void setRoughnessUnchecked(const SFFloat &value);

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
  static void checkRangesBaseColor(const SFColor &value,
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
  static void checkRangesMetallic(const SFFloat &value,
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
  static void checkRangesRoughness(const SFFloat &value,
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
  static void validateBaseColor(const SFColor &value);

  static void validateEmissiveColor(const SFColor &value);

  static void validateMetallic(const SFFloat &value);

  static void validateOcclusionStrength(const SFFloat &value);

  static void validateRoughness(const SFFloat &value);

  static void validateTransparency(const SFFloat &value);

  SFColor _baseColor;

  SFNode _baseTexture;

  SFString _baseTextureMapping;

  SFColor _emissiveColor;

  SFNode _emissiveTexture;

  SFFloat _metallic;

  SFNode _metallicRoughnessTexture;

  SFString _metallicRoughnessTextureMapping;

  SFNode _normalTexture;

  SFFloat _occlusionStrength;

  SFNode _occlusionTexture;

  SFString _occlusionTextureMapping;

  SFFloat _roughness;

  SFFloat _transparency;
};

} // namespace x3d::nodes
