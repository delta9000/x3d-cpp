#include "HAnimMotionSystem.hpp"

#include "CoreTypes.hpp"
#include "FieldRead.hpp"
#include "HAnimMotionLayout.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <string_view>
#include <unordered_set>

namespace x3d::runtime::hanim {

namespace {

struct Quaternion {
  double w = 1, x = 0, y = 0, z = 0;
};

Quaternion multiply(Quaternion a, Quaternion b) {
  return {a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z,
          a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
          a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
          a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w};
}

Quaternion axis(char axis, double degrees) {
  // Published 19774-2 §5.2.3–5.2.4: source Euler degrees, X3D radians.
  const double half = degrees * (3.14159265358979323846 / 360.0);
  const double s = std::sin(half);
  return {std::cos(half), axis == 'X' ? s : 0,
          axis == 'Y' ? s : 0, axis == 'Z' ? s : 0};
}

SFRotation rotation(Quaternion q) {
  if (q.w < 0) q = {-q.w, -q.x, -q.y, -q.z};
  const double v = std::sqrt(q.x*q.x + q.y*q.y + q.z*q.z);
  if (v < 1e-12) return {0, 0, 1, 0};
  return {static_cast<float>(q.x/v), static_cast<float>(q.y/v),
          static_cast<float>(q.z/v), static_cast<float>(2*std::atan2(v, q.w))};
}

} // namespace

struct HAnimMotionSystem::Playback {
  HAnimHumanoid *humanoid = nullptr;
  HAnimMotion *motion = nullptr;
  std::size_t motionSlot = 0;
  std::vector<Group> groups;
  std::string channelText, jointText;
  std::size_t width = 0;
  int index = 0;
  int count = 0;
  double last = 0, accumulated = 0, elapsed = 0;
  std::uint64_t tick = 0;
  std::uint64_t topology = 0, jointNames = 0;
  bool active = false, stopped = false;
  bool selectedFrame = false;
};

HAnimMotionSystem::HAnimMotionSystem() = default;

std::vector<HAnimMotionSystem::Group> HAnimMotionSystem::decode(
    HAnimHumanoid &humanoid, const HAnimMotion &motion, std::size_t &width) {
  std::vector<Group> groups;
  const auto joints = jointsByName(humanoid);
  const auto layout = visitMotionLayout(motion, [&](std::string_view name) {
    auto &group = groups.emplace_back();
    if (name != "IGNORED") {
      auto it = joints.find(std::string(name));
      if (it != joints.end()) {
        group.joint = it->second;
        if (!group.joint) group.ambiguousJointName = name;
      }
    }
  }, [&](std::string_view channel) { groups.back().channels.emplace_back(channel); });
  width = layout.value_or(0);
  if (!layout) groups.clear();
  return groups;
}

void HAnimMotionSystem::visitSkeletonJoints(HAnimHumanoid &humanoid,
                                            const std::function<void(HAnimJoint *)> &f) {
  std::unordered_set<X3DNode *> seen;
  auto visit = [&](auto &self, X3DNode *node) -> void {
    if (!node || dynamic_cast<HAnimHumanoid *>(node) || !seen.insert(node).second) return;
    if (auto *joint = dynamic_cast<HAnimJoint *>(node)) f(joint);
    forEachChildNode(*node, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &child) {
      if (field.x3dName == "children") self(self, child.get());
    });
  };
  for (const auto &root : humanoid.getSkeleton()) visit(visit, root.get());
  for (const auto &ref : humanoid.getJoints())
    if (auto *joint = dynamic_cast<HAnimJoint *>(ref.get()); joint && seen.insert(joint).second)
      f(joint);
}

std::unordered_map<std::string, HAnimJoint *> HAnimMotionSystem::jointsByName(HAnimHumanoid &humanoid) {
  std::unordered_map<std::string, HAnimJoint *> out;
  forEachSkeletonJoint(humanoid, [&](HAnimJoint *joint) {
    auto [it, inserted] = out.emplace(joint->getName(), joint);
    if (!inserted) it->second = nullptr;
  });
  return out;
}

