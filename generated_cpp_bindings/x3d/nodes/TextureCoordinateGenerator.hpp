#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSingleTextureCoordinateNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::TextureCoordinateGeneratorModeChoices;
using x3d::core::X3DVersion;

/**
 * @class TextureCoordinateGenerator
 * @brief TextureCoordinateGenerator computes 2D (s,t) texture-coordinate
 * points, used by vertex-based geometry nodes (such as IndexedFaceSet or
 * ElevationGrid) to map textures to vertices (and patches to NURBS surfaces).
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texturing.html#TextureCoordinateGenerator
 */
class TextureCoordinateGenerator
    : public virtual X3DSingleTextureCoordinateNode {
public:
  TextureCoordinateGenerator() noexcept;

  ~TextureCoordinateGenerator();

  static TextureCoordinateGeneratorModeChoices getDefaultMode();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "texCoord"; }

  static std::string componentName() { return "Texturing"; }

  static int componentLevel() { return 2; }

  /**
   * TextureCoordinateGeneratorModeChoices; access: inputOutput. Borrows the
   * stored value.
   * @details parameter field defines the algorithm used to compute texture
   * coordinates.
   */
  const TextureCoordinateGeneratorModeChoices &getMode() const { return _mode; }

  /**
   * Access: inputOutput.
   * @details parameter field defines the algorithm used to compute texture
   * coordinates.
   */
  void setMode(const TextureCoordinateGeneratorModeChoices &value) {
    _mode = value;
  }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details parameter array contains scale and translation (x y z) values for
   * Perlin NOISE mode, parameter[0] contains index of refraction for
   * SPHERE-REFLECT mode, parameter[0] contains index of refraction and
   * parameter[1 to 3] contains the eye point in local coordinates for
   * SPHERE-REFLECT-LOCAL mode.
   */
  const MFFloat &getParameter() const { return _parameter.get(); }

  /**
   * Access: inputOutput.
   * @details parameter array contains scale and translation (x y z) values for
   * Perlin NOISE mode, parameter[0] contains index of refraction for
   * SPHERE-REFLECT mode, parameter[0] contains index of refraction and
   * parameter[1 to 3] contains the eye point in local coordinates for
   * SPHERE-REFLECT-LOCAL mode.
   */
  void setParameter(const MFFloat &value);

  void setParameter(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareParameter(const TextureCoordinateGenerator &source) {
    _parameter = source._parameter;
  }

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

private:
  TextureCoordinateGeneratorModeChoices _mode{
      TextureCoordinateGeneratorModeChoices::SPHERE};

  SharedField<MFFloat> _parameter;
};

} // namespace x3d::nodes
