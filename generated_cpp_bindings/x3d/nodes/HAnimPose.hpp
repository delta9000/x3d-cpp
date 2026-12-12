#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFInt32;
using x3d::core::SFString;
using x3d::core::SFTime;
using x3d::core::X3DVersion;

/**
 * @class HAnimPose
 * @brief HAnimPose nodes support setting HAnimJoint values in a corresponding
 * HAnimHumanoid skeleton.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/hanim.html#HAnimPose
 */
class HAnimPose : public virtual X3DChildNode {
public:
  HAnimPose() noexcept;

  ~HAnimPose();

  static SFBool getDefaultEnabled();

  static SFInt32 getDefaultLoa();

  static SFTime getDefaultTransitionDuration();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "HAnim"; }

  static int componentLevel() { return 3; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details The children field lists all HAnimJoint nodes making up this pose.
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * @details Permitted X3D node types: "HAnimJoint"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

  /**
   * Access: inputOutput.
   * @details The children field lists all HAnimJoint nodes making up this pose.
   */
  void setChildren(const MFNode &value);

  void setChildren(MFNode &&value);

  /**
   * SFBool; access: inputOnly.
   * @details commencePose is an input boolean event that triggers the animation
   * of Joint values to achieve the pose. Dispatches to the handler registered
   * via setOnCommencePoseHandler(); a no-op if none is set.
   */
  void onCommencePose(const SFBool &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnCommencePoseHandler(std::function<void(const SFBool &)> handler);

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
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Enables/disables node operation.
   */
  const SFBool &getEnabled() const { return _enabled; }

  /**
   * Access: inputOutput.
   * @details Enables/disables node operation.
   */
  void setEnabled(const SFBool &value) { _enabled = value; }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details isActive true/false events are sent when pose animation
   * starts/stops.
   */
  const SFBool &getIsActive() const { return _isActive; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details isActive true/false events are sent when pose animation
   * starts/stops.
   */
  void emitIsActive(const SFBool &value) { _isActive = value; }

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
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Unique name attribute must be defined so that HAnimPose node can
   * be identified at run time for animation purposes.
   */
  const SFString &getName() const { return _name; }

  /**
   * Access: inputOutput.
   * @details Unique name attribute must be defined so that HAnimPose node can
   * be identified at run time for animation purposes.
   */
  void setName(const SFString &value);

  void setName(SFString &&value);

  /**
   * SFBool; access: inputOnly.
   * @details resetAllJoints is an input boolean event that zeroes all Joint
   * objects in the skeleton field to their default values, matching the default
   * binding pose (i. Dispatches to the handler registered via
   * setOnResetAllJointsHandler(); a no-op if none is set.
   */
  void onResetAllJoints(const SFBool &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnResetAllJointsHandler(std::function<void(const SFBool &)> handler);

  /**
   * SFFloat; access: inputOnly.
   * @details setting fraction in range [0,1] provides an input event that
   * allows gradual change of each joint in the pose, where 0 indicates no
   * change and 1 indicates fully changed. Dispatches to the handler registered
   * via setOnSet_fractionHandler(); a no-op if none is set.
   */
  void onSet_fraction(const SFFloat &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_fractionHandler(std::function<void(const SFFloat &)> handler);

  /**
   * SFTime; access: inputOnly.
   * @details set_startTime is an input event that commences the animation of
   * Joint objects in the parent Humanoid object. Dispatches to the handler
   * registered via setOnSet_startTimeHandler(); a no-op if none is set.
   */
  void onSet_startTime(const SFTime &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_startTimeHandler(std::function<void(const SFTime &)> handler);

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details Duration in seconds for animating a pose transition.
   */
  const SFTime &getTransitionDuration() const { return _transitionDuration; }

  /**
   * Access: inputOutput.
   * @details Duration in seconds for animating a pose transition.
   */
  void setTransitionDuration(const SFTime &value);

  void setTransitionDuration(SFTime &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setTransitionDuration() for range validation.
   */

  void setTransitionDurationUnchecked(const SFTime &value);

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
  static void checkRangesTransitionDuration(const SFTime &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out);

private:
  static void validateLoa(const SFInt32 &value);

  static void validateTransitionDuration(const SFTime &value);

  MFNode _children;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFBool &)> _onCommencePoseHandler;

  SFString _description;

  SFBool _enabled;

  SFBool _isActive;

  SFInt32 _loa;

  SFString _name;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFBool &)> _onResetAllJointsHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFFloat &)> _onSet_fractionHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFTime &)> _onSet_startTimeHandler;

  SFTime _transitionDuration;
};

} // namespace x3d::nodes
