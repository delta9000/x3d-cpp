#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class PointSet
 * @brief PointSet is a node that contains a set of colored 3D points,
 * represented by contained Color|ColorRGBA and Coordinate|CoordinateDouble
 * nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#PointSet
 */
class PointSet : public virtual X3DGeometryNode {
public:
  PointSet() noexcept;

  ~PointSet();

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
   * computations.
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
   * computations.
   */
  void setNormal(const SFNode &value);

  void setNormal(SFNode &&value);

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
  MFNode _attrib;

  SFNode _color;

  SFNode _coord;

  SFNode _fogCoord;

  SFNode _normal;
};

} // namespace x3d::nodes
