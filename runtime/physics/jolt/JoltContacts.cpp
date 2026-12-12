#include "JoltBackendDetail.hpp"

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <mutex>
#include <utility>

JPH_SUPPRESS_WARNINGS

using namespace JPH;

namespace x3d::runtime::jolt {

void ContactCollector::OnContactAdded(const Body &b1, const Body &b2,
                                      const ContactManifold &manifold,
                                      ContactSettings &ioSettings) {
  applyResponse(b1, b2, ioSettings);
  record(b1, b2, manifold);
}

void ContactCollector::OnContactPersisted(const Body &b1, const Body &b2,
                                          const ContactManifold &manifold,
                                          ContactSettings &ioSettings) {
  applyResponse(b1, b2, ioSettings);
  record(b1, b2, manifold);
}

void ContactCollector::refreshSpring(float h) {
  springStep = h;
  normalSpring = odeSpring(softness.errorCorrection, softness.constantForceMix, h);
  normalSpringMaxPenetration = FLT_MAX;
  if (softness.maxCorrectionSpeed >= 0.0f && softness.errorCorrection > 0.0f && h > 0.0f)
    normalSpringMaxPenetration = softness.maxCorrectionSpeed * h / softness.errorCorrection;
}

void ContactCollector::drain(std::vector<ContactPoint> &out) {
  std::lock_guard<std::mutex> lk(mutex_);
  // Move-assign (not append) — replaces out's contents; the caller need not
  // pre-clear. clear() then normalises the moved-from buffer back to empty.
  out = std::move(buffer_);
  buffer_.clear();
}

void ContactCollector::applyResponse(const Body &b1, const Body &b2,
                                     ContactSettings &ioSettings) const {
  if (combinedFriction >= 0.0f) ioSettings.mCombinedFriction = combinedFriction;
  if (combinedRestitution >= 0.0f)
    ioSettings.mCombinedRestitution = combinedRestitution;
  // The step resolves the spring only while it is no stiffer than m / h^2
  // (m the pair's reduced mass). A stiffer one stays rigid: the implicit
  // step would turn its penetration into a rebound in one step, and the
  // pair's own weight would sink it less than g h^2.
  auto inverseMass = [](const Body &b) {
    return b.IsDynamic() ? b.GetMotionProperties()->GetInverseMass() : 0.0f;
  };
  const float invMass = inverseMass(b1) + inverseMass(b2);
  if (normalSpring.HasStiffness() && invMass > 0.0f &&
      normalSpring.mStiffness * springStep * springStep * invMass <= 1.0f) {
    ioSettings.mNormalSpringSettings = normalSpring;
    ioSettings.mNormalSpringMaxPenetration = normalSpringMaxPenetration;
  }
}

BodyHandle ContactCollector::handleFor(const BodyID &id) const {
  if (!bodies) return kInvalidBodyHandle;
  for (std::size_t i = 0; i < bodies->size(); ++i)
    if ((*bodies)[i] == id)
      return static_cast<BodyHandle>(i + 1);
  return kInvalidBodyHandle;
}

void ContactCollector::record(const Body &b1, const Body &b2,
                              const ContactManifold &manifold) {
  ContactPoint cp;
  cp.bodyA = handleFor(b1.GetID());
  cp.bodyB = handleFor(b2.GetID());
  if (cp.bodyA == kInvalidBodyHandle || cp.bodyB == kInvalidBodyHandle)
    return;
  // Each leaf shape carries its Compound part index as user data; the
  // lookup walks the centre-of-mass decorator and the compound.
  cp.partA = static_cast<std::uint32_t>(b1.GetShape()->GetSubShapeUserData(manifold.mSubShapeID1));
  cp.partB = static_cast<std::uint32_t>(b2.GetShape()->GetSubShapeUserData(manifold.mSubShapeID2));
  // GetWorldSpaceContactPointOn1 is confirmed present in Jolt v5.5:
  // inline RVec3 GetWorldSpaceContactPointOn1(uint inIndex) const
  //   { return mBaseOffset + mRelativeContactPointsOn1[inIndex]; }
  if (manifold.mRelativeContactPointsOn1.empty()) return;
  RVec3 p = manifold.GetWorldSpaceContactPointOn1(0);
  cp.position = SFVec3f{static_cast<float>(p.GetX()),
                        static_cast<float>(p.GetY()),
                        static_cast<float>(p.GetZ())};
  Vec3 n = manifold.mWorldSpaceNormal;
  cp.normal = SFVec3f{n.GetX(), n.GetY(), n.GetZ()};
  cp.depth = manifold.mPenetrationDepth;
  std::lock_guard<std::mutex> lk(mutex_);
  buffer_.push_back(cp);
}

} // namespace x3d::runtime::jolt

namespace x3d::runtime {
using jolt::ContactCollector;

void JoltBackend::setContactResponse(WorldHandle world, float friction,
                                     float restitution) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.contacts) return;
  it->second.contacts->combinedFriction = friction;
  it->second.contacts->combinedRestitution = restitution;
}

void JoltBackend::setContactSoftness(WorldHandle world, const ContactSoftness &softness) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.contacts) return;
  ContactCollector &contacts = *it->second.contacts;
  contacts.softness.constantForceMix = std::max(softness.constantForceMix, 0.0f);
  contacts.softness.errorCorrection = std::clamp(softness.errorCorrection, 0.0f, 1.0f);
  contacts.softness.maxCorrectionSpeed = softness.maxCorrectionSpeed;
  contacts.refreshSpring(it->second.springStep);
}

void JoltBackend::drainContacts(WorldHandle world,
                                std::vector<ContactPoint> &out) {
  out.clear();
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.contacts) return;
  it->second.contacts->drain(out);
}

} // namespace x3d::runtime
