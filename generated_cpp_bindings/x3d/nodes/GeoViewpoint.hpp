#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SFVec3d;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class GeoViewpoint
 * @brief GeoViewpoint specifies viewpoints using geographic coordinates.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geospatial.html#GeoViewpoint
 */
class GeoViewpoint : public virtual X3DViewpointNode {
public:
  GeoViewpoint();

  ~GeoViewpoint();

  static SFVec3d getDefaultCenterOfRotation();

  static SFFloat getDefaultFieldOfView();

  static SFNode getDefaultGeoOrigin();

  static MFString getDefaultGeoSystem();

  static SFVec3d getDefaultPosition();

  static SFFloat getDefaultSpeedFactor();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Geospatial"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3d; access: inputOutput. Borrows the stored value.
   * @details centerOfRotation specifies center point about which to rotate
   * user's eyepoint when in EXAMINE or LOOKAT mode.
   */
  const SFVec3d &getCenterOfRotation() const { return _centerOfRotation; }

  /**
   * Access: inputOutput.
   * @details centerOfRotation specifies center point about which to rotate
   * user's eyepoint when in EXAMINE or LOOKAT mode.
   */
  void setCenterOfRotation(const SFVec3d &value) { _centerOfRotation = value; }

  void setCenterOfRotation(SFVec3d &&value) {
    _centerOfRotation = std::move(value);
  }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Preferred minimum viewing angle from this viewpoint in radians,
   * providing minimum height or minimum width (whichever is smaller).
   */
  const SFFloat &getFieldOfView() const { return _fieldOfView; }

  /**
   * Access: inputOutput.
   * @details Preferred minimum viewing angle from this viewpoint in radians,
   * providing minimum height or minimum width (whichever is smaller).
   */
  void setFieldOfView(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFieldOfView() for range validation.
   */

  void setFieldOfViewUnchecked(const SFFloat &value);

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
  void shareGeoSystem(const GeoViewpoint &source) {
    _geoSystem = source._geoSystem;
  }

  /**
   * SFVec3d; access: inputOutput. Borrows the stored value.
   * @details position relative to local georeferenced coordinate system, in
   * proper format.
   */
  const SFVec3d &getPosition() const { return _position; }

  /**
   * Access: inputOutput.
   * @details position relative to local georeferenced coordinate system, in
   * proper format.
   */
  void setPosition(const SFVec3d &value) { _position = value; }

  void setPosition(SFVec3d &&value) { _position = std::move(value); }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details speedFactor is a multiplier to modify the original elevation-based
   * speed that is set automatically by the browser.
   */
  const SFFloat &getSpeedFactor() const { return _speedFactor; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSpeedFactorUnchecked(const SFFloat &value) { _speedFactor = value; }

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
  static void checkRangesFieldOfView(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSpeedFactor(const SFFloat &value,
                                     const std::string &nodeType,
                                     const std::string &defName,
                                     std::vector<RangeDiagnostic> &out);

private:
  static void validateFieldOfView(const SFFloat &value);

  SFVec3d _centerOfRotation;

  SFFloat _fieldOfView;

  SFNode _geoOrigin;

  SharedField<MFString> _geoSystem;

  SFVec3d _position;

  SFFloat _speedFactor;
};

} // namespace x3d::nodes
