#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSingleTextureCoordinateNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFVec3f;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class TextureCoordinate3D
 * @brief TextureCoordinate3D specifies a set of 3D texture coordinates used by
 * vertex-based geometry nodes (such as IndexedFaceSet or ElevationGrid) to map
 * 3D textures to vertices.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texture3D.html#TextureCoordinate3D
 */
class TextureCoordinate3D : public virtual X3DSingleTextureCoordinateNode {
public:
  TextureCoordinate3D() noexcept;

  ~TextureCoordinate3D();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "texCoord"; }

  static std::string componentName() { return "Texturing3D"; }

  static int componentLevel() { return 1; }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details triplets of 3D (s,t,r) texture coordinates, either in range [0,1]
   * or higher if repeating.
   */
  const MFVec3f &getPoint() const { return _point.get(); }

  /**
   * Access: inputOutput.
   * @details triplets of 3D (s,t,r) texture coordinates, either in range [0,1]
   * or higher if repeating.
   */
  void setPoint(const MFVec3f &value);

  void setPoint(MFVec3f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void sharePoint(const TextureCoordinate3D &source) { _point = source._point; }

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
  SharedField<MFVec3f> _point;
};

} // namespace x3d::nodes
