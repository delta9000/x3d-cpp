#pragma once

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <any>
#include <functional>
#include <stdexcept>

#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DChildNode.hpp"

#include "x3d/nodes/X3DBoundedObject.hpp"

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::X3DVersion;

/**
 * @class NurbsSet
 * @brief NurbsSet collects a set of NurbsSurface nodes into a common group and
 * treats NurbsSurface set as a unit during tessellation, thereby enforcing
 * tessellation continuity along borders.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#NurbsSet
 */
class NurbsSet : public virtual X3DChildNode, public virtual X3DBoundedObject {
public:
  NurbsSet() { X3DBoundedObject::setBboxDisplay(true); }

  ~NurbsSet() = default;

  static SFFloat getDefaultTessellationScale() { return 1.0f; }

  static SFBool getDefaultBboxDisplay() { return true; }

  static std::string getContainerFieldType() { return "xs:NMTOKEN"; }

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 2; }

  /**
   * @details Permitted X3D node types: X3DParametricGeometryNode
   */
  static const std::vector<std::string> &acceptableAddGeometryNodeTypes() {
    static const std::vector<std::string> types = {"X3DParametricGeometryNode"};
    return types;
  }

  /**
   * MFNode; access: inputOnly.
   * @details
   *          Dispatches to the handler registered via
   * setOnAddGeometryHandler(); a no-op if none is set.
   */
  void onAddGeometry(const MFNode &value) {
    if (_onAddGeometryHandler)
      _onAddGeometryHandler(value);
  }

  /**
   * Replaces the prior event callback.
   */
  void setOnAddGeometryHandler(std::function<void(const MFNode &)> handler) {
    _onAddGeometryHandler = std::move(handler);
  }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details The children form a closed loop with first point of first child
   * repeated as last point of last child, and the last point of a segment
   * repeated as first point of the consecutive one.
   */
  const MFNode &getGeometry() const { return _geometry; }

  /**
   * @details Permitted X3D node types: X3DParametricGeometryNode
   */
  static const std::vector<std::string> &acceptableGeometryNodeTypes() {
    static const std::vector<std::string> types = {"X3DParametricGeometryNode"};
    return types;
  }

  /**
   * Access: inputOutput.
   * @details The children form a closed loop with first point of first child
   * repeated as last point of last child, and the last point of a segment
   * repeated as first point of the consecutive one.
   */
  void setGeometry(const MFNode &value) { _geometry = value; }

  void setGeometry(MFNode &&value) { _geometry = std::move(value); }

  /**
   * @details Permitted X3D node types: X3DParametricGeometryNode
   */
  static const std::vector<std::string> &acceptableRemoveGeometryNodeTypes() {
    static const std::vector<std::string> types = {"X3DParametricGeometryNode"};
    return types;
  }

  /**
   * MFNode; access: inputOnly.
   * @details
   *          Dispatches to the handler registered via
   * setOnRemoveGeometryHandler(); a no-op if none is set.
   */
  void onRemoveGeometry(const MFNode &value) {
    if (_onRemoveGeometryHandler)
      _onRemoveGeometryHandler(value);
  }

  /**
   * Replaces the prior event callback.
   */
  void setOnRemoveGeometryHandler(std::function<void(const MFNode &)> handler) {
    _onRemoveGeometryHandler = std::move(handler);
  }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details scale for surface tessellation in children NurbsSurface nodes.
   */
  const SFFloat &getTessellationScale() const { return _tessellationScale; }

  /**
   * Access: inputOutput.
   * @details scale for surface tessellation in children NurbsSurface nodes.
   */
  void setTessellationScale(const SFFloat &value) {

    validateTessellationScale(value);

    _tessellationScale = value;
  }

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setTessellationScale() for range validation.
   */
  void setTessellationScaleUnchecked(const SFFloat &value) {
    _tessellationScale = value;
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

  void validateRanges(std::vector<RangeDiagnostic> &out) const override;

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesTessellationScale(const SFFloat &value,
                                           const std::string &nodeType,
                                           const std::string &defName,
                                           std::vector<RangeDiagnostic> &out);

private:
  static void validateTessellationScale(const SFFloat &value) {

    if (value <= 0.0f)
      throw std::out_of_range(
          "tessellationScale not above exclusive minimum of 0");
  }

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFNode &)> _onAddGeometryHandler{};

  MFNode _geometry{};

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFNode &)> _onRemoveGeometryHandler{};

  SFFloat _tessellationScale{1.0f};
};

} // namespace x3d::nodes
