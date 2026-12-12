#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DTextureProjectorNode.hpp"
#include <string>
#include <utility>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFVec4f;
using x3d::core::X3DVersion;

/**
 * @class TextureProjectorParallel
 * @brief TextureProjectorParallel is similar to a light that projects a texture
 * into the scene, illuminating geometry that intersects the parallel projection
 * volume.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/textureProjector.html#TextureProjectorParallel
 */
class TextureProjectorParallel : public virtual X3DTextureProjectorNode {
public:
  TextureProjectorParallel() noexcept;

  ~TextureProjectorParallel();

  static SFVec4f getDefaultFieldOfView();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "TextureProjection"; }

  static int componentLevel() { return 2; }

  /**
   * SFVec4f; access: inputOutput. Borrows the stored value.
   * @details Minimum and maximum extents of projection texture in units of
   * local coordinate system.
   */
  const SFVec4f &getFieldOfView() const { return _fieldOfView; }

  /**
   * Access: inputOutput.
   * @details Minimum and maximum extents of projection texture in units of
   * local coordinate system.
   */
  void setFieldOfView(const SFVec4f &value) { _fieldOfView = value; }

  void setFieldOfView(SFVec4f &&value) { _fieldOfView = std::move(value); }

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
  SFVec4f _fieldOfView;
};

} // namespace x3d::nodes
