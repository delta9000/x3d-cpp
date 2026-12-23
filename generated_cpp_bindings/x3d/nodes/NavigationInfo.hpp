#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFTime;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class NavigationInfo
 * @brief NavigationInfo describes the user's viewing model, user
 * navigation-interaction modalities, and also dimensional characteristics of
 * the user's (typically invisible) avatar.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/navigation.html#NavigationInfo
 */
class NavigationInfo : public virtual X3DBindableNode {
public:
  NavigationInfo();

  ~NavigationInfo();

  static MFFloat getDefaultAvatarSize();

  static SFBool getDefaultHeadlight();

  static SFFloat getDefaultSpeed();

  static SFTime getDefaultTransitionTime();

  static MFString getDefaultTransitionType();

  static MFString getDefaultType();

  static SFFloat getDefaultVisibilityLimit();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Navigation"; }

  static int componentLevel() { return 1; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details avatarSize triplet values define three separate parameters: (a)
   * collisionDistance between user and geometry, i.
   */
  const MFFloat &getAvatarSize() const { return _avatarSize.get(); }

  /**
   * Access: inputOutput.
   * @details avatarSize triplet values define three separate parameters: (a)
   * collisionDistance between user and geometry, i.
   */
  void setAvatarSize(const MFFloat &value);

  void setAvatarSize(MFFloat &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setAvatarSize() for range validation.
   */

  void setAvatarSizeUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareAvatarSize(const NavigationInfo &source) {
    _avatarSize = source._avatarSize;
  }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Enable/disable directional light that always points in the
   * direction the user is looking.
   */
  const SFBool &getHeadlight() const { return _headlight; }

  /**
   * Access: inputOutput.
   * @details Enable/disable directional light that always points in the
   * direction the user is looking.
   */
  void setHeadlight(const SFBool &value) { _headlight = value; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Default rate at which viewer travels through scene, meters/second.
   */
  const SFFloat &getSpeed() const { return _speed; }

  /**
   * Access: inputOutput.
   * @details Default rate at which viewer travels through scene, meters/second.
   */
  void setSpeed(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSpeed() for range validation.
   */

  void setSpeedUnchecked(const SFFloat &value);

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details Event signaling viewpoint transition complete.
   */
  const SFBool &getTransitionComplete() const { return _transitionComplete; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Event signaling viewpoint transition complete.
   */
  void emitTransitionComplete(const SFBool &value) {
    _transitionComplete = value;
  }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details transitionTime defines the expected duration of viewpoint
   * transition in seconds.
   */
  const SFTime &getTransitionTime() const { return _transitionTime; }

  /**
   * Access: inputOutput.
   * @details transitionTime defines the expected duration of viewpoint
   * transition in seconds.
   */
  void setTransitionTime(const SFTime &value);

  void setTransitionTime(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setTransitionTime() for range validation.
   */

  void setTransitionTimeUnchecked(const SFTime &value);

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Camera transition between viewpoints.
   */
  const MFString &getTransitionType() const { return _transitionType.get(); }

  /**
   * Access: inputOutput.
   * @details Camera transition between viewpoints.
   */
  void setTransitionType(const MFString &value);

  void setTransitionType(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareTransitionType(const NavigationInfo &source) {
    _transitionType = source._transitionType;
  }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details Enter one or more quoted SFString values: "EXAMINE" "WALK" "FLY"
   * "LOOKAT" "EXPLORE" "ANY" "NONE".
   */
  const MFString &getType() const { return _type.get(); }

  /**
   * Access: inputOutput.
   * @details Enter one or more quoted SFString values: "EXAMINE" "WALK" "FLY"
   * "LOOKAT" "EXPLORE" "ANY" "NONE".
   */
  void setType(const MFString &value);

  void setType(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareType(const NavigationInfo &source) { _type = source._type; }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Geometry beyond the visibilityLimit may not be rendered (far
   * clipping plane of the view frustrum).
   */
  const SFFloat &getVisibilityLimit() const { return _visibilityLimit; }

  /**
   * Access: inputOutput.
   * @details Geometry beyond the visibilityLimit may not be rendered (far
   * clipping plane of the view frustrum).
   */
  void setVisibilityLimit(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setVisibilityLimit() for range validation.
   */

  void setVisibilityLimitUnchecked(const SFFloat &value);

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
  static void checkRangesAvatarSize(const MFFloat &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesSpeed(const SFFloat &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesTransitionTime(const SFTime &value,
                                        const std::string &nodeType,
                                        const std::string &defName,
                                        std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesVisibilityLimit(const SFFloat &value,
                                         const std::string &nodeType,
                                         const std::string &defName,
                                         std::vector<RangeDiagnostic> &out);

private:
  static void validateAvatarSize(const MFFloat &value);

  static void validateSpeed(const SFFloat &value);

  static void validateTransitionTime(const SFTime &value);

  static void validateVisibilityLimit(const SFFloat &value);

  SharedField<MFFloat> _avatarSize;

  SFBool _headlight;

  SFFloat _speed;

  SFBool _transitionComplete;

  SFTime _transitionTime;

  SharedField<MFString> _transitionType;

  SharedField<MFString> _type;

  SFFloat _visibilityLimit;
};

} // namespace x3d::nodes
