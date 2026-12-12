#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNurbsSurfaceGeometryNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::X3DVersion;

/**
 * @class NurbsTrimmedSurface
 * @brief NurbsTrimmedSurface generates texture coordinates from a Non-Uniform
 * Rational B-Spline (NURBS) surface.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#NurbsTrimmedSurface
 */
class NurbsTrimmedSurface : public virtual X3DNurbsSurfaceGeometryNode {
public:
  NurbsTrimmedSurface() noexcept;

  ~NurbsTrimmedSurface();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 4; }

  /**
   * @details Permitted X3D node types: "Contour2D"
   */
  static const std::vector<std::string> &
  acceptableAddTrimmingContourNodeTypes();

  /**
   * MFNode; access: inputOnly.
   * @details
   *          Dispatches to the handler registered via
   * setOnAddTrimmingContourHandler(); a no-op if none is set.
   */
  void onAddTrimmingContour(const MFNode &value);

  /**
   * Replaces the prior event callback.
   */
  void
  setOnAddTrimmingContourHandler(std::function<void(const MFNode &)> handler);

  /**
   * @details Permitted X3D node types: "Contour2D"
   */
  static const std::vector<std::string> &
  acceptableRemoveTrimmingContourNodeTypes();

  /**
   * MFNode; access: inputOnly.
   * @details
   *          Dispatches to the handler registered via
   * setOnRemoveTrimmingContourHandler(); a no-op if none is set.
   */
  void onRemoveTrimmingContour(const MFNode &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnRemoveTrimmingContourHandler(
      std::function<void(const MFNode &)> handler);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details A set of Contour2D nodes are used as trimming loops.
   */
  const MFNode &getTrimmingContour() const { return _trimmingContour; }

  /**
   * @details Permitted X3D node types: "Contour2D"
   */
  static const std::vector<std::string> &acceptableTrimmingContourNodeTypes();

  /**
   * Access: inputOutput.
   * @details A set of Contour2D nodes are used as trimming loops.
   */
  void setTrimmingContour(const MFNode &value);

  void setTrimmingContour(MFNode &&value);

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
  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFNode &)> _onAddTrimmingContourHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFNode &)> _onRemoveTrimmingContourHandler;

  MFNode _trimmingContour;
};

} // namespace x3d::nodes
