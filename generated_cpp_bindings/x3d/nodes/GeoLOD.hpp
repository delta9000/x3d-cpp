#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFInt32;
using x3d::core::SFNode;
using x3d::core::SFVec3d;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class GeoLOD
 * @brief Note that MFNode rootNode field can contain multiple nodes and has
 * accessType inputOutput. Meanwhile MFNode children field is outputOnly, unlike
 * other X3DGroupingNode exemplars.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geospatial.html#GeoLOD
 */
class GeoLOD : public virtual X3DChildNode, public virtual X3DBoundedObject {
public:
  GeoLOD();

  ~GeoLOD();

  static SFVec3d getDefaultCenter();

  static SFNode getDefaultGeoOrigin();

  static MFString getDefaultGeoSystem();

  static SFFloat getDefaultRange();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Geospatial"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3d; access: initializeOnly. Borrows the stored value.
   * @details Viewer range from geographic-coordinates center triggers quadtree
   * loading/unloading.
   */
  const SFVec3d &getCenter() const { return _center; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCenterUnchecked(const SFVec3d &value) { _center = value; }

  /**
   * MFString; access: initializeOnly. Borrows the stored value.
   * @details quadtree geometry loaded when viewer is within range.
   */
  const MFString &getChild1Url() const { return _child1Url.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setChild1UrlUnchecked(const MFString &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareChild1Url(const GeoLOD &source) { _child1Url = source._child1Url; }

  /**
   * MFString; access: initializeOnly. Borrows the stored value.
   * @details quadtree geometry loaded when viewer is within range.
   */
  const MFString &getChild2Url() const { return _child2Url.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setChild2UrlUnchecked(const MFString &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareChild2Url(const GeoLOD &source) { _child2Url = source._child2Url; }

  /**
   * MFString; access: initializeOnly. Borrows the stored value.
   * @details quadtree geometry loaded when viewer is within range.
   */
  const MFString &getChild3Url() const { return _child3Url.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setChild3UrlUnchecked(const MFString &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareChild3Url(const GeoLOD &source) { _child3Url = source._child3Url; }

  /**
   * MFString; access: initializeOnly. Borrows the stored value.
   * @details quadtree geometry loaded when viewer is within range.
   */
  const MFString &getChild4Url() const { return _child4Url.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setChild4UrlUnchecked(const MFString &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareChild4Url(const GeoLOD &source) { _child4Url = source._child4Url; }

  /**
   * MFNode; access: outputOnly. Borrows the stored value.
   * @details The outputOnly children field exposes a portion of the scene graph
   * for the currently loaded set of nodes.
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details The outputOnly children field exposes a portion of the scene graph
   * for the currently loaded set of nodes.
   */
  void emitChildren(const MFNode &value);

  /**
   * @details Permitted X3D node types: "X3DChildNode"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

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
  void shareGeoSystem(const GeoLOD &source) { _geoSystem = source._geoSystem; }

  /**
   * SFInt32; access: outputOnly. Borrows the stored value.
   * @details Output event that reports when the new children outputOnly event
   * is generated, with value 0 or 1, where 0 indicates the rootNode field and 1
   * indicates the nodes specified by the child1Url, child2Url, child3Url, and
   * child4Url fields.
   */
  const SFInt32 &getLevel_changed() const { return _level_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Output event that reports when the new children outputOnly event
   * is generated, with value 0 or 1, where 0 indicates the rootNode field and 1
   * indicates the nodes specified by the child1Url, child2Url, child3Url, and
   * child4Url fields.
   */
  void emitLevel_changed(const SFInt32 &value) { _level_changed = value; }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details Viewer range from geographic-coordinates center triggers quadtree
   * loading/unloading.
   */
  const SFFloat &getRange() const { return _range; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setRangeUnchecked(const SFFloat &value) { _range = value; }

  /**
   * MFNode; access: initializeOnly. Borrows the stored value.
   * @details Geometry for the root tile.
   */
  const MFNode &getRootNode() const { return _rootNode; }

  /**
   * @details Permitted X3D node types: "X3DChildNode"
   */
  static const std::vector<std::string> &acceptableRootNodeNodeTypes();

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setRootNodeUnchecked(const MFNode &value);

  /**
   * MFString; access: initializeOnly. Borrows the stored value.
   * @details url for scene providing geometry for the root tile.
   */
  const MFString &getRootUrl() const { return _rootUrl.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setRootUrlUnchecked(const MFString &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareRootUrl(const GeoLOD &source) { _rootUrl = source._rootUrl; }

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
  static void checkRangesRange(const SFFloat &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

private:
  SFVec3d _center;

  SharedField<MFString> _child1Url;

  SharedField<MFString> _child2Url;

  SharedField<MFString> _child3Url;

  SharedField<MFString> _child4Url;

  MFNode _children;

  SFNode _geoOrigin;

  SharedField<MFString> _geoSystem;

  SFInt32 _level_changed;

  SFFloat _range;

  MFNode _rootNode;

  SharedField<MFString> _rootUrl;
};

} // namespace x3d::nodes
