#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class X3DComposedGeometryNode
 * @brief Composed geometry nodes produce renderable geometry, can contain Color
 * Coordinate Normal TextureCoordinate, and are contained by a Shape node.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#X3DComposedGeometryNode
 */
class X3DComposedGeometryNode : public virtual X3DGeometryNode {
public:
  X3DComposedGeometryNode() noexcept;

  virtual ~X3DComposedGeometryNode();

  static SFBool getDefaultCcw();

  static SFNode getDefaultColor();

  static SFBool getDefaultColorPerVertex();

  static SFNode getDefaultCoord();

  static SFNode getDefaultFogCoord();

  static SFNode getDefaultNormal();

  static SFBool getDefaultNormalPerVertex();

  static SFBool getDefaultSolid();

  static SFNode getDefaultTangent();

  static SFNode getDefaultTexCoord();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Rendering"; }

  static int componentLevel() { return 1; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFNode &getAttrib() const { return _attrib; }

  /**
   * @details Permitted X3D node types: "X3DVertexAttributeNode"
   */
  static const std::vector<std::string> &acceptableAttribNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setAttrib(const MFNode &value);

  void setAttrib(MFNode &&value);

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getCcw() const { return _ccw; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCcwUnchecked(const SFBool &value) { _ccw = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getColor() const { return _color; }

  /**
   * @details Permitted X3D node types: "X3DColorNode"
   */
  static const std::vector<std::string> &acceptableColorNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setColor(const SFNode &value);

  void setColor(SFNode &&value);

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getColorPerVertex() const { return _colorPerVertex; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setColorPerVertexUnchecked(const SFBool &value) {
    _colorPerVertex = value;
  }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getCoord() const { return _coord; }

  /**
   * @details Permitted X3D node types: "X3DCoordinateNode"
   */
  static const std::vector<std::string> &acceptableCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setCoord(const SFNode &value);

  void setCoord(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getFogCoord() const { return _fogCoord; }

  /**
   * @details Permitted X3D node types: "FogCoordinate"
   */
  static const std::vector<std::string> &acceptableFogCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setFogCoord(const SFNode &value);

  void setFogCoord(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getNormal() const { return _normal; }

  /**
   * @details Permitted X3D node types: "X3DNormalNode"
   */
  static const std::vector<std::string> &acceptableNormalNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setNormal(const SFNode &value);

  void setNormal(SFNode &&value);

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getNormalPerVertex() const { return _normalPerVertex; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setNormalPerVertexUnchecked(const SFBool &value) {
    _normalPerVertex = value;
  }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getSolid() const { return _solid; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSolidUnchecked(const SFBool &value) { _solid = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getTangent() const { return _tangent; }

  /**
   * @details Permitted X3D node types: "X3DTangentNode"
   */
  static const std::vector<std::string> &acceptableTangentNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setTangent(const SFNode &value);

  void setTangent(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getTexCoord() const { return _texCoord; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureCoordinateNode",
   * "MultiTextureCoordinate"
   */
  static const std::vector<std::string> &acceptableTexCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setTexCoord(const SFNode &value);

  void setTexCoord(SFNode &&value);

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

  SFBool _ccw;

  SFNode _color;

  SFBool _colorPerVertex;

  SFNode _coord;

  SFNode _fogCoord;

  SFNode _normal;

  SFBool _normalPerVertex;

  SFBool _solid;

  SFNode _tangent;

  SFNode _texCoord;
};

} // namespace x3d::nodes
