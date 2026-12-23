#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DInterpolatorNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::MFVec3d;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::SFVec3d;
using x3d::core::SFVec3f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class GeoPositionInterpolator
 * @brief GeoPositionInterpolator animates objects within a geographic
 * coordinate system.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geospatial.html#GeoPositionInterpolator
 */
class GeoPositionInterpolator : public virtual X3DInterpolatorNode {
public:
  GeoPositionInterpolator();

  ~GeoPositionInterpolator();

  static SFNode getDefaultGeoOrigin();

  static MFString getDefaultGeoSystem();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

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
  void shareGeoSystem(const GeoPositionInterpolator &source) {
    _geoSystem = source._geoSystem;
  }

  /**
   * SFVec3d; access: outputOnly. Borrows the stored value.
   * @details interpolated coordinate in the geographic coordinate system
   * specified by geoSystem Hint: X3D for Advanced Modeling (X3D4AM) slideset
   * https://x3dgraphics.
   */
  const SFVec3d &getGeovalue_changed() const { return _geovalue_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details interpolated coordinate in the geographic coordinate system
   * specified by geoSystem Hint: X3D for Advanced Modeling (X3D4AM) slideset
   * https://x3dgraphics.
   */
  void emitGeovalue_changed(const SFVec3d &value) { _geovalue_changed = value; }

  /**
   * MFVec3d; access: inputOutput. Borrows the stored value.
   * @details Output values for linear interpolation, each corresponding to an
   * input-fraction value in the key array.
   */
  const MFVec3d &getKeyValue() const { return _keyValue.get(); }

  /**
   * Access: inputOutput.
   * @details Output values for linear interpolation, each corresponding to an
   * input-fraction value in the key array.
   */
  void setKeyValue(const MFVec3d &value);

  void setKeyValue(MFVec3d &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareKeyValue(const GeoPositionInterpolator &source) {
    _keyValue = source._keyValue;
  }

  /**
   * SFVec3f; access: outputOnly. Borrows the stored value.
   * @details Linearly interpolated output value determined by current key time
   * and corresponding keyValue pair.
   */
  const SFVec3f &getValue_changed() const { return _value_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Linearly interpolated output value determined by current key time
   * and corresponding keyValue pair.
   */
  void emitValue_changed(const SFVec3f &value) { _value_changed = value; }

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

  SFVec3d _geovalue_changed;

  SharedField<MFVec3d> _keyValue;

  SFVec3f _value_changed;
};

} // namespace x3d::nodes
