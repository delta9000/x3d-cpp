#include "JoltBackendDetail.hpp"

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <mutex>
#include <utility>

JPH_SUPPRESS_WARNINGS

using namespace JPH;

namespace x3d::runtime::jolt {

// Jointed bodies overlap where they meet: their contact would fight the joint.
ValidateResult ContactCollector::OnContactValidate(const Body &b1, const Body &b2, RVec3Arg,
                                                   const CollideShapeResult &) {
  if (jointed.empty()) return ValidateResult::AcceptAllContactsForThisBodyPair;
  return jointed.contains(std::minmax<BodyHandle>(b1.GetUserData(), b2.GetUserData()))
             ? ValidateResult::RejectAllContactsForThisBodyPair
             : ValidateResult::AcceptAllContactsForThisBodyPair;
}

void ContactCollector::OnContactAdded(const Body &b1, const Body &b2,
                                      const ContactManifold &manifold,
                                      ContactSettings &ioSettings) {
  applyResponse(b1, b2, manifold, ioSettings);
  record(b1, b2, manifold, ioSettings);
}

void ContactCollector::OnContactPersisted(const Body &b1, const Body &b2,
                                          const ContactManifold &manifold,
                                          ContactSettings &ioSettings) {
  applyResponse(b1, b2, manifold, ioSettings);
  record(b1, b2, manifold, ioSettings);
}

// `contact` is the buffer position record() gave the contact, plus one.
void ContactCollector::OnContactSolved(uint64 contact, float impulse) {
  std::lock_guard<std::mutex> lk(mutex_);
  if (contact <= buffer_.size())
    buffer_[contact - 1].impulse = std::max(bounded(impulse, kMaxImpulse), 0.0f);
}

void ContactCollector::refreshSpring(float h) {
  springStep = h;
  normalSpring = odeSpring(softness.errorCorrection, softness.constantForceMix, h);
  normalSpringMaxPenetration = FLT_MAX;
  if (softness.maxCorrectionSpeed >= 0.0f && softness.errorCorrection > 0.0f && h > 0.0f)
    normalSpringMaxPenetration = softness.maxCorrectionSpeed * h / softness.errorCorrection;
}

void ContactCollector::drain(std::vector<ContactPoint> &out, std::vector<float> *speeds) {
  std::lock_guard<std::mutex> lk(mutex_);
  // Move-assign (not append) — replaces out's contents; the caller need not
  // pre-clear. clear() then normalises the moved-from buffer back to empty.
  out = std::move(buffer_);
  buffer_.clear();
  if (speeds) speeds->swap(linearSpeeds_);
  linearSpeeds_.clear();
}

void ContactCollector::applyResponse(const Body &b1, const Body &b2,
                                     const ContactManifold &manifold,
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
  if (surface == ContactSurface{}) return;
  // The body that carries the other, as ContactSurface defines it.
  const bool firstCarries = b1.IsDynamic() != b2.IsDynamic() ? b2.IsDynamic()
                                                              : b1.GetUserData() < b2.GetUserData();
  const Vec3 normal = firstCarries ? manifold.mWorldSpaceNormal : -manifold.mWorldSpaceNormal;
  Vec3 along1 = Vec3::sAxisX() - normal.GetX() * normal;
  if (along1.LengthSq() < 1.0e-6f) along1 = Vec3::sAxisY() - normal.GetY() * normal;
  along1 = along1.Normalized();
  const Vec3 along2 = along1.Cross(normal);
  // mRelativeLinearSurfaceVelocity is body 2's surface velocity less body 1's.
  const Vec3 carry = surface.speed.x * along1 + surface.speed.y * along2;
  ioSettings.mRelativeLinearSurfaceVelocity = firstCarries ? -carry : carry;
  ioSettings.mFrictionDirection = along1;
  ioSettings.mCombinedFriction2 = surface.friction2;
  ioSettings.mFrictionSlip1 = surface.slip.x;
  ioSettings.mFrictionSlip2 = surface.slip.y;
}

void ContactCollector::record(const Body &b1, const Body &b2,
                              const ContactManifold &manifold, ContactSettings &ioSettings) {
  ContactPoint cp;
  cp.bodyA = b1.GetUserData();
  cp.bodyB = b2.GetUserData();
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
  for (uint i = 0; i < manifold.mRelativeContactPointsOn1.size(); ++i) {
    const RVec3 at = manifold.GetWorldSpaceContactPointOn1(i);
    const float closing = n.Dot(b1.GetPointVelocity(at) - b2.GetPointVelocity(at));
    cp.approachSpeed = std::max(cp.approachSpeed, bounded(closing, kMaxImpulse));
  }
  std::lock_guard<std::mutex> lk(mutex_);
  buffer_.push_back(cp);
  const float linear = n.Dot(b1.GetLinearVelocity() - b2.GetLinearVelocity());
  linearSpeeds_.push_back(std::max(0.0f, bounded(linear, kMaxImpulse)));
  ioSettings.mImpulseUserData = buffer_.size();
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

void JoltBackend::setContactSurface(WorldHandle world, const ContactSurface &surface) {
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.contacts) return;
  auto slip = [](float v) { return std::max(jolt::bounded(v, jolt::kMaxSlip), 0.0f); };
  it->second.contacts->surface = ContactSurface{
      SFVec2f{jolt::bounded(surface.speed.x, jolt::kMaxLinearSpeed),
              jolt::bounded(surface.speed.y, jolt::kMaxLinearSpeed)},
      SFVec2f{slip(surface.slip.x), slip(surface.slip.y)},
      surface.friction2 < 0.0f ? -1.0f : jolt::bounded(surface.friction2, jolt::kMaxFriction)};
}

bool JoltBackend::Impl::drainContactsWithLinearSpeeds(WorldHandle world,
                                                       std::vector<ContactPoint> &out,
                                                       std::vector<float> &speeds) {
  auto it = worlds.find(world);
  if (it == worlds.end()) return false;
  it->second.contacts->drain(out, &speeds);
  return true;
}

void JoltBackend::drainContacts(WorldHandle world,
                                std::vector<ContactPoint> &out) {
  out.clear();
  auto it = impl_->worlds.find(world);
  if (it == impl_->worlds.end() || !it->second.contacts) return;
  it->second.contacts->drain(out);
}

} // namespace x3d::runtime
