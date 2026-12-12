// HAnimMotion playback: ISO/IEC 19774-2 §5.2.3–5.2.4 and draft 2.1 §6.3–6.4.
#ifndef X3D_RUNTIME_HANIM_MOTION_SYSTEM_HPP
#define X3D_RUNTIME_HANIM_MOTION_SYSTEM_HPP

#include "X3DSystem.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::nodes {
class HAnimHumanoid;
class HAnimJoint;
class HAnimMotion;
}

namespace x3d::runtime::hanim {

using nodes::HAnimHumanoid;
using nodes::HAnimJoint;
using nodes::HAnimMotion;
using nodes::X3DNode;

class HAnimMotionSystem : public System {
public:
  /// One joint group of a motion's `joints`/`channels` layout (draft 2.1
  /// §6.3); `joint` is null for IGNORED, unknown names or duplicate names.
  struct Group {
    HAnimJoint *joint = nullptr;
    std::vector<std::string> channels;
    std::string ambiguousJointName; ///< Set when multiple joints have this name.
  };
  /// One joint's values in one frame: what playback posts to the joint.
  struct JointPose {
    HAnimJoint *joint = nullptr;
    bool translated = false, rotated = false;
    core::SFVec3f translation{0, 0, 0};
    core::SFRotation rotation{0, 0, 1, 0};
  };

  /// Resolve `motion`'s layout against `humanoid`'s joints; `width` is the
  /// number of values per frame. Empty (width 0) when the layout is malformed.
  static std::vector<Group> decode(HAnimHumanoid &humanoid, const HAnimMotion &motion,
                                   std::size_t &width);

  /// Calls `f` once for each HAnimJoint of `humanoid`: the skeleton's joint
  /// tree (through `children`, not into nested humanoids), then the
  /// deprecated `joints` list's other entries.
  template <typename F> static void forEachSkeletonJoint(HAnimHumanoid &humanoid, F &&f) {
    visitSkeletonJoints(humanoid, std::ref(f));
  }

  /// `humanoid`'s joints by name (forEachSkeletonJoint); a name two joints
  /// share maps to null.
  static std::unordered_map<std::string, HAnimJoint *> jointsByName(HAnimHumanoid &humanoid);

  /// The joint values of frame `index` (in [0, frame count)). A joint keeps
  /// its current translation components that the frame does not set.
  static std::vector<JointPose> poseAt(const std::vector<Group> &groups,
                                       const HAnimMotion &motion, std::size_t width,
                                       int index);

  /// The playable frame range [lo, hi] of a motion with `count` frames
  /// (startFrame/endFrame clamped; an omitted endFrame follows the frame count).
  static std::pair<int, int> frameRange(const HAnimMotion &motion, int count);

  static int initialFrame(const HAnimMotion &motion, int count);

  /// Whether the motion in `humanoid`'s motions slot `slot` plays: its own
  /// `enabled` and the humanoid's motionsEnabled flag for the slot.
  static bool motionEnabled(const HAnimHumanoid &humanoid, const HAnimMotion &motion,
                            std::size_t slot);

private:
  static void visitSkeletonJoints(HAnimHumanoid &humanoid,
                                  const std::function<void(HAnimJoint *)> &f);
  static std::pair<int, int> frameEndpoints(const HAnimMotion &motion, int count);

  struct Playback;
  struct MotionFields {
    std::string channels, joints;
    std::size_t width = 0;
    int count = 0;
    bool frameWritten = false;
  };
  std::vector<Playback> playbacks_;
  std::vector<HAnimMotion *> motions_;
  std::unordered_map<const HAnimMotion *, MotionFields> motionFields_;
  std::unordered_map<HAnimHumanoid *, std::vector<std::shared_ptr<X3DNode>>> motionLists_;
  std::uint64_t jointNameRevision_ = 0;
  bool watchingFields_ = false;

  void registerMotion(HAnimMotion *motion);
  static void refreshFrameCount(HAnimMotion &motion, MotionFields &fields,
                                X3DExecutionContext &ctx);

  void parse(Playback &p, const X3DExecutionContext &ctx);
  static bool allowed(const Playback &p);
  static std::pair<int, int> range(const Playback &p);
  static void apply(Playback &p, X3DExecutionContext &ctx);
  static void setIndex(Playback &p, int index, X3DExecutionContext &ctx);
  void step(HAnimMotion *motion, int direction, X3DExecutionContext &ctx);

  // Bring the playbacks of `humanoid` in line with its current motions list
  // (an [in,out] field, §26.3.2): keep the state of motions still referenced,
  // add new ones, and drop the rest.
  void sync(HAnimHumanoid *humanoid, X3DExecutionContext &ctx);

public:
  HAnimMotionSystem();
  ~HAnimMotionSystem() override;

  void attach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &) override;
  void update(double now, X3DExecutionContext &ctx) override;
};

} // namespace x3d::runtime::hanim

#endif
