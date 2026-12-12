#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DAppearanceNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::AlphaModeChoices;
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class Appearance
 * @brief Appearance specifies the visual properties of geometry by containing
 * the Material, ImageTexture/MovieTexture/PixelTexture, FillProperties,
 * LineProperties, programmable shader nodes (ComposedShader, PackagedShader,
 * ProgramShader) and TextureTransform nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shape.html#Appearance
 */
class Appearance : public virtual X3DAppearanceNode {
public:
  Appearance() noexcept;

  ~Appearance();

  static SFNode getDefaultAcousticProperties();

  static SFFloat getDefaultAlphaCutoff();

  static AlphaModeChoices getDefaultAlphaMode();

  static SFNode getDefaultBackMaterial();

  static SFNode getDefaultFillProperties();

  static SFNode getDefaultLineProperties();

  static SFNode getDefaultMaterial();

  static SFNode getDefaultPointProperties();

  static SFNode getDefaultTexture();

  static SFNode getDefaultTextureTransform();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "appearance"; }

  static std::string componentName() { return "Shape"; }

  static int componentLevel() { return 1; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained acousticProperties node that can specify
   * additional acoustic attributes applied to associated surface geometry.
   */
  const SFNode &getAcousticProperties() const { return _acousticProperties; }

  /**
   * @details Permitted X3D node types: "AcousticProperties"
   */
  static const std::vector<std::string> &
  acceptableAcousticPropertiesNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained acousticProperties node that can specify
   * additional acoustic attributes applied to associated surface geometry.
   */
  void setAcousticProperties(const SFNode &value);

  void setAcousticProperties(SFNode &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Threshold value used for pixel rendering either transparent or
   * opaque, used when alphaMode="MASK".
   */
  const SFFloat &getAlphaCutoff() const { return _alphaCutoff; }

  /**
   * Access: inputOutput.
   * @details Threshold value used for pixel rendering either transparent or
   * opaque, used when alphaMode="MASK".
   */
  void setAlphaCutoff(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAlphaCutoff() for range validation.
   */

  void setAlphaCutoffUnchecked(const SFFloat &value);

  /**
   * AlphaModeChoices; access: inputOutput. Borrows the stored value.
   * @details Provides options for control of alpha transparency handling for
   * textures.
   */
  const AlphaModeChoices &getAlphaMode() const { return _alphaMode; }

  /**
   * Access: inputOutput.
   * @details Provides options for control of alpha transparency handling for
   * textures.
   */
  void setAlphaMode(const AlphaModeChoices &value) { _alphaMode = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained Material, PhysicalMaterial or
   * UnlitMaterial node that can specify visual attributes for lighting response
   * (color types, transparency, etc.
   */
  const SFNode &getBackMaterial() const { return _backMaterial; }

  /**
   * @details Permitted X3D node types: "X3DOneSidedMaterialNode"
   */
  static const std::vector<std::string> &acceptableBackMaterialNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained Material, PhysicalMaterial or
   * UnlitMaterial node that can specify visual attributes for lighting response
   * (color types, transparency, etc.
   */
  void setBackMaterial(const SFNode &value);

  void setBackMaterial(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained FillProperties node that can specify
   * additional visual attributes applied to polygonal areas of corresponding
   * geometry, on top of whatever other appearance is already defined.
   */
  const SFNode &getFillProperties() const { return _fillProperties; }

  /**
   * @details Permitted X3D node types: "FillProperties"
   */
  static const std::vector<std::string> &acceptableFillPropertiesNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained FillProperties node that can specify
   * additional visual attributes applied to polygonal areas of corresponding
   * geometry, on top of whatever other appearance is already defined.
   */
  void setFillProperties(const SFNode &value);

  void setFillProperties(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained LineProperties node that can specify
   * additional visual attributes applied to corresponding line geometry.
   */
  const SFNode &getLineProperties() const { return _lineProperties; }

  /**
   * @details Permitted X3D node types: "LineProperties"
   */
  static const std::vector<std::string> &acceptableLinePropertiesNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained LineProperties node that can specify
   * additional visual attributes applied to corresponding line geometry.
   */
  void setLineProperties(const SFNode &value);

  void setLineProperties(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained Material, PhysicalMaterial,
   * TwoSidedMaterial (deprecated), or UnlitMaterial node that can specify
   * visual attributes for lighting response (color types, transparency, etc.
   */
  const SFNode &getMaterial() const { return _material; }

  /**
   * @details Permitted X3D node types: "X3DMaterialNode"
   */
  static const std::vector<std::string> &acceptableMaterialNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained Material, PhysicalMaterial,
   * TwoSidedMaterial (deprecated), or UnlitMaterial node that can specify
   * visual attributes for lighting response (color types, transparency, etc.
   */
  void setMaterial(const SFNode &value);

  void setMaterial(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained PointProperties node that can specify
   * additional visual attributes applied to corresponding point geometry.
   */
  const SFNode &getPointProperties() const { return _pointProperties; }

  /**
   * @details Permitted X3D node types: "PointProperties"
   */
  static const std::vector<std::string> &acceptablePointPropertiesNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained PointProperties node that can specify
   * additional visual attributes applied to corresponding point geometry.
   */
  void setPointProperties(const SFNode &value);

  void setPointProperties(SFNode &&value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Zero or more contained programmable shader nodes (ComposedShader,
   * PackagedShader, ProgramShader) that specify, in order of preference,
   * author-programmed rendering characteristics.
   */
  const MFNode &getShaders() const { return _shaders; }

  /**
   * @details Permitted X3D node types: "X3DShaderNode"
   */
  static const std::vector<std::string> &acceptableShadersNodeTypes();

  /**
   * Access: inputOutput.
   * @details Zero or more contained programmable shader nodes (ComposedShader,
   * PackagedShader, ProgramShader) that specify, in order of preference,
   * author-programmed rendering characteristics.
   */
  void setShaders(const MFNode &value);

  void setShaders(MFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained texture node (ImageTexture,
   * MovieTexture, PixelTexture, MultiTexture) that maps image(s) to surface
   * geometry.
   */
  const SFNode &getTexture() const { return _texture; }

  /**
   * @details Permitted X3D node types: "X3DTextureNode"
   */
  static const std::vector<std::string> &acceptableTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained texture node (ImageTexture,
   * MovieTexture, PixelTexture, MultiTexture) that maps image(s) to surface
   * geometry.
   */
  void setTexture(const SFNode &value);

  void setTexture(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained TextureTransform node that defines 2D
   * transformation applied to texture coordinates.
   */
  const SFNode &getTextureTransform() const { return _textureTransform; }

  /**
   * @details Permitted X3D node types: "X3DTextureTransformNode"
   */
  static const std::vector<std::string> &acceptableTextureTransformNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained TextureTransform node that defines 2D
   * transformation applied to texture coordinates.
   */
  void setTextureTransform(const SFNode &value);

  void setTextureTransform(SFNode &&value);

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
  static void checkRangesAlphaCutoff(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

private:
  static void validateAlphaCutoff(const SFFloat &value);

  SFNode _acousticProperties;

  SFFloat _alphaCutoff;

  AlphaModeChoices _alphaMode{AlphaModeChoices::AUTO};

  SFNode _backMaterial;

  SFNode _fillProperties;

  SFNode _lineProperties;

  SFNode _material;

  SFNode _pointProperties;

  MFNode _shaders;

  SFNode _texture;

  SFNode _textureTransform;
};

} // namespace x3d::nodes
