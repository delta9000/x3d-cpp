#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class VolumeData
 * @brief VolumeData displays a simple non-segmented voxel dataset with a single
 * RenderStyle node.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#VolumeData
 */
class VolumeData : public virtual X3DVolumeDataNode {
public:
  VolumeData() noexcept;

  ~VolumeData();

  static SFNode getDefaultRenderStyle();

  static SFNode getDefaultVoxels();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 1; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained X3DVolumeRenderStyleNode node that
   * defines specific rendering technique for this volumetric object.
   */
  const SFNode &getRenderStyle() const { return _renderStyle; }

  /**
   * @details Permitted X3D node types: "X3DVolumeRenderStyleNode"
   */
  static const std::vector<std::string> &acceptableRenderStyleNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained X3DVolumeRenderStyleNode node that
   * defines specific rendering technique for this volumetric object.
   */
  void setRenderStyle(const SFNode &value);

  void setRenderStyle(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) that provides raw voxel information
   * utilized by corresponding rendering styles.
   */
  const SFNode &getVoxels() const { return _voxels; }

  /**
   * @details Permitted X3D node types: "X3DTexture3DNode"
   */
  static const std::vector<std::string> &acceptableVoxelsNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) that provides raw voxel information
   * utilized by corresponding rendering styles.
   */
  void setVoxels(const SFNode &value);

  void setVoxels(SFNode &&value);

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
  SFNode _renderStyle;

  SFNode _voxels;
};

} // namespace x3d::nodes
