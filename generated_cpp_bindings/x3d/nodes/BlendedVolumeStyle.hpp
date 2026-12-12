#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DComposableVolumeRenderStyleNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SFString;
using x3d::core::X3DVersion;

/**
 * @class BlendedVolumeStyle
 * @brief BlendedVolumeStyle combines rendering of two voxel data sets into one
 * by blending voxel values.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#BlendedVolumeStyle
 */
class BlendedVolumeStyle : public virtual X3DComposableVolumeRenderStyleNode {
public:
  BlendedVolumeStyle();

  ~BlendedVolumeStyle();

  static SFNode getDefaultRenderStyle();

  static SFNode getDefaultVoxels();

  static SFFloat getDefaultWeightConstant1();

  static SFFloat getDefaultWeightConstant2();

  static SFString getDefaultWeightFunction1();

  static SFString getDefaultWeightFunction2();

  static SFNode getDefaultWeightTransferFunction1();

  static SFNode getDefaultWeightTransferFunction2();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "renderStyle"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 3; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained X3DComposableVolumeRenderStyleNode node
   * that defines specific rendering technique for data in the voxels field, and
   * the result is blended with parent VolumeData or SegmentedVoliumeData node.
   */
  const SFNode &getRenderStyle() const { return _renderStyle; }

  /**
   * @details Permitted X3D node types: "X3DComposableVolumeRenderStyleNode"
   */
  static const std::vector<std::string> &acceptableRenderStyleNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained X3DComposableVolumeRenderStyleNode node
   * that defines specific rendering technique for data in the voxels field, and
   * the result is blended with parent VolumeData or SegmentedVoliumeData node.
   */
  void setRenderStyle(const SFNode &value);

  void setRenderStyle(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) that provides second set of raw voxel
   * information utilized by corresponding rendering styles.
   */
  const SFNode &getVoxels() const { return _voxels; }

  /**
   * @details Permitted X3D node types: "X3DTexture3DNode"
   */
  static const std::vector<std::string> &acceptableVoxelsNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained X3DTexture3DNode (ComposedTexture3D,
   * ImageTexture3D, PixelTexture3D) that provides second set of raw voxel
   * information utilized by corresponding rendering styles.
   */
  void setVoxels(const SFNode &value);

  void setVoxels(SFNode &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details weightConstant1 is used when weightFunction1=CONSTANT.
   */
  const SFFloat &getWeightConstant1() const { return _weightConstant1; }

  /**
   * Access: inputOutput.
   * @details weightConstant1 is used when weightFunction1=CONSTANT.
   */
  void setWeightConstant1(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setWeightConstant1() for range validation.
   */

  void setWeightConstant1Unchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details weightConstant2 is used when weightFunction2=CONSTANT.
   */
  const SFFloat &getWeightConstant2() const { return _weightConstant2; }

  /**
   * Access: inputOutput.
   * @details weightConstant2 is used when weightFunction2=CONSTANT.
   */
  void setWeightConstant2(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setWeightConstant2() for range validation.
   */

  void setWeightConstant2Unchecked(const SFFloat &value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details specifies 2D textures used to determine weight values when weight
   * function is set to TABLE.
   */
  const SFString &getWeightFunction1() const { return _weightFunction1; }

  /**
   * Access: inputOutput.
   * @details specifies 2D textures used to determine weight values when weight
   * function is set to TABLE.
   */
  void setWeightFunction1(const SFString &value);

  void setWeightFunction1(SFString &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details specifies 2D textures used to determine weight values when weight
   * function is set to TABLE.
   */
  const SFString &getWeightFunction2() const { return _weightFunction2; }

  /**
   * Access: inputOutput.
   * @details specifies 2D textures used to determine weight values when weight
   * function is set to TABLE.
   */
  void setWeightFunction2(const SFString &value);

  void setWeightFunction2(SFString &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The weightTransferFunction1 and weightTransferFunction2 fields
   * specify two-dimensional textures that are used to determine the weight
   * values when the weight function is set to "TABLE".
   */
  const SFNode &getWeightTransferFunction1() const {
    return _weightTransferFunction1;
  }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode"
   */
  static const std::vector<std::string> &
  acceptableWeightTransferFunction1NodeTypes();

  /**
   * Access: inputOutput.
   * @details The weightTransferFunction1 and weightTransferFunction2 fields
   * specify two-dimensional textures that are used to determine the weight
   * values when the weight function is set to "TABLE".
   */
  void setWeightTransferFunction1(const SFNode &value);

  void setWeightTransferFunction1(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The weightTransferFunction1 and weightTransferFunction2 fields
   * specify two-dimensional textures that are used to determine the weight
   * values when the weight function is set to "TABLE".
   */
  const SFNode &getWeightTransferFunction2() const {
    return _weightTransferFunction2;
  }

  /**
   * @details Permitted X3D node types: "X3DTexture2DNode"
   */
  static const std::vector<std::string> &
  acceptableWeightTransferFunction2NodeTypes();

  /**
   * Access: inputOutput.
   * @details The weightTransferFunction1 and weightTransferFunction2 fields
   * specify two-dimensional textures that are used to determine the weight
   * values when the weight function is set to "TABLE".
   */
  void setWeightTransferFunction2(const SFNode &value);

  void setWeightTransferFunction2(SFNode &&value);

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
  static void checkRangesWeightConstant1(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesWeightConstant2(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out);

private:
  static void validateWeightConstant1(const SFFloat &value);

  static void validateWeightConstant2(const SFFloat &value);

  SFNode _renderStyle;

  SFNode _voxels;

  SFFloat _weightConstant1;

  SFFloat _weightConstant2;

  SFString _weightFunction1;

  SFString _weightFunction2;

  SFNode _weightTransferFunction1;

  SFNode _weightTransferFunction2;
};

} // namespace x3d::nodes
