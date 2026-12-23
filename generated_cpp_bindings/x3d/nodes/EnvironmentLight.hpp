#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DLightNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFNode;
using x3d::core::SFRotation;
using x3d::core::SFVec3f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class EnvironmentLight
 * @brief EnvironmentLight node uses an environment map to represent incident
 * illumination around a point, and can be used to show reflections of distant
 * objects.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/lighting.html#EnvironmentLight
 */
class EnvironmentLight : public virtual X3DLightNode {
public:
  EnvironmentLight() noexcept;

  ~EnvironmentLight();

  static SFNode getDefaultDiffuseTexture();

  static SFBool getDefaultGlobal();

  static SFVec3f getDefaultOrigin();

  static SFRotation getDefaultRotation();

  static SFNode getDefaultSpecularTexture();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Lighting"; }

  static int componentLevel() { return 3; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details diffuseCoefficients field provides a 3 x 9 array of float values
   * providing spherical harmonic coefficients for low-frequency characteristics
   * of the environment map to produce an irradiance map corresponding to glTF
   * irradianceCoefficients field.
   */
  const MFFloat &getDiffuseCoefficients() const {
    return _diffuseCoefficients.get();
  }

  /**
   * Access: inputOutput.
   * @details diffuseCoefficients field provides a 3 x 9 array of float values
   * providing spherical harmonic coefficients for low-frequency characteristics
   * of the environment map to produce an irradiance map corresponding to glTF
   * irradianceCoefficients field.
   */
  void setDiffuseCoefficients(const MFFloat &value);

  void setDiffuseCoefficients(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareDiffuseCoefficients(const EnvironmentLight &source) {
    _diffuseCoefficients = source._diffuseCoefficients;
  }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details diffuseTexture defines explicit precomputed
   * X3DEnvironmentTextureNode (ComposedCubeMapTexture, GeneratedCubeMapTexture,
   * ImageCubeMapTexture) nodes as the image source for the EnvironmentLight.
   */
  const SFNode &getDiffuseTexture() const { return _diffuseTexture; }

  /**
   * @details Permitted X3D node types: "X3DEnvironmentTextureNode"
   */
  static const std::vector<std::string> &acceptableDiffuseTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details diffuseTexture defines explicit precomputed
   * X3DEnvironmentTextureNode (ComposedCubeMapTexture, GeneratedCubeMapTexture,
   * ImageCubeMapTexture) nodes as the image source for the EnvironmentLight.
   */
  void setDiffuseTexture(const SFNode &value);

  void setDiffuseTexture(SFNode &&value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details global field affects the scope of lighting effects produced by the
   * EnvironmentLight node, and has no effect on the computation of environment
   * textures.
   */
  const SFBool &getGlobal() const { return _global; }

  /**
   * Access: inputOutput.
   * @details global field affects the scope of lighting effects produced by the
   * EnvironmentLight node, and has no effect on the computation of environment
   * textures.
   */
  void setGlobal(const SFBool &value) { _global = value; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details origin defines the relative position for observing the surrounding
   * scene to create an environment texture.
   */
  const SFVec3f &getOrigin() const { return _origin; }

  /**
   * Access: inputOutput.
   * @details origin defines the relative position for observing the surrounding
   * scene to create an environment texture.
   */
  void setOrigin(const SFVec3f &value) { _origin = value; }

  void setOrigin(SFVec3f &&value) { _origin = std::move(value); }

  /**
   * SFRotation; access: inputOutput. Borrows the stored value.
   * @details rotation field represents the overall rotation of the IBL
   * environment.
   */
  const SFRotation &getRotation() const { return _rotation; }

  /**
   * Access: inputOutput.
   * @details rotation field represents the overall rotation of the IBL
   * environment.
   */
  void setRotation(const SFRotation &value) { _rotation = value; }

  void setRotation(SFRotation &&value) { _rotation = std::move(value); }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details specularTexture defines explicit precomputed
   * X3DEnvironmentTextureNode (ComposedCubeMapTexture, GeneratedCubeMapTexture,
   * ImageCubeMapTexture) nodes as the image source for the EnvironmentLight.
   */
  const SFNode &getSpecularTexture() const { return _specularTexture; }

  /**
   * @details Permitted X3D node types: "X3DEnvironmentTextureNode"
   */
  static const std::vector<std::string> &acceptableSpecularTextureNodeTypes();

  /**
   * Access: inputOutput.
   * @details specularTexture defines explicit precomputed
   * X3DEnvironmentTextureNode (ComposedCubeMapTexture, GeneratedCubeMapTexture,
   * ImageCubeMapTexture) nodes as the image source for the EnvironmentLight.
   */
  void setSpecularTexture(const SFNode &value);

  void setSpecularTexture(SFNode &&value);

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

private:
  SharedField<MFFloat> _diffuseCoefficients;

  SFNode _diffuseTexture;

  SFBool _global;

  SFVec3f _origin;

  SFRotation _rotation;

  SFNode _specularTexture;
};

} // namespace x3d::nodes
