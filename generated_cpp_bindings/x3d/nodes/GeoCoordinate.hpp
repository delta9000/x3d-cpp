#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DCoordinateNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::MFVec3d;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class GeoCoordinate
 * @brief GeoCoordinate builds geometry as a set of geographic 3D coordinates.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geospatial.html#GeoCoordinate
 */
class GeoCoordinate : public virtual X3DCoordinateNode {
public:
  GeoCoordinate();

  ~GeoCoordinate();

  static SFNode getDefaultGeoOrigin();

  static MFString getDefaultGeoSystem();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "coord"; }

  static std::string componentName() { return "Geospatial"; }

  static int componentLevel() { return 1; }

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
  void shareGeoSystem(const GeoCoordinate &source) {
    _geoSystem = source._geoSystem;
  }

  /**
   * MFVec3d; access: inputOutput. Borrows the stored value.
   * @details point contains a set of actual 3D geographic coordinates, provided
   * in geoSystem format can split strings if desired: "x1 y1 z1 x2 y2 z2" or
   * "x1 y1 z1", "x2 y2 z2".
   */
  const MFVec3d &getPoint() const { return _point.get(); }

  /**
   * Access: inputOutput.
   * @details point contains a set of actual 3D geographic coordinates, provided
   * in geoSystem format can split strings if desired: "x1 y1 z1 x2 y2 z2" or
   * "x1 y1 z1", "x2 y2 z2".
   */
  void setPoint(const MFVec3d &value);

  void setPoint(MFVec3d &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void sharePoint(const GeoCoordinate &source) { _point = source._point; }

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
  SFNode _geoOrigin;

  SharedField<MFString> _geoSystem;

  SharedField<MFVec3d> _point;
};

} // namespace x3d::nodes
