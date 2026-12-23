#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFBool;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFNode;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class SegmentedVolumeData
 * @brief SegmentedVolumeData displays a segmented voxel dataset with different
 * RenderStyle nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#SegmentedVolumeData
 */
class SegmentedVolumeData : public virtual X3DVolumeDataNode {
public:
  SegmentedVolumeData() noexcept;

  ~SegmentedVolumeData();

  static SFNode getDefaultSegmentIdentifiers();

  static SFNode getDefaultVoxels();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 2; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Multiple contained X3DVolumeRenderStyleNode nodes corresponding to
   * each isosurface that define specific rendering technique for this
   * volumetric object.
   */
  const MFNode &getRenderStyle() const { return _renderStyle; }

  /**
   * @details Permitted X3D node types: "X3DVolumeRenderStyleNode"
   */
  static const std::vector<std::string> &acceptableRenderStyleNodeTypes();

  /**
   * Access: inputOutput.
   * @details Multiple contained X3DVolumeRenderStyleNode nodes corresponding to
   * each isosurface that define specific rendering technique for this
   * volumetric object.
   */
  void setRenderStyle(const MFNode &value);

  void setRenderStyle(MFNode &&value);

  /**
   * MFBool; access: inputOutput. Borrows the stored value.
   * @details Array of boolean values that indicates whether to draw each
   * segment, with indices corresponding to the segment identifier.
   */
  const MFBool &getSegmentEnabled() const { return _segmentEnabled.get(); }

  /**
   * Access: inputOutput.
   * @details Array of boolean values that indicates whether to draw each
   * segment, with indices corresponding to the segment identifier.
   */
  void setSegmentEnabled(const MFBool &value);

  void setSegmentEnabled(MFBool &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareSegmentEnabled(const SegmentedVolumeData &source) {
    _segmentEnabled = source._segmentEnabled;
  }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) holds component texture that provides
   * corresponding segment identifier.
   */
  const SFNode &getSegmentIdentifiers() const { return _segmentIdentifiers; }

  /**
   * @details Permitted X3D node types: "X3DTexture3DNode"
   */
  static const std::vector<std::string> &
  acceptableSegmentIdentifiersNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) holds component texture that provides
   * corresponding segment identifier.
   */
  void setSegmentIdentifiers(const SFNode &value);

  void setSegmentIdentifiers(SFNode &&value);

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
  MFNode _renderStyle;

  SharedField<MFBool> _segmentEnabled;

  SFNode _segmentIdentifiers;

  SFNode _voxels;
};

} // namespace x3d::nodes
