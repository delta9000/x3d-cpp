#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::MFInt32;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFRotation;
using x3d::core::SFString;
using x3d::core::SFVec3f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class HAnimJoint
 * @brief HAnimJoint node can represent each joint in a body.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/hanim.html#HAnimJoint
 */
class HAnimJoint : public virtual X3DGroupingNode,
                   public virtual X3DBoundedObject {
public:
  HAnimJoint();

  ~HAnimJoint();

  static SFVec3f getDefaultCenter();

  static SFRotation getDefaultLimitOrientation();

  static MFFloat getDefaultLlimit();

  static SFFloat getDefaultMaxAngle();

  static SFFloat getDefaultMinAngle();

  static SFRotation getDefaultRotation();

  static SFVec3f getDefaultScale();

  static SFRotation getDefaultScaleOrientation();

  static MFFloat getDefaultStiffness();

  static SFVec3f getDefaultTranslation();

  static MFFloat getDefaultUlimit();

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
   * SFRotation; access: inputOutput. Borrows the stored value.
   * @details Orientation of upper/lower rotation limits, relative to HAnimJoint
   * center.
   */
  const SFRotation &getLimitOrientation() const { return _limitOrientation; }

  /**
   * Access: inputOutput.
   * @details Orientation of upper/lower rotation limits, relative to HAnimJoint
   * center.
   */
  void setLimitOrientation(const SFRotation &value) {
    _limitOrientation = value;
  }

  void setLimitOrientation(SFRotation &&value) {
    _limitOrientation = std::move(value);
  }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details Lower limit for minimum joint rotation in radians.
   */
  const MFFloat &getLlimit() const { return _llimit.get(); }

  /**
   * Access: inputOutput.
   * @details Lower limit for minimum joint rotation in radians.
   */
  void setLlimit(const MFFloat &value);

  void setLlimit(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareLlimit(const HAnimJoint &source) { _llimit = source._llimit; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details The maxAngle field is an informational upper limit of the joint
   * angle.
   */
  const SFFloat &getMaxAngle() const { return _maxAngle; }

  /**
   * Access: inputOutput.
   * @details The maxAngle field is an informational upper limit of the joint
   * angle.
   */
  void setMaxAngle(const SFFloat &value) { _maxAngle = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details The minAngle field is an informational lower limit of the joint
   * angle.
   */
  const SFFloat &getMinAngle() const { return _minAngle; }

  /**
   * Access: inputOutput.
   * @details The minAngle field is an informational lower limit of the joint
   * angle.
   */
  void setMinAngle(const SFFloat &value) { _minAngle = value; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Unique name attribute must be defined so that HAnimJoint node can
   * be identified at run time for animation purposes.
   */
  const SFString &getName() const { return _name; }

  /**
   * Access: inputOutput.
   * @details Unique name attribute must be defined so that HAnimJoint node can
   * be identified at run time for animation purposes.
   */
  void setName(const SFString &value);

  void setName(SFString &&value);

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
   * MFInt32; access: inputOutput. Borrows the stored value.
   * @details Coordinate index values referencing which vertices are influenced
   * by the HAnimJoint.
   */
  const MFInt32 &getSkinCoordIndex() const { return _skinCoordIndex.get(); }

  /**
   * Access: inputOutput.
   * @details Coordinate index values referencing which vertices are influenced
   * by the HAnimJoint.
   */
  void setSkinCoordIndex(const MFInt32 &value);

  void setSkinCoordIndex(MFInt32 &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSkinCoordIndex() for range validation.
   */

  void setSkinCoordIndexUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareSkinCoordIndex(const HAnimJoint &source) {
    _skinCoordIndex = source._skinCoordIndex;
  }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details Weight deformation values for the corresponding values in the
   * skinCoordIndex field.
   */
  const MFFloat &getSkinCoordWeight() const { return _skinCoordWeight.get(); }

  /**
   * Access: inputOutput.
   * @details Weight deformation values for the corresponding values in the
   * skinCoordIndex field.
   */
  void setSkinCoordWeight(const MFFloat &value);

  void setSkinCoordWeight(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareSkinCoordWeight(const HAnimJoint &source) {
    _skinCoordWeight = source._skinCoordWeight;
  }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details A scale factor of (1 - stiffness) is applied around the
   * corresponding axis (X, Y, or Z for entries 0, 1 and 2 of the stiffness
   * field).
   */
  const MFFloat &getStiffness() const { return _stiffness.get(); }

  /**
   * Access: inputOutput.
   * @details A scale factor of (1 - stiffness) is applied around the
   * corresponding axis (X, Y, or Z for entries 0, 1 and 2 of the stiffness
   * field).
   */
  void setStiffness(const MFFloat &value);

  void setStiffness(MFFloat &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setStiffness() for range validation.
   */

  void setStiffnessUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareStiffness(const HAnimJoint &source) {
    _stiffness = source._stiffness;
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

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details Upper limit for maximum joint rotation in radians.
   */
  const MFFloat &getUlimit() const { return _ulimit.get(); }

  /**
   * Access: inputOutput.
   * @details Upper limit for maximum joint rotation in radians.
   */
  void setUlimit(const MFFloat &value);

  void setUlimit(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareUlimit(const HAnimJoint &source) { _ulimit = source._ulimit; }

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
  static void checkRangesScale(const SFVec3f &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSkinCoordIndex(const MFInt32 &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesStiffness(const MFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

private:
  static void validateScale(const SFVec3f &value);

  static void validateSkinCoordIndex(const MFInt32 &value);

  static void validateStiffness(const MFFloat &value);

  SFVec3f _center;

  SFString _description;

  MFNode _displacers;

  SFRotation _limitOrientation;

  SharedField<MFFloat> _llimit;

  SFFloat _maxAngle;

  SFFloat _minAngle;

  SFString _name;

  SFRotation _rotation;

  SFVec3f _scale;

  SFRotation _scaleOrientation;

  SharedField<MFInt32> _skinCoordIndex;

  SharedField<MFFloat> _skinCoordWeight;

  SharedField<MFFloat> _stiffness;

  SFVec3f _translation;

  SharedField<MFFloat> _ulimit;
};

} // namespace x3d::nodes
