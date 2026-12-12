#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DComposableVolumeRenderStyleNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class OpacityMapVolumeStyle
 * @brief OpacityMapVolumeStyle specifies that volumetric data is rendered using
 * opacity mapped to a transfer function texture.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#OpacityMapVolumeStyle
 */
class OpacityMapVolumeStyle
    : public virtual X3DComposableVolumeRenderStyleNode {
public:
  OpacityMapVolumeStyle() noexcept;

  ~OpacityMapVolumeStyle();

  static SFNode getDefaultTransferFunction();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "renderStyle"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 1; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The transferFunction field holds a single texture representation
   * in either two or three dimensions that maps the voxel data values to a
   * specific colour output.
   */
  const SFNode &getTransferFunction() const { return _transferFunction; }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode", "X3DTexture3DNode"
   */
  static const std::vector<std::string> &acceptableTransferFunctionNodeTypes();

  /**
   * Access: inputOutput.
   * @details The transferFunction field holds a single texture representation
   * in either two or three dimensions that maps the voxel data values to a
   * specific colour output.
   */
  void setTransferFunction(const SFNode &value);

  void setTransferFunction(SFNode &&value);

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
  SFNode _transferFunction;
};

} // namespace x3d::nodes
