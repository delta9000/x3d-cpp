#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>
#include <utility>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFVec3d;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class GeoOrigin
 * @brief GeoOrigin is deprecated and discouraged (but nevertheless allowed) in
 * X3D version 3.3. GeoOrigin is restored in X3D version 4.0 for special use on
 * devices with limited floating-point resolution.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geospatial.html#GeoOrigin
 */
class GeoOrigin : public virtual X3DNode {
public:
  GeoOrigin();

  ~GeoOrigin();

  static SFVec3d getDefaultGeoCoords();

  static MFString getDefaultGeoSystem();

  static SFBool getDefaultRotateYUp();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geoOrigin"; }

  static std::string componentName() { return "Geospatial"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3d; access: inputOutput. Borrows the stored value.
   * @details Defines absolute geographic location (and implicit local
   * coordinate frame).
   */
  const SFVec3d &getGeoCoords() const { return _geoCoords; }

  /**
   * Access: inputOutput.
   * @details Defines absolute geographic location (and implicit local
   * coordinate frame).
   */
  void setGeoCoords(const SFVec3d &value) { _geoCoords = value; }

  void setGeoCoords(SFVec3d &&value) { _geoCoords = std::move(value); }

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
  void shareGeoSystem(const GeoOrigin &source) {
    _geoSystem = source._geoSystem;
  }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details Whether to rotate coordinates of nodes using this GeoOrigin so
   * that local-up direction aligns with VRML Y axis rotateYUp false means local
   * up-direction is relative to planet surface rotateYUp true allows proper
   * operation of NavigationInfo modes FLY, WALK.
   */
  const SFBool &getRotateYUp() const { return _rotateYUp; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setRotateYUpUnchecked(const SFBool &value) { _rotateYUp = value; }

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
  SFVec3d _geoCoords;

  SharedField<MFString> _geoSystem;

  SFBool _rotateYUp;
};

} // namespace x3d::nodes
