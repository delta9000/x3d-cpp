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
using x3d::core::X3DVersion;

/**
 * @class UnlitMaterial
 * @brief UnlitMaterial specifies surface rendering properties for associated
 * geometry that is unaffected by scene lighting.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shape.html#UnlitMaterial
 */
class UnlitMaterial : public virtual X3DOneSidedMaterialNode {
public:
  UnlitMaterial() noexcept;

  ~UnlitMaterial();

  static SFColor getDefaultEmissiveColor();

  static SFNode getDefaultEmissiveTexture();

  static SFNode getDefaultNormalTexture();

  static SFFloat getDefaultTransparency();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "material"; }

  static std::string componentName() { return "Shape"; }

  static int componentLevel() { return 1; }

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
  static void checkRangesEmissiveColor(const SFColor &value,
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
  static void validateEmissiveColor(const SFColor &value);

  static void validateTransparency(const SFFloat &value);

  SFColor _emissiveColor;

  SFNode _emissiveTexture;

  SFNode _normalTexture;

  SFFloat _transparency;
};

} // namespace x3d::nodes
