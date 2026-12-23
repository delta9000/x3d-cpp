#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFDouble;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFDouble;
using x3d::core::SFFloat;
using x3d::core::SFInt32;
using x3d::core::SFNode;
using x3d::core::SFVec3d;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class GeoElevationGrid
 * @brief GeoElevationGrid is a geometry node defining a rectangular height
 * field, with default values for a 1m by 1m square at height 0.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geospatial.html#GeoElevationGrid
 */
class GeoElevationGrid : public virtual X3DGeometryNode {
public:
  GeoElevationGrid();

  ~GeoElevationGrid();

  static SFBool getDefaultCcw();

  static SFNode getDefaultColor();

  static SFBool getDefaultColorPerVertex();

  static SFDouble getDefaultCreaseAngle();

  static SFVec3d getDefaultGeoGridOrigin();

  static SFNode getDefaultGeoOrigin();

  static MFString getDefaultGeoSystem();

  static MFDouble getDefaultHeight();

  static SFNode getDefaultNormal();

  static SFBool getDefaultNormalPerVertex();

  static SFBool getDefaultSolid();

  static SFNode getDefaultTexCoord();

  static SFInt32 getDefaultXDimension();

  static SFDouble getDefaultXSpacing();

  static SFFloat getDefaultYScale();

  static SFInt32 getDefaultZDimension();

  static SFDouble getDefaultZSpacing();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Geospatial"; }

  static int componentLevel() { return 1; }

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
   * SFDouble; access: initializeOnly. Borrows the stored value.
   * @details creaseAngle defines angle (in radians) for determining whether
   * adjacent polygons are drawn with sharp edges or smooth shading.
   */
  const SFDouble &getCreaseAngle() const { return _creaseAngle; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCreaseAngleUnchecked(const SFDouble &value) { _creaseAngle = value; }

  /**
   * SFVec3d; access: initializeOnly. Borrows the stored value.
   * @details Geographic coordinate for southwest (lower-left) corner of height
   * dataset.
   */
  const SFVec3d &getGeoGridOrigin() const { return _geoGridOrigin; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setGeoGridOriginUnchecked(const SFVec3d &value) {
    _geoGridOrigin = value;
  }

  /**
   * SFNode; access: initializeOnly. Borrows the stored value.
   * @details Optional single contained GeoOrigin node that can specify a local
   * coordinate frame for extended precision.
   */
  const SFNode &getGeoOrigin() const { return _geoOrigin; }

  /**
   * @details Permitted X3D node types: "GeoOrigin"
   */
  static const std::vector<std::string> &acceptableGeoOriginNodeTypes();

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setGeoOriginUnchecked(const SFNode &value);

  /**
   * MFString; access: initializeOnly. Borrows the stored value.
   * @details Identifies spatial reference frame: Geodetic (GD), Geocentric
   * (GC), Universal Transverse Mercator (UTM).
   */
  const MFString &getGeoSystem() const { return _geoSystem.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setGeoSystemUnchecked(const MFString &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareGeoSystem(const GeoElevationGrid &source) {
    _geoSystem = source._geoSystem;
  }

  /**
   * MFDouble; access: initializeOnly. Borrows the stored value.
   * @details Contains xDimension rows * zDimension columns floating-point
   * values for elevation above ellipsoid.
   */
  const MFDouble &getHeight() const { return _height.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setHeightUnchecked(const MFDouble &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareHeight(const GeoElevationGrid &source) { _height = source._height; }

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
   * MFDouble; access: inputOnly.
   * @details Contains xDimension rows * zDimension columns floating-point
   * values for elevation above ellipsoid. Dispatches to the handler registered
   * via setOnSet_heightHandler(); a no-op if none is set.
   */
  void onSet_height(const MFDouble &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_heightHandler(std::function<void(const MFDouble &)> handler);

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
   * @details Number of elements in the height array along east-west X
   * direction.
   */
  const SFInt32 &getXDimension() const { return _xDimension; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setXDimensionUnchecked(const SFInt32 &value) { _xDimension = value; }

  /**
   * SFDouble; access: initializeOnly. Borrows the stored value.
   * @details Distance between grid-array vertices along east-west X direction.
   */
  const SFDouble &getXSpacing() const { return _xSpacing; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setXSpacingUnchecked(const SFDouble &value) { _xSpacing = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Vertical exaggeration of displayed data produced from the height
   * array.
   */
  const SFFloat &getYScale() const { return _yScale; }

  /**
   * Access: inputOutput.
   * @details Vertical exaggeration of displayed data produced from the height
   * array.
   */
  void setYScale(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setYScale() for range validation.
   */

  void setYScaleUnchecked(const SFFloat &value);

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Number of elements in the height array along north-south Z
   * direction.
   */
  const SFInt32 &getZDimension() const { return _zDimension; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setZDimensionUnchecked(const SFInt32 &value) { _zDimension = value; }

  /**
   * SFDouble; access: initializeOnly. Borrows the stored value.
   * @details Distance between grid-array vertices along north-south Z
   * direction.
   */
  const SFDouble &getZSpacing() const { return _zSpacing; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setZSpacingUnchecked(const SFDouble &value) { _zSpacing = value; }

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
  static void checkRangesCreaseAngle(const SFDouble &value,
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
  static void checkRangesXSpacing(const SFDouble &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesYScale(const SFFloat &value,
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
  static void checkRangesZSpacing(const SFDouble &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

private:
  static void validateYScale(const SFFloat &value);

  SFBool _ccw;

  SFNode _color;

  SFBool _colorPerVertex;

  SFDouble _creaseAngle;

  SFVec3d _geoGridOrigin;

  SFNode _geoOrigin;

  SharedField<MFString> _geoSystem;

  SharedField<MFDouble> _height;

  SFNode _normal;

  SFBool _normalPerVertex;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFDouble &)> _onSet_heightHandler;

  SFBool _solid;

  SFNode _texCoord;

  SFInt32 _xDimension;

  SFDouble _xSpacing;

  SFFloat _yScale;

  SFInt32 _zDimension;

  SFDouble _zSpacing;
};

} // namespace x3d::nodes
