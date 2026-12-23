#include "ContactReporter.hpp"

#include "X3DExecutionContext.hpp"
#include "x3d/nodes/CollidableOffset.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/CollisionSensor.hpp"
#include "x3d/nodes/CollisionSpace.hpp"
#include "x3d/nodes/Contact.hpp"

#include <algorithm>
#include <any>
#include <map>
#include <memory>
#include <utility>

namespace x3d::runtime {

void ContactReporter::addSensor(x3d::nodes::CollisionSensor *sensor) {
  if (sensor &&
      std::find(sensors_.begin(), sensors_.end(), sensor) == sensors_.end())
    sensors_.push_back(sensor);
}

void ContactReporter::removeSensor(x3d::nodes::CollisionSensor *sensor) {
  sensors_.erase(std::remove(sensors_.begin(), sensors_.end(), sensor), sensors_.end());
  active_.erase(sensor);
}

void ContactReporter::report(const std::vector<ResolvedContact> &contacts,
                             X3DExecutionContext &ctx) {
  for (x3d::nodes::CollisionSensor *sensor : sensors_) {
    reportSensor(sensor, contacts, ctx);
  }
}

void ContactReporter::reportSensor(x3d::nodes::CollisionSensor *sensor,
                                   const std::vector<ResolvedContact> &contacts,
                                   X3DExecutionContext &ctx) {
  // Gate: a disabled sensor / null collider / disabled collection reports
  // nothing this frame (§37.4.4/.4.5). Drop isActive on the active->inactive
  // transition so a downstream route sees the sensor go quiet.
  auto *collection =
      sensor->getEnabled()
          ? dynamic_cast<x3d::nodes::CollisionCollection *>(sensor->getCollider().get())
          : nullptr;
  if (contacts.empty() || !collection || !collection->getEnabled()) {
    setActive(sensor, false, ctx);
    return;
  }

  std::unordered_set<const X3DNode *> watched;
  collectCollidables(collection->getCollidables(), watched);
  visitedSpaces_.clear();  // reset the per-sensor recursion guard

  // Keep contacts with both geometries in the watched set, deduped per
  // collidable pair keeping the deepest, then ordered by pairKey and
  // partKey (deterministic).
  std::map<std::pair<std::uint64_t, std::uint64_t>, const ResolvedContact *> byPair;
  for (const ResolvedContact &c : contacts) {
    if (!watched.count(c.geometry1.get()) ||
        !watched.count(c.geometry2.get()))
      continue;
    const std::pair<std::uint64_t, std::uint64_t> key{c.pairKey, c.partKey};
    auto it = byPair.find(key);
    if (it == byPair.end() || c.depth > it->second->depth)
      byPair[key] = &c;
  }
  if (byPair.empty()) {
    setActive(sensor, false, ctx);
    return;
  }

  std::vector<const ResolvedContact *> ordered;
  ordered.reserve(byPair.size());
  for (auto &kv : byPair) ordered.push_back(kv.second); // already in key order

  MFNode out;
  MFNode intersections;
  std::unordered_set<const X3DNode *> seenGeom;
  out.reserve(ordered.size());
  for (const ResolvedContact *c : ordered) {
    out.push_back(makeContact(*c, *collection));
    addUnique(intersections, seenGeom, c->geometry1);
    addUnique(intersections, seenGeom, c->geometry2);
  }

  ctx.postPhysicalEvent(sensor, "contacts", std::any(out));
  ctx.postPhysicalEvent(sensor, "intersections", std::any(intersections));
  setActive(sensor, true, ctx);
}

void ContactReporter::collectCollidables(const MFNode &nodes,
                                         std::unordered_set<const X3DNode *> &out) {
  for (const SFNode &n : nodes) {
    if (!n) continue;
    if (auto *shape = dynamic_cast<x3d::nodes::CollidableShape *>(n.get())) {
      out.insert(shape);
    } else if (auto *space = dynamic_cast<x3d::nodes::CollisionSpace *>(n.get())) {
      if (visitedSpaces_.insert(space).second)
        collectCollidables(space->getCollidables(), out);
    } else if (auto *offset = dynamic_cast<x3d::nodes::CollidableOffset *>(n.get())) {
      if (visitedSpaces_.insert(offset).second)
        collectCollidables(MFNode{offset->getCollidable()}, out);
    }
  }
}

void ContactReporter::addUnique(MFNode &out, std::unordered_set<const X3DNode *> &seen,
                                const SFNode &n) {
  if (n && seen.insert(n.get()).second) out.push_back(n);
}

SFNode ContactReporter::makeContact(const ResolvedContact &c,
                                    const x3d::nodes::CollisionCollection &col) {
  auto contact = std::make_shared<x3d::nodes::Contact>();
  contact->setPosition(c.position);
  contact->setContactNormal(c.normal);
  contact->setDepth(c.depth);
  contact->setBody1(c.body1);
  contact->setBody2(c.body2);
  contact->setGeometry1(c.geometry1);
  contact->setGeometry2(c.geometry2);
  // Response defaults assigned from the generating CollisionCollection
  // (§37.4.4): all generated contacts inherit the collection's parameters.
  // Use the *Unchecked setters for range-checked fields — the values were
  // already validated on the collection (or kept by a permissive reader), and
  // throwing mid-simulation would be wrong.
  contact->setBounceUnchecked(col.getBounce());
  contact->setMinBounceSpeedUnchecked(col.getMinBounceSpeed());
  contact->setFrictionCoefficientsUnchecked(col.getFrictionCoefficients());
  contact->setSurfaceSpeed(col.getSurfaceSpeed());            // unchecked field
  contact->setSlipCoefficients(col.getSlipFactors());         // unchecked field
  contact->setSoftnessConstantForceMixUnchecked(col.getSoftnessConstantForceMix());
  contact->setSoftnessErrorCorrectionUnchecked(col.getSoftnessErrorCorrection());
  contact->setAppliedParameters(col.getAppliedParameters());
  // frictionDirection left at default — the system computes it unless
  // USER_FRICTION is set (spec-correct to omit here).
  return contact;
}

void ContactReporter::setActive(x3d::nodes::CollisionSensor *sensor, bool active,
                                X3DExecutionContext &ctx) {
  // A sensor that rejoins the scene still holds the state it left with.
  bool &prev = active_.try_emplace(sensor, sensor->getIsActive()).first->second;
  if (prev == active) return;
  prev = active;
  ctx.postPhysicalEvent(sensor, "isActive", std::any(SFBool(active)));
}

} // namespace x3d::runtime
