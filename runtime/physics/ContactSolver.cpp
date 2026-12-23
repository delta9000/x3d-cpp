// ContactSolver.cpp — §37.4.11 set_contacts as sequential impulses.
#include "ContactSolver.hpp"

#include "x3d/core/X3Denums.hpp"
#include "x3d/nodes/Contact.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace x3d::runtime {

namespace {

using x3d::core::AppliedParametersChoices;

struct V3 {
  double x = 0, y = 0, z = 0;
};
V3 v3(const SFVec3f &v) { return V3{v.x, v.y, v.z}; }
SFVec3f sf(const V3 &v) {
  return SFVec3f{static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(double s, V3 a) { return {s * a.x, s * a.y, s * a.z}; }
double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double length(V3 a) { return std::sqrt(dot(a, a)); }
V3 mul(const SFMatrix3f &m, V3 v) {
  return {m.matrix[0][0] * v.x + m.matrix[0][1] * v.y + m.matrix[0][2] * v.z,
          m.matrix[1][0] * v.x + m.matrix[1][1] * v.y + m.matrix[1][2] * v.z,
          m.matrix[2][0] * v.x + m.matrix[2][1] * v.y + m.matrix[2][2] * v.z};
}
bool finite(V3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// A unit vector perpendicular to unit `n`.
V3 perpendicular(V3 n) {
  const V3 ref = std::abs(n.x) < 0.9 ? V3{1, 0, 0} : V3{0, 1, 0};
  const V3 p = cross(n, ref);
  return (1.0 / length(p)) * p;
}

// A body's solver state: the dynamics read once per solve, the velocities
// changed by the impulses so far, and the impulse total to hand back.
struct Body {
  BodyDynamics d;
  V3 lin, ang;
  V3 impulse, angularImpulse;
};

struct Row {
  V3 dir;
  V3 r1xd, r2xd;  // r × dir for each body (the angular Jacobian)
  double mass = 0; // 1 / (J M^-1 J^T + softness / h)
  double target = 0;
  double accumulated = 0;
};

struct Prepared {
  Body *b1 = nullptr; // null: the immovable world
  Body *b2 = nullptr;
  V3 r1, r2;
  Row normal;
  Row tangent[2];
  double mu[2] = {0, 0};
};

V3 pointVelocity(const Body *b, V3 r) {
  return b ? b->lin + cross(b->ang, r) : V3{};
}

double effectiveInverse(const Body *b, V3 rxd) {
  if (!b) return 0.0;
  return b->d.inverseMass + dot(rxd, mul(b->d.inverseInertia, rxd));
}

void applyRow(Prepared &c, const Row &row, double delta) {
  const V3 p = delta * row.dir; // acts on body2; -p on body1
  if (c.b2) {
    c.b2->lin = c.b2->lin + c.b2->d.inverseMass * p;
    c.b2->ang = c.b2->ang + mul(c.b2->d.inverseInertia, delta * row.r2xd);
    c.b2->impulse = c.b2->impulse + p;
    c.b2->angularImpulse = c.b2->angularImpulse + delta * row.r2xd;
  }
  if (c.b1) {
    c.b1->lin = c.b1->lin - c.b1->d.inverseMass * p;
    c.b1->ang = c.b1->ang - mul(c.b1->d.inverseInertia, delta * row.r1xd);
    c.b1->impulse = c.b1->impulse - p;
    c.b1->angularImpulse = c.b1->angularImpulse - delta * row.r1xd;
  }
}

double relativeSpeed(const Prepared &c, const Row &row) {
  return dot(pointVelocity(c.b2, c.r2) - pointVelocity(c.b1, c.r1), row.dir);
}

Row makeRow(const Prepared &c, V3 dir, double softness, double h) {
  Row row;
  row.dir = dir;
  row.r1xd = cross(c.r1, dir);
  row.r2xd = cross(c.r2, dir);
  const double k = effectiveInverse(c.b1, row.r1xd) + effectiveInverse(c.b2, row.r2xd) +
                   std::max(0.0, softness) / h;
  row.mass = k > 0.0 ? 1.0 / k : 0.0;
  return row;
}

bool has(const std::vector<AppliedParametersChoices> &set, AppliedParametersChoices c) {
  return std::find(set.begin(), set.end(), c) != set.end();
}

} // namespace

ContactConstraint contactConstraint(const nodes::Contact &contact,
                                    const nodes::RigidBodyCollection &collection) {
  ContactConstraint out;
  const auto &ap = contact.getAppliedParameters();
  out.position = contact.getPosition();
  out.normal = contact.getContactNormal();
  out.depth = contact.getDepth();
  out.minBounceSpeed = contact.getMinBounceSpeed();
  if (has(ap, AppliedParametersChoices::BOUNCE)) out.bounce = contact.getBounce();
  out.userFriction = has(ap, AppliedParametersChoices::USER_FRICTION);
  out.frictionDirection = contact.getFrictionDirection();
  if (has(ap, AppliedParametersChoices::FRICTION_COEFFICIENT_2))
    out.friction = contact.getFrictionCoefficients();
  if (has(ap, AppliedParametersChoices::SPEED_1)) out.surfaceSpeed.x = contact.getSurfaceSpeed().x;
  if (has(ap, AppliedParametersChoices::SPEED_2)) out.surfaceSpeed.y = contact.getSurfaceSpeed().y;
  if (has(ap, AppliedParametersChoices::SLIP_1)) out.slip.x = contact.getSlipCoefficients().x;
  if (has(ap, AppliedParametersChoices::SLIP_2)) out.slip.y = contact.getSlipCoefficients().y;
  out.constantForceMix = has(ap, AppliedParametersChoices::CONSTANT_FORCE)
                             ? contact.getSoftnessConstantForceMix()
                             : collection.getConstantForceMix();
  out.errorCorrection = has(ap, AppliedParametersChoices::ERROR_REDUCTION)
                            ? contact.getSoftnessErrorCorrection()
                            : collection.getErrorCorrection();
  return out;
}

std::size_t solveContacts(PhysicsBackend &backend, WorldHandle world,
                          const std::vector<ContactConstraint> &contacts,
                          const ContactSolveSettings &settings) {
  if (contacts.empty() || !(settings.stepTime > 0.0)) return 0;
  const double h = settings.stepTime;
  const double frame = settings.frameTime > 0.0 ? settings.frameTime : h;

  std::map<BodyHandle, Body> bodies;
  std::map<BodyHandle, bool> known;
  auto body = [&](BodyHandle handle) -> Body * {
    auto [it, fresh] = known.emplace(handle, false);
    if (fresh) {
      BodyDynamics d;
      if (backend.getBodyDynamics(world, handle, d)) {
        it->second = true;
        // Solve on the velocities the step will integrate with: gravity and
        // forces act first, so a resting contact holds against them.
        bodies[handle] = Body{d, v3(d.linearVelocity) + h * v3(d.linearAcceleration),
                              v3(d.angularVelocity) + h * v3(d.angularAcceleration), {}, {}};
      }
    }
    return it->second ? &bodies[handle] : nullptr;
  };

  std::vector<Prepared> rows;
  rows.reserve(contacts.size());
  for (const ContactConstraint &c : contacts) {
    V3 n = v3(c.normal);
    const double nl = length(n);
    if (!(nl > 1e-9) || !finite(n) || !finite(v3(c.position)) || !std::isfinite(c.depth))
      continue;
    n = (1.0 / nl) * n;
    Prepared p;
    if (c.body1 != kInvalidBodyHandle && !(p.b1 = body(c.body1))) continue;
    if (c.body2 != kInvalidBodyHandle && !(p.b2 = body(c.body2))) continue;
    if (p.b1 == p.b2) continue; // both the world, or a body against itself
    const double movable = (p.b1 ? p.b1->d.inverseMass : 0.0) + (p.b2 ? p.b2->d.inverseMass : 0.0);
    if (!(movable > 0.0)) continue; // nothing the impulse can move
    const V3 at = v3(c.position);
    if (p.b1) p.r1 = at - v3(p.b1->d.centerOfMass);
    if (p.b2) p.r2 = at - v3(p.b2->d.centerOfMass);

    p.normal = makeRow(p, n, c.constantForceMix, h);
    // Approach speed is negative; above minBounceSpeed it rebounds at
    // bounce times that speed. The depth correction pushes apart at
    // errorCorrection * depth per frame, capped by maxCorrectionSpeed.
    const double approach = relativeSpeed(p, p.normal);
    double target = 0.0;
    if (c.bounce > 0.0f && -approach > c.minBounceSpeed) target = -c.bounce * approach;
    double correction = std::clamp<double>(c.errorCorrection, 0.0, 1.0) *
                        std::max(0.0, double(c.depth)) / frame;
    if (settings.maxCorrectionSpeed >= 0.0f)
      correction = std::min(correction, double(settings.maxCorrectionSpeed));
    p.normal.target = std::max(target, correction);

    // Friction direction 1: the user's, projected onto the contact plane, or
    // the sliding direction, or any tangent.
    V3 t1{};
    if (c.userFriction) t1 = v3(c.frictionDirection) - dot(v3(c.frictionDirection), n) * n;
    if (!(length(t1) > 1e-9) || !finite(t1)) {
      const V3 rel = pointVelocity(p.b2, p.r2) - pointVelocity(p.b1, p.r1);
      t1 = rel - dot(rel, n) * n;
    }
    t1 = length(t1) > 1e-9 ? (1.0 / length(t1)) * t1 : perpendicular(n);
    const V3 t2 = cross(n, t1);
    const float mu[2] = {c.friction.x, c.friction.y};
    const float speed[2] = {c.surfaceSpeed.x, c.surfaceSpeed.y};
    const float slip[2] = {c.slip.x, c.slip.y};
    const V3 dirs[2] = {t1, t2};
    for (int i = 0; i < 2; ++i) {
      p.mu[i] = std::isfinite(mu[i]) ? std::max(0.0f, mu[i]) : 0.0;
      p.tangent[i] = makeRow(p, dirs[i], std::isfinite(slip[i]) ? slip[i] : 0.0, h);
      p.tangent[i].target = std::isfinite(speed[i]) ? speed[i] : 0.0;
    }
    rows.push_back(p);
  }

  const int passes = std::clamp(settings.iterations, 1, kMaxSolverIterations);
  for (int pass = 0; pass < passes; ++pass) {
    for (Prepared &p : rows) {
      Row &n = p.normal;
      const double old = n.accumulated;
      n.accumulated = std::max(0.0, old + (n.target - relativeSpeed(p, n)) * n.mass);
      applyRow(p, n, n.accumulated - old);
      for (int i = 0; i < 2; ++i) {
        if (p.mu[i] <= 0.0) continue;
        Row &t = p.tangent[i];
        const double limit = p.mu[i] * n.accumulated;
        const double before = t.accumulated;
        t.accumulated =
            std::clamp(before + (t.target - relativeSpeed(p, t)) * t.mass, -limit, limit);
        applyRow(p, t, t.accumulated - before);
      }
    }
  }

  for (auto &[handle, b] : bodies) {
    if (b.d.inverseMass <= 0.0f) continue;
    if (length(b.impulse) == 0.0 && length(b.angularImpulse) == 0.0) continue;
    backend.applyImpulse(world, handle, sf(b.impulse), sf(b.angularImpulse));
  }
  return rows.size();
}

} // namespace x3d::runtime
