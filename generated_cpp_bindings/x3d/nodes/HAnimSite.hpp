#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFInt32;
using x3d::core::SFNode;
using x3d::core::SFRotation;
using x3d::core::SFString;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class HAnimSite
 * @brief An HAnimSite node serves three purposes: (a) define an "end effector"
 * location which can be used by an inverse kinematics system, (b) define an
 * attachment point for accessories such as jewelry and clothing, and (c) define
 * a location for a Viewpoint virtual camera in the reference frame of an
 * HAnimSegment (such as a view "through the eyes" of the humanoid for use in
 * multi-user worlds).
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/hanim.html#HAnimSite
 */
class HAnimSite : public virtual X3DGroupingNode {
public:
  HAnimSite() noexcept;

  ~HAnimSite();

  static SFVec3f getDefaultCenter();

  static SFNode getDefaultCoord();

  static SFInt32 getDefaultMeshVertexIndex();

  static SFRotation getDefaultRotation();

  static SFVec3f getDefaultScale();

  static SFRotation getDefaultScaleOrientation();

  static SFVec3f getDefaultTranslation();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "HAnim"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Default location of this HAnimSite, i.
   */
  const SFVec3f &getCenter() const { return _center; }

  /**
   * Access: inputOutput.
   * @details Default location of this HAnimSite, i.
   */
  void setCenter(const SFVec3f &value) { _center = value; }

  void setCenter(SFVec3f &&value) { _center = std::move(value); }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details the coord field is used for HAnimSite objects that have deformable
   * meshes and shall contain coordinates referenced from the mesh in the
   * current object.
   */
  const SFNode &getCoord() const { return _coord; }

  /**
   * @details Permitted X3D node types: "X3DCoordinateNode"
   */
  static const std::vector<std::string> &acceptableCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details the coord field is used for HAnimSite objects that have deformable
   * meshes and shall contain coordinates referenced from the mesh in the
   * current object.
   */
  void setCoord(const SFNode &value);

  void setCoord(SFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Author-provided prose that describes intended purpose of this
   * node.
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details Author-provided prose that describes intended purpose of this
   * node.
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details the displacers field stores HAnimDisplacer objects for a
   * particular HAnimJoint object.
   */
  const MFNode &getDisplacers() const { return _displacers; }

  /**
   * @details Permitted X3D node types: "HAnimDisplacer"
   */
  static const std::vector<std::string> &acceptableDisplacersNodeTypes();

  /**
   * Access: inputOutput.
   * @details the displacers field stores HAnimDisplacer objects for a
   * particular HAnimJoint object.
   */
  void setDisplacers(const MFNode &value);

  void setDisplacers(MFNode &&value);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details The meshVertexIndex field is the index of the mesh vertex at the
   * site, or -1 for none.
   */
  const SFInt32 &getMeshVertexIndex() const { return _meshVertexIndex; }

  /**
   * Access: inputOutput.
   * @details The meshVertexIndex field is the index of the mesh vertex at the
   * site, or -1 for none.
   */
  void setMeshVertexIndex(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMeshVertexIndex() for range validation.
   */

  void setMeshVertexIndexUnchecked(const SFInt32 &value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Unique name attribute must be defined so that HAnimSite node can
   * be identified at run time for animation purposes.
   */
  const SFString &getName() const { return _name; }

  /**
   * Access: inputOutput.
   * @details Unique name attribute must be defined so that HAnimSite node can
   * be identified at run time for animation purposes.
   */
  void setName(const SFString &value);

  void setName(SFString &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The purpose field states what the site is for. It takes precedence
   * over a suffix of the site's name.
   */
  const SFString &getPurpose() const { return _purpose; }

  /**
   * Access: inputOutput.
   * @details The purpose field states what the site is for. It takes precedence
   * over a suffix of the site's name.
   */
  void setPurpose(const SFString &value);

  void setPurpose(SFString &&value);

  /**
   * SFRotation; access: inputOutput. Borrows the stored value.
   * @details Orientation of children relative to local coordinate system.
   */
  const SFRotation &getRotation() const { return _rotation; }

  /**
   * Access: inputOutput.
   * @details Orientation of children relative to local coordinate system.
   */
  void setRotation(const SFRotation &value) { _rotation = value; }

  void setRotation(SFRotation &&value) { _rotation = std::move(value); }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Non-uniform x-y-z scale of child coordinate system, adjusted by
   * center and scaleOrientation.
   */
  const SFVec3f &getScale() const { return _scale; }

  /**
   * Access: inputOutput.
   * @details Non-uniform x-y-z scale of child coordinate system, adjusted by
   * center and scaleOrientation.
   */
  void setScale(const SFVec3f &value);

  void setScale(SFVec3f &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setScale() for range validation.
   */

  void setScaleUnchecked(const SFVec3f &value);

  /**
   * SFRotation; access: inputOutput. Borrows the stored value.
   * @details Preliminary rotation of coordinate system before scaling (to allow
   * scaling around arbitrary orientations).
   */
  const SFRotation &getScaleOrientation() const { return _scaleOrientation; }

  /**
   * Access: inputOutput.
   * @details Preliminary rotation of coordinate system before scaling (to allow
   * scaling around arbitrary orientations).
   */
  void setScaleOrientation(const SFRotation &value) {
    _scaleOrientation = value;
  }

  void setScaleOrientation(SFRotation &&value) {
    _scaleOrientation = std::move(value);
  }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Position of children relative to local coordinate system.
   */
  const SFVec3f &getTranslation() const { return _translation; }

  /**
   * Access: inputOutput.
   * @details Position of children relative to local coordinate system.
   */
  void setTranslation(const SFVec3f &value) { _translation = value; }

  void setTranslation(SFVec3f &&value) { _translation = std::move(value); }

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
  static void checkRangesMeshVertexIndex(const SFInt32 &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesScale(const SFVec3f &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

private:
  static void validateMeshVertexIndex(const SFInt32 &value);

  static void validateScale(const SFVec3f &value);

  SFVec3f _center;

  SFNode _coord;

  SFString _description;

  MFNode _displacers;

  SFInt32 _meshVertexIndex;

  SFString _name;

  SFString _purpose;

  SFRotation _rotation;

  SFVec3f _scale;

  SFRotation _scaleOrientation;

  SFVec3f _translation;
};

} // namespace x3d::nodes
