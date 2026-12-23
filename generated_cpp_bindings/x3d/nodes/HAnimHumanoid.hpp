#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::HanimVersionChoices;
using x3d::core::MFBool;
using x3d::core::MFNode;
using x3d::core::MFRotation;
using x3d::core::MFString;
using x3d::core::MFVec3f;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFInt32;
using x3d::core::SFNode;
using x3d::core::SFRotation;
using x3d::core::SFString;
using x3d::core::SFVec3f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class HAnimHumanoid
 * @brief The HAnimHumanoid node is used to: (a) store references to the joints,
 * segments, sites, skeleton, optional skin, and fixed viewpoints, (b) serve as
 * a container for the entire humanoid, (c) provide a convenient way of moving
 * the humanoid through its environment, and (d) store human-readable metadata
 * such as name, version, author, copyright, age, gender and other information.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/hanim.html#HAnimHumanoid
 */
class HAnimHumanoid : public virtual X3DChildNode,
                      public virtual X3DBoundedObject {
public:
  HAnimHumanoid();

  ~HAnimHumanoid();

  static SFVec3f getDefaultCenter();

  static SFInt32 getDefaultLoa();

  static SFRotation getDefaultRotation();

  static SFVec3f getDefaultScale();

  static SFRotation getDefaultScaleOrientation();

  static SFString getDefaultSkeletalConfiguration();

  static SFNode getDefaultSkinBindingCoords();

  static SFNode getDefaultSkinBindingNormals();

  static SFNode getDefaultSkinCoord();

  static SFNode getDefaultSkinNormal();

  static SFVec3f getDefaultTranslation();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "HAnim"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Translation offset from origin of local coordinate system.
   */
  const SFVec3f &getCenter() const { return _center; }

  /**
   * Access: inputOutput.
   * @details Translation offset from origin of local coordinate system.
   */
  void setCenter(const SFVec3f &value) { _center = value; }

  void setCenter(SFVec3f &&value) { _center = std::move(value); }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Contains zero or more HAnimPose nodes that can animate the
   * HAnimHumanoid.
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * @details Permitted X3D node types: "HAnimPose"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

  /**
   * Access: inputOutput.
   * @details Contains zero or more HAnimPose nodes that can animate the
   * HAnimHumanoid.
   */
  void setChildren(const MFNode &value);

  void setChildren(MFNode &&value);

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
   * @details Contains zero or more HAnimDisplacer nodes that can animate the
   * HAnimHumanoid skinCoord field.
   */
  const MFNode &getDisplacers() const { return _displacers; }

  /**
   * @details Permitted X3D node types: "HAnimDisplacer"
   */
  static const std::vector<std::string> &acceptableDisplacersNodeTypes();

  /**
   * Access: inputOutput.
   * @details Contains zero or more HAnimDisplacer nodes that can animate the
   * HAnimHumanoid skinCoord field.
   */
  void setDisplacers(const MFNode &value);

  void setDisplacers(MFNode &&value);

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Contains metadata keyword=value pairs, where approved keyword
   * terms are humanoidVersion authorName authorEmail copyright creationDate
   * usageRestrictions age gender height and weight.
   */
  const MFString &getInfo() const { return _info.get(); }

  /**
   * Access: inputOutput.
   * @details Contains metadata keyword=value pairs, where approved keyword
   * terms are humanoidVersion authorName authorEmail copyright creationDate
   * usageRestrictions age gender height and weight.
   */
  void setInfo(const MFString &value);

  void setInfo(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareInfo(const HAnimHumanoid &source) { _info = source._info; }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details Specifies an array of position values for each HAnimJoint node in
   * the joints field, in order, corresponding to each binding pose.
   */
  const MFVec3f &getJointBindingPositions() const {
    return _jointBindingPositions.get();
  }

  /**
   * Access: inputOutput.
   * @details Specifies an array of position values for each HAnimJoint node in
   * the joints field, in order, corresponding to each binding pose.
   */
  void setJointBindingPositions(const MFVec3f &value);

  void setJointBindingPositions(MFVec3f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareJointBindingPositions(const HAnimHumanoid &source) {
    _jointBindingPositions = source._jointBindingPositions;
  }

  /**
   * MFRotation; access: inputOutput. Borrows the stored value.
   * @details Specifies an array of rotation values for each HAnimJoint node in
   * the joints field, in order, corresponding to each binding pose.
   */
  const MFRotation &getJointBindingRotations() const {
    return _jointBindingRotations.get();
  }

  /**
   * Access: inputOutput.
   * @details Specifies an array of rotation values for each HAnimJoint node in
   * the joints field, in order, corresponding to each binding pose.
   */
  void setJointBindingRotations(const MFRotation &value);

  void setJointBindingRotations(MFRotation &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareJointBindingRotations(const HAnimHumanoid &source) {
    _jointBindingRotations = source._jointBindingRotations;
  }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details Specifies an array of scale values for each HAnimJoint node in the
   * joints field, in order, corresponding to each binding pose.
   */
  const MFVec3f &getJointBindingScales() const {
    return _jointBindingScales.get();
  }

  /**
   * Access: inputOutput.
   * @details Specifies an array of scale values for each HAnimJoint node in the
   * joints field, in order, corresponding to each binding pose.
   */
  void setJointBindingScales(const MFVec3f &value);

  void setJointBindingScales(MFVec3f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareJointBindingScales(const HAnimHumanoid &source) {
    _jointBindingScales = source._jointBindingScales;
  }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details (Deprecated) The joints field contains a list of USE references
   * for all HAnimJoint node instances found within the preceding skeleton
   * hierarchy.
   */
  const MFNode &getJoints() const { return _joints; }

  /**
   * @details Permitted X3D node types: "HAnimJoint"
   */
  static const std::vector<std::string> &acceptableJointsNodeTypes();

  /**
   * Access: inputOutput.
   * @details (Deprecated) The joints field contains a list of USE references
   * for all HAnimJoint node instances found within the preceding skeleton
   * hierarchy.
   */
  void setJoints(const MFNode &value);

  void setJoints(MFNode &&value);

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details Level Of Articulation 0.
   */
  const SFInt32 &getLoa() const { return _loa; }

  /**
   * Access: inputOutput.
   * @details Level Of Articulation 0.
   */
  void setLoa(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setLoa() for range validation.
   */

  void setLoaUnchecked(const SFInt32 &value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Contains any HAnimMotion nodes that can animate the HAnimHumanoid.
   */
  const MFNode &getMotions() const { return _motions; }

  /**
   * @details Permitted X3D node types: "HAnimMotion"
   */
  static const std::vector<std::string> &acceptableMotionsNodeTypes();

  /**
   * Access: inputOutput.
   * @details Contains any HAnimMotion nodes that can animate the HAnimHumanoid.
   */
  void setMotions(const MFNode &value);

  void setMotions(MFNode &&value);

  /**
   * MFBool; access: inputOutput. Borrows the stored value.
   * @details Array of boolean values corresponding to HAnimMotion nodes
   * indicating which can animate the HAnimHumanoid.
   */
  const MFBool &getMotionsEnabled() const { return _motionsEnabled.get(); }

  /**
   * Access: inputOutput.
   * @details Array of boolean values corresponding to HAnimMotion nodes
   * indicating which can animate the HAnimHumanoid.
   */
  void setMotionsEnabled(const MFBool &value);

  void setMotionsEnabled(MFBool &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareMotionsEnabled(const HAnimHumanoid &source) {
    _motionsEnabled = source._motionsEnabled;
  }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Unique name attribute must be defined so that each HAnimHumanoid
   * node in a scene can be identified at run time for animation purposes.
   */
  const SFString &getName() const { return _name; }

  /**
   * Access: inputOutput.
   * @details Unique name attribute must be defined so that each HAnimHumanoid
   * node in a scene can be identified at run time for animation purposes.
   */
  void setName(const SFString &value);

  void setName(SFString &&value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details The poses field holds the HAnimPose nodes of the humanoid.
   */
  const MFNode &getPoses() const { return _poses; }

  /**
   * @details Permitted X3D node types: "HAnimPose"
   */
  static const std::vector<std::string> &acceptablePosesNodeTypes();

  /**
   * Access: inputOutput.
   * @details The poses field holds the HAnimPose nodes of the humanoid.
   */
  void setPoses(const MFNode &value);

  void setPoses(MFNode &&value);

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
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details (Deprecated) The segments field contains a list of USE references
   * for all HAnimSegment node instances found within the preceding skeleton
   * hierarchy.
   */
  const MFNode &getSegments() const { return _segments; }

  /**
   * @details Permitted X3D node types: "HAnimSegment"
   */
  static const std::vector<std::string> &acceptableSegmentsNodeTypes();

  /**
   * Access: inputOutput.
   * @details (Deprecated) The segments field contains a list of USE references
   * for all HAnimSegment node instances found within the preceding skeleton
   * hierarchy.
   */
  void setSegments(const MFNode &value);

  void setSegments(MFNode &&value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details (Deprecated) sites field contains a list of USE references for all
   * HAnimSite node instances found within the preceding skeleton hierarchy.
   */
  const MFNode &getSites() const { return _sites; }

  /**
   * @details Permitted X3D node types: "HAnimSite"
   */
  static const std::vector<std::string> &acceptableSitesNodeTypes();

  /**
   * Access: inputOutput.
   * @details (Deprecated) sites field contains a list of USE references for all
   * HAnimSite node instances found within the preceding skeleton hierarchy.
   */
  void setSites(const MFNode &value);

  void setSites(MFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Models sharing a common skeletal configuration can share
   * animations and binding poses.
   */
  const SFString &getSkeletalConfiguration() const {
    return _skeletalConfiguration;
  }

  /**
   * Access: inputOutput.
   * @details Models sharing a common skeletal configuration can share
   * animations and binding poses.
   */
  void setSkeletalConfiguration(const SFString &value);

  void setSkeletalConfiguration(SFString &&value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details List of top-level HAnimJoint and HAnimSite nodes that create the
   * skeleton model.
   */
  const MFNode &getSkeleton() const { return _skeleton; }

  /**
   * @details Permitted X3D node types: "HAnimJoint", "HAnimSite"
   */
  static const std::vector<std::string> &acceptableSkeletonNodeTypes();

  /**
   * Access: inputOutput.
   * @details List of top-level HAnimJoint and HAnimSite nodes that create the
   * skeleton model.
   */
  void setSkeleton(const MFNode &value);

  void setSkeleton(MFNode &&value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details List of one or more indexed mesh definitions (such as
   * IndexedFaceSet) that utilize skinCoord point and skinNormal normal data.
   */
  const MFNode &getSkin() const { return _skin; }

  /**
   * @details Permitted X3D node types: "Group", "Transform", "Shape",
   * "IndexedFaceSet"
   */
  static const std::vector<std::string> &acceptableSkinNodeTypes();

  /**
   * Access: inputOutput.
   * @details List of one or more indexed mesh definitions (such as
   * IndexedFaceSet) that utilize skinCoord point and skinNormal normal data.
   */
  void setSkin(const MFNode &value);

  void setSkin(MFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Array of Coordinate nodes to handle non-default source pose so
   * that both skin and skeleton can be in same binding pose.
   */
  const SFNode &getSkinBindingCoords() const { return _skinBindingCoords; }

  /**
   * @details Permitted X3D node types: "Coordinate", "CoordinateDouble"
   */
  static const std::vector<std::string> &acceptableSkinBindingCoordsNodeTypes();

  /**
   * Access: inputOutput.
   * @details Array of Coordinate nodes to handle non-default source pose so
   * that both skin and skeleton can be in same binding pose.
   */
  void setSkinBindingCoords(const SFNode &value);

  void setSkinBindingCoords(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Array of Normal nodes to handle non-default source pose so that
   * both skin and skeleton can be in same binding pose.
   */
  const SFNode &getSkinBindingNormals() const { return _skinBindingNormals; }

  /**
   * @details Permitted X3D node types: "X3DNormalNode"
   */
  static const std::vector<std::string> &
  acceptableSkinBindingNormalsNodeTypes();

  /**
   * Access: inputOutput.
   * @details Array of Normal nodes to handle non-default source pose so that
   * both skin and skeleton can be in same binding pose.
   */
  void setSkinBindingNormals(const SFNode &value);

  void setSkinBindingNormals(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Coordinate node utilized by indexed mesh definitions for skin.
   */
  const SFNode &getSkinCoord() const { return _skinCoord; }

  /**
   * @details Permitted X3D node types: "Coordinate", "CoordinateDouble"
   */
  static const std::vector<std::string> &acceptableSkinCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details Coordinate node utilized by indexed mesh definitions for skin.
   */
  void setSkinCoord(const SFNode &value);

  void setSkinCoord(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Single Normal node utilized by indexed mesh definitions for skin.
   */
  const SFNode &getSkinNormal() const { return _skinNormal; }

  /**
   * @details Permitted X3D node types: "X3DNormalNode"
   */
  static const std::vector<std::string> &acceptableSkinNormalNodeTypes();

  /**
   * Access: inputOutput.
   * @details Single Normal node utilized by indexed mesh definitions for skin.
   */
  void setSkinNormal(const SFNode &value);

  void setSkinNormal(SFNode &&value);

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

  /**
   * HanimVersionChoices; access: inputOutput. Borrows the stored value.
   * @details HAnimHumanoid version is required, where allowed value is 2.
   */
  const HanimVersionChoices &getVersion() const { return _version; }

  /**
   * Access: inputOutput.
   * @details HAnimHumanoid version is required, where allowed value is 2.
   */
  void setVersion(const HanimVersionChoices &value) { _version = value; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details List of HAnimSite nodes containing Viewpoint nodes that appear in
   * the skeleton model, usually as USE node references.
   */
  const MFNode &getViewpoints() const { return _viewpoints; }

  /**
   * @details Permitted X3D node types: "HAnimSite"
   */
  static const std::vector<std::string> &acceptableViewpointsNodeTypes();

  /**
   * Access: inputOutput.
   * @details List of HAnimSite nodes containing Viewpoint nodes that appear in
   * the skeleton model, usually as USE node references.
   */
  void setViewpoints(const MFNode &value);

  void setViewpoints(MFNode &&value);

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
  static void checkRangesLoa(const SFInt32 &value, const std::string &nodeType,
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
  static void validateLoa(const SFInt32 &value);

  static void validateScale(const SFVec3f &value);

  SFVec3f _center;

  MFNode _children;

  SFString _description;

  MFNode _displacers;

  SharedField<MFString> _info;

  SharedField<MFVec3f> _jointBindingPositions;

  SharedField<MFRotation> _jointBindingRotations;

  SharedField<MFVec3f> _jointBindingScales;

  MFNode _joints;

  SFInt32 _loa;

  MFNode _motions;

  SharedField<MFBool> _motionsEnabled;

  SFString _name;

  MFNode _poses;

  SFRotation _rotation;

  SFVec3f _scale;

  SFRotation _scaleOrientation;

  MFNode _segments;

  MFNode _sites;

  SFString _skeletalConfiguration;

  MFNode _skeleton;

  MFNode _skin;

  SFNode _skinBindingCoords;

  SFNode _skinBindingNormals;

  SFNode _skinCoord;

  SFNode _skinNormal;

  SFVec3f _translation;

  HanimVersionChoices _version{};

  MFNode _viewpoints;
};

} // namespace x3d::nodes
