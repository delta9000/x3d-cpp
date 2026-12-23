#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFNode;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class LineSet
 * @brief LineSet is a geometry node that can contain a
 * Coordinate|CoordinateDouble node and optionally a Color|ColorRGBA node.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#LineSet
 */
class LineSet : public virtual X3DGeometryNode {
public:
  LineSet() noexcept;

  ~LineSet();

  static SFNode getDefaultColor();

  static SFNode getDefaultCoord();

  static SFNode getDefaultFogCoord();

  static SFNode getDefaultNormal();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Rendering"; }

  static int componentLevel() { return 1; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained FloatVertexAttribute node that can
   * specify list of per-vertex attribute information for programmable shaders.
   */
  const MFNode &getAttrib() const { return _attrib; }

  /**
   * @details Permitted X3D node types: "X3DVertexAttributeNode"
   */
  static const std::vector<std::string> &acceptableAttribNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained FloatVertexAttribute node that can
   * specify list of per-vertex attribute information for programmable shaders.
   */
  void setAttrib(const MFNode &value);

  void setAttrib(MFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained Color or ColorRGBA node that can specify
   * color values applied to corresponding vertices according to colorIndex and
   * colorPerVertex fields.
   */
  const SFNode &getColor() const { return _color; }

  /**
   * @details Permitted X3D node types: "X3DColorNode"
   */
  static const std::vector<std::string> &acceptableColorNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained Color or ColorRGBA node that can specify
   * color values applied to corresponding vertices according to colorIndex and
   * colorPerVertex fields.
   */
  void setColor(const SFNode &value);

  void setColor(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained Coordinate or CoordinateDouble node that
   * can specify a list of vertex values.
   */
  const SFNode &getCoord() const { return _coord; }

  /**
   * @details Permitted X3D node types: "X3DCoordinateNode"
   */
  static const std::vector<std::string> &acceptableCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained Coordinate or CoordinateDouble node that
   * can specify a list of vertex values.
   */
  void setCoord(const SFNode &value);

  void setCoord(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained FogCoordinate node that can specify
   * depth parameters for fog in corresponding geometry.
   */
  const SFNode &getFogCoord() const { return _fogCoord; }

  /**
   * @details Permitted X3D node types: "FogCoordinate"
   */
  static const std::vector<std::string> &acceptableFogCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained FogCoordinate node that can specify
   * depth parameters for fog in corresponding geometry.
   */
  void setFogCoord(const SFNode &value);

  void setFogCoord(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained Normal node that can specify
   * perpendicular vectors for corresponding vertices to support rendering
   * computations, applied according to the normalPerVertex field.
   */
  const SFNode &getNormal() const { return _normal; }

  /**
   * @details Permitted X3D node types: "X3DNormalNode"
   */
  static const std::vector<std::string> &acceptableNormalNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained Normal node that can specify
   * perpendicular vectors for corresponding vertices to support rendering
   * computations, applied according to the normalPerVertex field.
   */
  void setNormal(const SFNode &value);

  void setNormal(SFNode &&value);

  /**
   * MFInt32; access: inputOutput. Borrows the stored value.
   * @details vertexCount describes how many vertices are used in each
   * individual polyline segment from the Coordinate point values.
   */
  const MFInt32 &getVertexCount() const { return _vertexCount.get(); }

  /**
   * Access: inputOutput.
   * @details vertexCount describes how many vertices are used in each
   * individual polyline segment from the Coordinate point values.
   */
  void setVertexCount(const MFInt32 &value);

  void setVertexCount(MFInt32 &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setVertexCount() for range validation.
   */

  void setVertexCountUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareVertexCount(const LineSet &source) {
    _vertexCount = source._vertexCount;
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
  static void checkRangesVertexCount(const MFInt32 &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

private:
  static void validateVertexCount(const MFInt32 &value);

  MFNode _attrib;

  SFNode _color;

  SFNode _coord;

  SFNode _fogCoord;

  SFNode _normal;

  SharedField<MFInt32> _vertexCount;
};

} // namespace x3d::nodes
