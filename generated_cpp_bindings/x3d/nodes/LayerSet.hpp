#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFInt32;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class LayerSet
 * @brief LayerSet defines a list of layers and a rendering order.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/layering.html#LayerSet
 */
class LayerSet : public virtual X3DNode {
public:
  LayerSet();

  ~LayerSet();

  static SFInt32 getDefaultActiveLayer();

  static MFInt32 getDefaultOrder();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Layering"; }

  static int componentLevel() { return 1; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details activeLayer field specifies the layer in which navigation takes
   * place.
   */
  const SFInt32 &getActiveLayer() const { return _activeLayer; }

  /**
   * Access: inputOutput.
   * @details activeLayer field specifies the layer in which navigation takes
   * place.
   */
  void setActiveLayer(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setActiveLayer() for range validation.
   */

  void setActiveLayerUnchecked(const SFInt32 &value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details The layers list defines a list of Layer nodes that contain the
   * constituent parts of the scene.
   */
  const MFNode &getLayers() const { return _layers; }

  /**
   * @details Permitted X3D node types: "X3DLayerNode"
   */
  static const std::vector<std::string> &acceptableLayersNodeTypes();

  /**
   * Access: inputOutput.
   * @details The layers list defines a list of Layer nodes that contain the
   * constituent parts of the scene.
   */
  void setLayers(const MFNode &value);

  void setLayers(MFNode &&value);

  /**
   * MFInt32; access: inputOutput. Borrows the stored value.
   * @details The order list defines the order in which layers are rendered.
   */
  const MFInt32 &getOrder() const { return _order.get(); }

  /**
   * Access: inputOutput.
   * @details The order list defines the order in which layers are rendered.
   */
  void setOrder(const MFInt32 &value);

  void setOrder(MFInt32 &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setOrder() for range validation.
   */

  void setOrderUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareOrder(const LayerSet &source) { _order = source._order; }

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
  static void checkRangesActiveLayer(const SFInt32 &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesOrder(const MFInt32 &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

private:
  static void validateActiveLayer(const SFInt32 &value);

  static void validateOrder(const MFInt32 &value);

  SFInt32 _activeLayer;

  MFNode _layers;

  SharedField<MFInt32> _order;
};

} // namespace x3d::nodes