std::vector<HAnimMotionSystem::JointPose> HAnimMotionSystem::poseAt(
    const std::vector<Group> &groups, const HAnimMotion &motion, std::size_t width, int index) {
  std::vector<JointPose> out;
  const auto &values = motion.getValues();
  const auto &enabled = motion.getChannelsEnabled();
  if (index < 0 || !width || static_cast<std::size_t>(index) >= values.size() / width) return out;
  std::size_t at = static_cast<std::size_t>(index) * width, channel = 0;
  // Draft 2.1 §6.3: values are frame, group, channel; IGNORED still consumes values.
  for (const Group &g : groups) {
    if (g.channels.size() > width - channel) return {};
    JointPose pose;
    pose.joint = g.joint;
    if (g.joint) pose.translation = g.joint->getTranslation();
    Quaternion q;
    for (const std::string &kind : g.channels) {
      const float value = values[at++];
      const bool use = channel >= enabled.size() || enabled[channel];
      ++channel;
      if (!g.joint || !use) continue;
      if (kind == "Xposition") { pose.translation.x = value; pose.translated = true; }
      else if (kind == "Yposition") { pose.translation.y = value; pose.translated = true; }
      else if (kind == "Zposition") { pose.translation.z = value; pose.translated = true; }
      else if (kind == "Xrotation" || kind == "Yrotation" || kind == "Zrotation") {
        // Draft 2.1 §6.3: local-axis rotations compose in listed channel order.
        q = multiply(q, axis(kind[0], value)); pose.rotated = true;
      }
    }
    if (!g.joint || (!pose.translated && !pose.rotated)) continue;
    pose.rotation = rotation(q);
    out.push_back(pose);
  }
  if (channel != width) out.clear();
  return out;
}

std::pair<int, int> HAnimMotionSystem::frameRange(const HAnimMotion &motion, int count) {
  const auto [start, end] = frameEndpoints(motion, count);
  return std::minmax({start, end});
}

int HAnimMotionSystem::initialFrame(const HAnimMotion &motion, int count) {
  const auto [start, end] = frameEndpoints(motion, count);
  return motion.hasExplicitFrameIndex()
      ? std::clamp(int(motion.getFrameIndex()), std::min(start, end), std::max(start, end))
      : start;
}

bool HAnimMotionSystem::motionEnabled(const HAnimHumanoid &humanoid, const HAnimMotion &motion,
                                      std::size_t slot) {
  const auto &flags = humanoid.getMotionsEnabled();
  return motion.getEnabled() && (slot >= flags.size() || flags[slot]);
}

std::pair<int, int> HAnimMotionSystem::frameEndpoints(const HAnimMotion &motion, int count) {
  const int last = count > 0 ? count - 1 : 0;
  const int start = std::clamp(static_cast<int>(motion.getStartFrame()), 0, last);
  const int end = motion.hasExplicitEndFrame()
      ? std::clamp(static_cast<int>(motion.getEndFrame()), 0, last) : last;
  return {start, end};
}

void HAnimMotionSystem::registerMotion(HAnimMotion *motion) {
  auto [entry, inserted] = motionFields_.try_emplace(motion);
  if (inserted) {
    entry->second.count = motion->getFrameCount();
    motions_.push_back(motion);
  }
}

void HAnimMotionSystem::refreshFrameCount(HAnimMotion &motion, MotionFields &fields,
                                          X3DExecutionContext &ctx) {
  if (fields.channels != motion.getChannels() || fields.joints != motion.getJoints()) {
    fields.channels = motion.getChannels();
    fields.joints = motion.getJoints();
    fields.width = motionFrameWidth(motion);
  }
  const int count = motionFrameCount(motion, fields.width);
  const int last = count > 0 ? count - 1 : 0;
  const int index = std::clamp(int(motion.getFrameIndex()), 0, last);
  if (index != motion.getFrameIndex())
    ctx.postPhysicalEvent(&motion, "frameIndex", SFInt32{index});
  if (count) {
    const int start = std::clamp(int(motion.getStartFrame()), 0, last);
    if (start != motion.getStartFrame())
      ctx.postPhysicalEvent(&motion, "startFrame", SFInt32{start});
    if (motion.hasExplicitEndFrame()) {
      const int end = std::clamp(int(motion.getEndFrame()), 0, last);
      if (end != motion.getEndFrame())
        ctx.postPhysicalEvent(&motion, "endFrame", SFInt32{end});
    }
  }
  if (count != fields.count) {
    fields.count = count;
    ctx.postPhysicalEvent(&motion, "frameCount", SFInt32{count});
  }
}

void HAnimMotionSystem::parse(Playback &p, const X3DExecutionContext &ctx) {
  if (p.channelText == p.motion->getChannels() && p.jointText == p.motion->getJoints() &&
      p.topology == ctx.sceneTopologyRevision() && p.jointNames == jointNameRevision_) return;
  p.channelText = p.motion->getChannels();
  p.jointText = p.motion->getJoints();
  p.topology = ctx.sceneTopologyRevision();
  p.jointNames = jointNameRevision_;
  p.groups = decode(*p.humanoid, *p.motion, p.width);
}

bool HAnimMotionSystem::allowed(const Playback &p) {
  return motionEnabled(*p.humanoid, *p.motion, p.motionSlot);
}

