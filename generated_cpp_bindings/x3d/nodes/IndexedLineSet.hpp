#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFNode;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class IndexedLineSet
 * @brief IndexedLineSet defines polyline segments using index lists
 * corresponding to vertex coordinates.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#IndexedLineSet
 */
class IndexedLineSet : public virtual X3DGeometryNode {
public:
  IndexedLineSet() noexcept;

  ~IndexedLineSet();

  static SFNode getDefaultColor();

  static SFBool getDefaultColorPerVertex();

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
   * MFInt32; access: initializeOnly. Borrows the stored value.
   * @details colorIndex values define the order in which Color|ColorRGBA values
   * are applied to polygons (or vertices), interspersed by -1 if
   * colorlPerVertex=true.
   */
  const MFInt32 &getColorIndex() const { return _colorIndex.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setColorIndexUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareColorIndex(const IndexedLineSet &source) {
    _colorIndex = source._colorIndex;
  }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details Whether Color node color values are applied to each point vertex
   * (true) or per polyline (false).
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
   * MFInt32; access: initializeOnly. Borrows the stored value.
   * @details coordIndex indices provide the order in which coordinates are
   * applied to construct each polygon face.
   */
  const MFInt32 &getCoordIndex() const { return _coordIndex.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCoordIndexUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareCoordIndex(const IndexedLineSet &source) {
    _coordIndex = source._coordIndex;
  }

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
   * MFInt32; access: inputOnly.
   * @details colorIndex values define the order in which Color|ColorRGBA values
   * are applied to polygons (or vertices), interspersed by -1 if
   * colorlPerVertex=true. Dispatches to the handler registered via
   * setOnSet_colorIndexHandler(); a no-op if none is set.
   */
  void onSet_colorIndex(const MFInt32 &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_colorIndexHandler(std::function<void(const MFInt32 &)> handler);

  /**
   * MFInt32; access: inputOnly.
   * @details coordIndex indices provide the order in which coordinates are
   * applied to construct each polyline. Dispatches to the handler registered
   * via setOnSet_coordIndexHandler(); a no-op if none is set.
   */
  void onSet_coordIndex(const MFInt32 &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_coordIndexHandler(std::function<void(const MFInt32 &)> handler);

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
  static void checkRangesColorIndex(const MFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesCoordIndex(const MFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

private:
  MFNode _attrib;

  SFNode _color;

  SharedField<MFInt32> _colorIndex;

  SFBool _colorPerVertex;

  SFNode _coord;

  SharedField<MFInt32> _coordIndex;

  SFNode _fogCoord;

  SFNode _normal;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFInt32 &)> _onSet_colorIndexHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFInt32 &)> _onSet_coordIndexHandler;
};

} // namespace x3d::nodes
