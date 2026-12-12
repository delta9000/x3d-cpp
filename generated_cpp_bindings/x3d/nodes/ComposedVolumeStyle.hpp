#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DComposableVolumeRenderStyleNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::X3DVersion;

/**
 * @class ComposedVolumeStyle
 * @brief ComposedVolumeStyle allows compositing multiple rendering styles into
 * single rendering pass.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/volume.html#ComposedVolumeStyle
 */
class ComposedVolumeStyle : public virtual X3DComposableVolumeRenderStyleNode {
public:
  ComposedVolumeStyle() noexcept;

  ~ComposedVolumeStyle();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "renderStyle"; }

  static std::string componentName() { return "VolumeRendering"; }

  static int componentLevel() { return 2; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details List of contributing rendering style nodes or node references that
   * can be applied to the object.
   */
  const MFNode &getRenderStyle() const { return _renderStyle; }

  /**
   * @details Permitted X3D node types: "X3DComposableVolumeRenderStyleNode"
   */
  static const std::vector<std::string> &acceptableRenderStyleNodeTypes();

  /**
   * Access: inputOutput.
   * @details List of contributing rendering style nodes or node references that
   * can be applied to the object.
   */
  void setRenderStyle(const MFNode &value);

  void setRenderStyle(MFNode &&value);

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
  MFNode _renderStyle;
};

} // namespace x3d::nodes