std::pair<int, int> HAnimMotionSystem::range(const Playback &p) {
  return frameRange(*p.motion, p.count);
}

void HAnimMotionSystem::apply(Playback &p, X3DExecutionContext &ctx) {
  if (!allowed(p) || p.count == 0) return;
  for (const JointPose &pose : poseAt(p.groups, *p.motion, p.width, p.index)) {
    if (pose.translated) ctx.postPhysicalEvent(pose.joint, "translation", std::any(pose.translation));
    if (pose.rotated) ctx.postPhysicalEvent(pose.joint, "rotation", std::any(pose.rotation));
  }
}

void HAnimMotionSystem::setIndex(Playback &p, int index, X3DExecutionContext &ctx) {
  p.index = index;
  p.selectedFrame = true;
  ctx.postPhysicalEvent(p.motion, "frameIndex", std::any(SFInt32{index}));
  apply(p, ctx);
}

void HAnimMotionSystem::step(HAnimMotion *motion, int direction, X3DExecutionContext &ctx) {
  const auto entry = motionFields_.find(motion);
  if (entry == motionFields_.end()) return;
  auto &fields = entry->second;
  const bool frameWritten = std::exchange(fields.frameWritten, false);
  refreshFrameCount(*motion, fields, ctx);
  for (Playback &p : playbacks_) {
    if (p.motion != motion || !allowed(p)) continue;
    parse(p, ctx);
    p.count = fields.count;
    if (!p.count) continue;
    const auto [start, end] = frameEndpoints(*motion, p.count);
    const auto [lo, hi] = std::minmax({start, end});
    // Honor selections already delivered in this timestamp. Until a queued
    // manual step reaches storage, the playback still owns its new index.
    const int current = frameWritten || !p.selectedFrame
        ? initialFrame(*motion, p.count) : std::clamp(p.index, lo, hi);
    // ISO/IEC 19774-2 §6.3: next wraps endFrame to startFrame.
    int next = current + (start <= end ? direction : -direction);
    if (next < lo || next > hi) next = direction > 0 ? start : end;
    setIndex(p, next, ctx);
    p.stopped = false;
  }
}

void HAnimMotionSystem::sync(HAnimHumanoid *humanoid, X3DExecutionContext &ctx) {
  const auto &motions = humanoid->getMotions();
  std::vector<Playback> kept;
  for (std::size_t i = 0; i < motions.size(); ++i) {
    auto *motion = dynamic_cast<HAnimMotion *>(motions[i].get());
    if (!motion) continue;
    auto it = std::find_if(playbacks_.begin(), playbacks_.end(), [&](const Playback &p) {
      return p.humanoid == humanoid && p.motion == motion;
    });
    if (it != playbacks_.end()) {
      Playback p = std::move(*it);
      p.motionSlot = i;
      playbacks_.erase(it);
      kept.push_back(std::move(p));
      continue;
    }
    Playback playback;
    playback.humanoid = humanoid;
    playback.motion = motion;
    playback.motionSlot = i;
    kept.push_back(std::move(playback));
    registerMotion(motion);
    // Draft 2.1 §6.3: TRUE steps once and wraps; FALSE is inert.
    motion->setOnNextHandler(ctx.guardCallback(*this, [this, motion, &ctx](const SFBool &v) {
      if (v) step(motion, 1, ctx);
    }));
    motion->setOnPreviousHandler(ctx.guardCallback(*this, [this, motion, &ctx](const SFBool &v) {
      if (v) step(motion, -1, ctx);
    }));
  }
  std::erase_if(playbacks_, [humanoid](const Playback &p) { return p.humanoid == humanoid; });
  for (Playback &p : kept) playbacks_.push_back(std::move(p));
  motionLists_[humanoid] = motions;
}

HAnimMotionSystem::~HAnimMotionSystem() { retireCallbacksBeforeDestruction(); }

void HAnimMotionSystem::attach(X3DNode *node, X3DExecutionContext &ctx) {
  if (auto *motion = dynamic_cast<HAnimMotion *>(node)) {
    registerMotion(motion);
    return;
  }
  auto *humanoid = dynamic_cast<HAnimHumanoid *>(node);
  if (!humanoid) return;
  if (!watchingFields_) {
    ctx.addFieldWriteListener(ctx.guardCallback(*this, [this](const FieldAddress &a) {
      if (a.field == "name" && dynamic_cast<const HAnimJoint *>(a.node)) ++jointNameRevision_;
      if (a.field == "frameIndex") {
        const auto entry = motionFields_.find(dynamic_cast<const HAnimMotion *>(a.node));
        if (entry != motionFields_.end()) entry->second.frameWritten = true;
      }
    }));
    watchingFields_ = true;
  }
  sync(humanoid, ctx);
}

