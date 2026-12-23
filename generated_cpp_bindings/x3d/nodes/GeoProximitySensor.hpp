#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DEnvironmentalSensorNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFNode;
using x3d::core::SFRotation;
using x3d::core::SFTime;
using x3d::core::SFVec3d;
using x3d::core::SFVec3f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class GeoProximitySensor
 * @brief GeoProximitySensor generates events when the viewer enters, exits and
 * moves within a region of space (defined by a box).
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geospatial.html#GeoProximitySensor
 */
class GeoProximitySensor : public virtual X3DEnvironmentalSensorNode {
public:
  GeoProximitySensor();

  ~GeoProximitySensor();

  static SFVec3d getDefaultCenter();

  static SFVec3d getDefaultGeoCenter();

  static SFNode getDefaultGeoOrigin();

  static MFString getDefaultGeoSystem();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Geospatial"; }

  static int componentLevel() { return 2; }

  /**
   * SFVec3d; access: inputOutput. Borrows the stored value.
   * @details Position offset from origin of local coordinate system.
   */
  const SFVec3d &getCenter() const { return _center; }

  /**
   * Access: inputOutput.
   * @details Position offset from origin of local coordinate system.
   */
  void setCenter(const SFVec3d &value) { _center = value; }

  void setCenter(SFVec3d &&value) { _center = std::move(value); }

  /**
   * SFVec3f; access: outputOnly. Borrows the stored value.
   * @details Sends changed centerOfRotation values, likely caused by user
   * interaction.
   */
  const SFVec3f &getCenterOfRotation_changed() const {
    return _centerOfRotation_changed;
  }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Sends changed centerOfRotation values, likely caused by user
   * interaction.
   */
  void emitCenterOfRotation_changed(const SFVec3f &value) {
    _centerOfRotation_changed = value;
  }

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details Time event generated when user's camera enters the box.
   */
  const SFTime &getEnterTime() const { return _enterTime; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Time event generated when user's camera enters the box.
   */
  void emitEnterTime(const SFTime &value) { _enterTime = value; }

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details Time event generated when user's camera exits the box.
   */
  const SFTime &getExitTime() const { return _exitTime; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Time event generated when user's camera exits the box.
   */
  void emitExitTime(const SFTime &value) { _exitTime = value; }

  /**
   * SFVec3d; access: inputOutput. Borrows the stored value.
   * @details Position offset from origin of local coordinate system.
   */
  const SFVec3d &getGeoCenter() const { return _geoCenter; }

  /**
   * Access: inputOutput.
   * @details Position offset from origin of local coordinate system.
   */
  void setGeoCenter(const SFVec3d &value) { _geoCenter = value; }

  void setGeoCenter(SFVec3d &&value) { _geoCenter = std::move(value); }

  /**
   * SFVec3d; access: outputOnly. Borrows the stored value.
   * @details Sends geospatial coordinates of viewer's position corresponding to
   * world position returned by position_changed.
   */
  const SFVec3d &getGeoCoord_changed() const { return _geoCoord_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Sends geospatial coordinates of viewer's position corresponding to
   * world position returned by position_changed.
   */
  void emitGeoCoord_changed(const SFVec3d &value) { _geoCoord_changed = value; }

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
  void shareGeoSystem(const GeoProximitySensor &source) {
    _geoSystem = source._geoSystem;
  }

  /**
   * SFRotation; access: outputOnly. Borrows the stored value.
   * @details Sends rotation event relative to center.
   */
  const SFRotation &getOrientation_changed() const {
    return _orientation_changed;
  }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Sends rotation event relative to center.
   */
  void emitOrientation_changed(const SFRotation &value) {
    _orientation_changed = value;
  }

  /**
   * SFVec3f; access: outputOnly. Borrows the stored value.
   * @details Sends translation event relative to center.
   */
  const SFVec3f &getPosition_changed() const { return _position_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Sends translation event relative to center.
   */
  void emitPosition_changed(const SFVec3f &value) { _position_changed = value; }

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
  SFVec3d _center;

  SFVec3f _centerOfRotation_changed;

  SFTime _enterTime;

  SFTime _exitTime;

  SFVec3d _geoCenter;

  SFVec3d _geoCoord_changed;

  SFNode _geoOrigin;

  SharedField<MFString> _geoSystem;

  SFRotation _orientation_changed;

  SFVec3f _position_changed;
};

} // namespace x3d::nodes
