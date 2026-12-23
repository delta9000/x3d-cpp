#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFInt32;
using x3d::core::SFNode;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class ElevationGrid
 * @brief ElevationGrid is a geometry node defining a rectangular height field,
 * with default values for a 1m by 1m square at height 0.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geometry3D.html#ElevationGrid
 */
class ElevationGrid : public virtual X3DGeometryNode {
public:
  ElevationGrid() noexcept;

  ~ElevationGrid();

  static SFBool getDefaultCcw();

  static SFNode getDefaultColor();

  static SFBool getDefaultColorPerVertex();

  static SFFloat getDefaultCreaseAngle();

  static SFNode getDefaultFogCoord();

  static SFNode getDefaultNormal();

  static SFBool getDefaultNormalPerVertex();

  static SFBool getDefaultSolid();

  static SFNode getDefaultTexCoord();

  static SFInt32 getDefaultXDimension();

  static SFFloat getDefaultXSpacing();

  static SFInt32 getDefaultZDimension();

  static SFFloat getDefaultZSpacing();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Geometry3D"; }

  static int componentLevel() { return 3; }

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
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details ccw defines clockwise/counterclockwise ordering of vertex
   * coordinates, which in turn defines front/back orientation of polygon
   * normals according to Right-Hand Rule (RHR).
   */
  const SFBool &getCcw() const { return _ccw; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCcwUnchecked(const SFBool &value) { _ccw = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained Color or ColorRGBA node that can specify
   * color values applied to corresponding vertices according to colorPerVertex
   * field.
   */
  const SFNode &getColor() const { return _color; }

  /**
   * @details Permitted X3D node types: "X3DColorNode"
   */
  static const std::vector<std::string> &acceptableColorNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained Color or ColorRGBA node that can specify
   * color values applied to corresponding vertices according to colorPerVertex
   * field.
   */
  void setColor(const SFNode &value);

  void setColor(SFNode &&value);

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details Whether Color node color values are applied to each point vertex
   * (true) or per quadrilateral (false).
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
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details creaseAngle defines angle (in radians) for determining whether
   * adjacent polygons are drawn with sharp edges or smooth shading.
   */
  const SFFloat &getCreaseAngle() const { return _creaseAngle; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCreaseAngleUnchecked(const SFFloat &value) { _creaseAngle = value; }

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
   * MFFloat; access: initializeOnly. Borrows the stored value.
   * @details Grid array of height vertices with upward direction along +Y axis,
   * with xDimension rows and zDimension columns.
   */
  const MFFloat &getHeight() const { return _height.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setHeightUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareHeight(const ElevationGrid &source) { _height = source._height; }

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
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details Whether Normal node vector values are applied to each point vertex
   * (true) or per quadrilateral (false).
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
   * MFFloat; access: inputOnly.
   * @details Grid array of height vertices with upward direction along +Y axis,
   * with xDimension rows and zDimension columns. Dispatches to the handler
   * registered via setOnSet_heightHandler(); a no-op if none is set.
   */
  void onSet_height(const MFFloat &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_heightHandler(std::function<void(const MFFloat &)> handler);

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details Setting solid true means draw only one side of polygons (backface
   * culling on), setting solid false means draw both sides of polygons
   * (backface culling off).
   */
  const SFBool &getSolid() const { return _solid; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSolidUnchecked(const SFBool &value) { _solid = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained TextureCoordinate,
   * TextureCoordinateGenerator or MultiTextureCoordinate node that can specify
   * coordinates for texture mapping onto corresponding geometry.
   */
  const SFNode &getTexCoord() const { return _texCoord; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureCoordinateNode"
   */
  static const std::vector<std::string> &acceptableTexCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained TextureCoordinate,
   * TextureCoordinateGenerator or MultiTextureCoordinate node that can specify
   * coordinates for texture mapping onto corresponding geometry.
   */
  void setTexCoord(const SFNode &value);

  void setTexCoord(SFNode &&value);

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Number of elements in the height array along X direction.
   */
  const SFInt32 &getXDimension() const { return _xDimension; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setXDimensionUnchecked(const SFInt32 &value) { _xDimension = value; }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details Meters distance between grid-array vertices along X direction.
   */
  const SFFloat &getXSpacing() const { return _xSpacing; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setXSpacingUnchecked(const SFFloat &value) { _xSpacing = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Number of elements in the height array along Z direction.
   */
  const SFInt32 &getZDimension() const { return _zDimension; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setZDimensionUnchecked(const SFInt32 &value) { _zDimension = value; }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details Meters distance between grid-array vertices along Z direction.
   */
  const SFFloat &getZSpacing() const { return _zSpacing; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setZSpacingUnchecked(const SFFloat &value) { _zSpacing = value; }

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
  static void checkRangesCreaseAngle(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesXDimension(const SFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesXSpacing(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesZDimension(const SFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesZSpacing(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

private:
  MFNode _attrib;

  SFBool _ccw;

  SFNode _color;

  SFBool _colorPerVertex;

  SFFloat _creaseAngle;

  SFNode _fogCoord;

  SharedField<MFFloat> _height;

  SFNode _normal;

  SFBool _normalPerVertex;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFFloat &)> _onSet_heightHandler;

  SFBool _solid;

  SFNode _texCoord;

  SFInt32 _xDimension;

  SFFloat _xSpacing;

  SFInt32 _zDimension;

  SFFloat _zSpacing;
};

} // namespace x3d::nodes