void HAnimMotionSystem::detach(X3DNode *node, X3DExecutionContext &) {
  if (auto *motion = dynamic_cast<HAnimMotion *>(node)) {
    std::erase(motions_, motion);
    motionFields_.erase(motion);
    motion->setOnNextHandler({});
    motion->setOnPreviousHandler({});
    return;
  }
  auto *humanoid = dynamic_cast<HAnimHumanoid *>(node);
  if (!humanoid) return;
  std::erase_if(playbacks_, [humanoid](const Playback &p) { return p.humanoid == humanoid; });
  motionLists_.erase(humanoid);
}

void HAnimMotionSystem::update(double now, X3DExecutionContext &ctx) {
  for (auto &[humanoid, list] : motionLists_)
    if (humanoid->getMotions() != list) sync(humanoid, ctx);
  for (auto *motion : motions_)
    refreshFrameCount(*motion, motionFields_.at(motion), ctx);
  for (Playback &p : playbacks_) {
    if (p.tick == ctx.tickGeneration()) continue; // tick's cascade may re-evaluate systems
    p.tick = ctx.tickGeneration();
    parse(p, ctx);
    const auto fields = motionFields_.find(p.motion);
    if (fields == motionFields_.end()) continue;
    const int count = p.count = fields->second.count;
    if (!count) { p.active = false; continue; }
    // Read an explicit selection even while disabled. Otherwise the first
    // cycle starts at the authored startFrame, including descending ranges.
    const int authored = p.active ? std::clamp(int(p.motion->getFrameIndex()), 0, count - 1)
                                  : initialFrame(*p.motion, count);
    if (!allowed(p)) { p.index = authored; p.active = false; continue; }
    const auto [lo, hi] = range(p);
    const bool selected = authored != p.index;
    if (selected) { p.index = authored; p.stopped = false; }
    p.index = std::clamp(p.index, lo, hi);
    if (!p.active) {
      p.active = true; p.stopped = false; p.last = now; p.accumulated = 0; p.elapsed = 0;
      ctx.postPhysicalEvent(p.motion, "cycleTime", std::any(SFTime{now}));
      ctx.postPhysicalEvent(p.motion, "elapsedTime", std::any(SFTime{0}));
      setIndex(p, p.index, ctx);
      continue;
    }
    if (selected || p.motion->getFrameIndex() != p.index) setIndex(p, p.index, ctx);
    const double dt = std::max(0.0, now - p.last);
    p.last = now;
    const int increment = p.motion->getFrameIncrement();
    const double duration = p.motion->getFrameDuration();
    if (increment == 0 || p.stopped || duration <= 0) continue;
    p.accumulated += dt;
    const double tolerance = std::min(1e-9, duration * 1e-9);
    if (duration - p.accumulated <= tolerance) {
      const std::int64_t stride = increment;
      const std::int64_t span = hi - lo + 1;
      const std::int64_t toWrap = stride > 0 ? (hi - p.index) / stride + 1
                                            : (p.index - lo) / -stride + 1;
      const double boundary = static_cast<double>(toWrap) * duration;
      if (!p.motion->getLoop() && boundary - p.accumulated <= tolerance) {
        p.elapsed += boundary;
        p.accumulated = 0;
        p.stopped = true;
        setIndex(p, increment > 0 ? hi : lo, ctx);
      } else {
        // A whole span of steps returns to the same frame for any stride.
        // Reduce before division so the step count fits even for tiny intervals.
        const double spanTime = static_cast<double>(span) * duration;
        const bool fullSpan = p.accumulated >= spanTime;
        const double within = fullSpan ? std::fmod(p.accumulated, spanTime) : p.accumulated;
        auto steps = static_cast<std::int64_t>(within / duration);
        double remainder = std::max(0.0, within - static_cast<double>(steps) * duration);
        if (duration - remainder <= tolerance) {
          ++steps;
          remainder = 0;
        }
        p.elapsed += p.accumulated - remainder;
        p.accumulated = remainder;
        const auto offset = (p.index - lo + steps * stride) % span;
        const int next = lo + static_cast<int>((offset + span) % span);
        if (fullSpan || steps >= toWrap) {
          const auto sinceWrap = stride > 0 ? (next - lo) / stride : (hi - next) / -stride;
          const double cycle = now - remainder - static_cast<double>(sinceWrap) * duration;
          ctx.postPhysicalEvent(p.motion, "cycleTime", std::any(SFTime{cycle}));
        }
        setIndex(p, next, ctx);
      }
    }
    ctx.postPhysicalEvent(p.motion, "elapsedTime", std::any(SFTime{p.elapsed}));
  }
}

} // namespace x3d::runtime::hanim
