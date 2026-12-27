#include "JointGroup.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <utility>

namespace x3d::runtime::jolt {
using JPH::Body;
using JPH::DVec3;
using JPH::Mat44;
using JPH::Vec3;
using Row = JointConstraint::Row;

void JointGroup::rebuild(std::vector<JointGroup> &groups,
                         const std::vector<JPH::Ref<JointConstraint>> &constraints) {
  // A static or kinematic body supplies prescribed motion. Different joints
  // on one such support cannot transfer impulses through it.
  struct Incident {
    std::vector<std::size_t> edges;
    std::size_t node{}, firstLink{};
    bool seen = false;
  };
  std::unordered_map<Body *, Incident> incident;
  for (std::size_t i = 0; i < constraints.size(); ++i) {
    auto *c = constraints[i].GetPtr();
    if (!c) continue;
    c->group_ = nullptr;
    if (!c->GetEnabled()) continue;
    for (Body *body : {c->GetBody1(), c->GetBody2()})
      if (body->IsDynamic()) incident[body].edges.push_back(i);
  }
  groups.clear();
  // Breadth first, in handle order. Starting from an end keeps a path
  // tridiagonal in joint blocks regardless of the order it was authored in.
  std::vector<bool> queued(constraints.size());
  std::vector<std::size_t> queue;
  const auto visit = [&](std::size_t seed) {
    JointGroup group;
    queue.clear();
    queue.push_back(seed);
    queued[seed] = true;
    for (std::size_t i = 0; i < queue.size(); ++i) {
      auto *joint = constraints[queue[i]].GetPtr();
      std::size_t first = i;
      // The search starts at a support if present. An edge that introduces
      // no dynamic body closes a loop, possibly through a second support.
      bool closesLoop = true;
      const auto node = [&](Body *body) {
        if (body->IsDynamic()) {
          auto &at = incident.at(body);
          if (at.seen) {
            first = std::min(first, at.firstLink);
            return at.node;
          }
          closesLoop = false;
          at.seen = true;
          at.node = group.nodes_.size();
          at.firstLink = i;
          for (auto next : at.edges) {
            if (queued[next]) continue;
            queued[next] = true;
            queue.push_back(next);
          }
        }
        group.nodes_.push_back({body});
        return group.nodes_.size() - 1;
      };
      const auto a = node(joint->GetBody1());
      const auto b = node(joint->GetBody2());
      group.closed_ |= closesLoop;
      group.links_.push_back({joint, a, b, first});
      group.width_ = std::max(group.width_, i - first + 1);
    }
    // Bound the work and storage per joint even on a very high-degree hub.
    // Wider components retain the ordinary iterative solve in their entirety.
    constexpr std::size_t maxBandJoints = 8;
    if (group.links_.size() > 1 && group.width_ <= maxBandJoints)
      groups.push_back(std::move(group));
  };
  for (int pass = 0; pass < 3; ++pass) {
    for (std::size_t i = 0; i < constraints.size(); ++i) {
      auto *c = constraints[i].GetPtr();
      if (!c || queued[i] || !c->GetEnabled()) continue;
      const auto degree = [&](Body *b) { return b->IsDynamic() ? incident.at(b).edges.size() : 0; };
      const auto a = degree(c->GetBody1()), b = degree(c->GetBody2());
      if (a <= 1 && b <= 1) continue;
      // Prefer a prescribed end, then a free end, then any joint in a loop.
      if (pass == 0 && a && b) continue;
      if (pass == 1 && a > 1 && b > 1) continue;
      visit(i);
    }
  }
  // Publish addresses only once the vector has finished growing.
  for (auto &group : groups) {
    group.width_ *= JointConstraint::kMaxRows;
    group.equations_.resize(group.links_.size() * JointConstraint::kMaxRows);
    group.lower_.resize(group.equations_.size() * group.width_);
    for (const auto &link : group.links_) link.joint->group_ = &group;
  }
}

void JointGroup::updateActivity() {
  active_ = std::any_of(nodes_.begin(), nodes_.end(), [](const Node &n) { return n.body->IsActive(); });
}

namespace {

// M^-1 times one side of a Jacobian row. Long arms magnify the angular
// terms, which subsequently cancel, so form the products in double too.
struct Response {
  DVec3 linear, angular;

  double dot(const Row &r, bool first) const {
    return linear.Dot(DVec3(first ? r.lin1 : r.lin2)) + angular.Dot(DVec3(first ? r.ang1 : r.ang2));
  }
};

} // namespace

// Project onto principal axes in double. Forming the world tensor in float
// can break its symmetry, especially on a long, thin body with two supports.
DVec3 JointGroup::Node::inverseInertia(DVec3 torque) const {
  return axes[0] * axes[0].Dot(torque) + axes[1] * axes[1].Dot(torque) +
         axes[2] * axes[2].Dot(torque);
}

// J M^-1 J^T + softness and its LDL^T factor fit in the same band.
// On an open path only the previous joint and the current one contribute.
void JointGroup::factor(bool position) {
  constexpr double tolerance = 64 * std::numeric_limits<double>::epsilon();
  bool homogeneous = closed_ && !position;
  // A first-order rotation misses a point on a long arm by O(angle^2).
  // These errors can all add in a taut span. For pose projection only,
  // limit the response at each anchor due to rotation to 1/sqrt(N) of
  // its translational response, bounding the sum of the quadratic terms.
  const double span = position && fixedSpan_ ? std::sqrt(double(links_.size())) : 0.0;
  for (Node &n : nodes_) {
    if (n.body->IsKinematic()) homogeneous = false;
    if (!n.body->IsDynamic()) continue;
    const auto &motion = *n.body->GetMotionProperties();
    n.invMass = motion.GetInverseMass();
    const Mat44 rotation = Mat44::sRotation(n.body->GetRotation() * motion.GetInertiaRotation());
    const Vec3 inv = motion.GetInverseInertiaDiagonal();
    const double limit = span > 0 && n.reachSq > 0 ? n.invMass / (span * n.reachSq)
                                                   : std::numeric_limits<double>::max();
    for (int i = 0; i < 3; ++i)
      n.axes[i] = DVec3(rotation.GetColumn3(i)) * std::sqrt(std::min(double(inv[i]), limit));
  }
  if (homogeneous) {
    for (const auto &link : links_) {
      const auto &s = link.joint->system_;
      for (int r = 0; r < s.count; ++r)
        if (s.rows[r].softness > 0.0f) homogeneous = false;
    }
  }
  // A rigid loop with stationary supports admits zero velocity on every
  // row. The lever of a reaction can grow with the number of links, and
  // its contribution to J M^-1 J^T with the square of that number. Scale
  // the diagonal perturbation down accordingly so the support does not
  // give under load, keeping it above the pivot cutoff. Position errors,
  // moving supports and springs can demand incompatible corrections on
  // nearly redundant rows. Keep the full pose precision guard for those.
  double regularization = std::numeric_limits<float>::epsilon();
  if (homogeneous) {
    const double n = static_cast<double>(links_.size());
    regularization = std::max(4 * tolerance, regularization / (n * n));
  }
  std::size_t i = 0;
  for (std::size_t index = 0; index < links_.size(); ++index) {
    auto &link = links_[index];
    auto &s = link.joint->system_;
    link.firstRow = i;
    const Node &a = nodes_[link.a], &b = nodes_[link.b];
    for (int r = 0; r < s.count; ++r, ++i) {
      const Row &row = s.rows[r];
      const Response one{DVec3(row.lin1) * a.invMass, a.inverseInertia(DVec3(row.ang1))};
      const Response two{DVec3(row.lin2) * b.invMass, b.inverseInertia(DVec3(row.ang2))};
      auto &eq = equations_[i];
      eq.first = links_[link.firstLink].firstRow;
      auto *lower = &lower_[i * width_];
      // Assemble the lower triangle from contributions on shared bodies.
      for (std::size_t l = link.firstLink; l <= index; ++l) {
        const auto &other = links_[l];
        const auto &t = other.joint->system_;
        for (int k = 0; k < t.count && other.firstRow + k <= i; ++k) {
          double v = 0;
          if (link.a == other.a) v += one.dot(t.rows[k], true);
          if (link.a == other.b) v += one.dot(t.rows[k], false);
          if (link.b == other.a) v += two.dot(t.rows[k], true);
          if (link.b == other.b) v += two.dot(t.rows[k], false);
          lower[i - (other.firstRow + k)] = v;
        }
      }
      lower[0] += row.softness;
      const double diagonal = lower[0];
      // Subsequent iterations still use the original residual and softness.
      if (closed_) lower[0] += regularization * diagonal;
      for (std::size_t j = eq.first; j <= i; ++j) {
        double &v = lower[i - j];
        for (std::size_t k = std::max(eq.first, equations_[j].first); k < j; ++k)
          v -= lower[i - k] * lower_[j * width_ + j - k] * equations_[k].d;
        if (j < i) v *= equations_[j].invD;
      }
      // A long lever can have a small independent pivot. Test at the
      // precision of the products and discard only dependent rows.
      const bool held = !(lower[0] > tolerance * diagonal) || !std::isfinite(lower[0]);
      eq.d = held ? 0.0 : lower[0];
      eq.invD = s.invD[r] = held ? 0.0 : 1.0 / lower[0];
    }
  }
  count_ = i;
}

bool JointGroup::solve() {
  for (std::size_t i = 0; i < count_; ++i) {
    auto &eq = equations_[i];
    for (std::size_t j = eq.first; j < i; ++j) eq.x -= lower_[i * width_ + i - j] * equations_[j].x;
  }
  for (std::size_t i = 0; i < count_; ++i) equations_[i].x *= equations_[i].invD;
  bool applied = false;
  for (std::size_t i = count_; i-- > 0;) {
    const auto &eq = equations_[i];
    applied |= eq.x != 0.0;
    for (std::size_t j = eq.first; j < i; ++j) equations_[j].x -= lower_[i * width_ + i - j] * eq.x;
  }
  return applied;
}

namespace {

// To the nearest float. Jolt's own conversion rounds x and y differently on ARM.
Vec3 toFloat(DVec3 v) {
  return Vec3(static_cast<float>(v.GetX()), static_cast<float>(v.GetY()), static_cast<float>(v.GetZ()));
}

} // namespace

// Sum opposing impulses before rounding to single precision or rotating a
// body. Applying the two sides separately loses the small net torque.
void JointGroup::apply(bool position) {
  for (Node &n : nodes_) n.linear = n.angular = DVec3::sZero();
  std::size_t i = 0;
  for (const auto &link : links_) {
    const auto &joint = *link.joint;
    Node &a = nodes_[link.a], &b = nodes_[link.b];
    for (int r = 0; r < joint.system_.count; ++r) {
      const Row &row = joint.system_.rows[r];
      const double x = equations_[i++].x;
      a.linear += DVec3(row.lin1) * x;
      a.angular += DVec3(row.ang1) * x;
      b.linear += DVec3(row.lin2) * x;
      b.angular += DVec3(row.ang2) * x;
    }
  }
  for (Node &n : nodes_) {
    if (!n.body->IsDynamic()) continue;
    const Vec3 linear = toFloat(n.linear * n.invMass);
    const Vec3 angular = toFloat(n.inverseInertia(n.angular));
    if (position) {
      n.body->AddPositionStep(linear);
      n.body->AddRotationStep(angular);
    } else {
      n.body->GetMotionProperties()->AddLinearVelocityStep(linear);
      n.body->GetMotionProperties()->AddAngularVelocityStep(angular);
    }
  }
}

// A span between stationary supports can run out of slack. Only use the
// point-anchor predictor when all three translations are hard locks, with
// the original anchor levers (no slider, welded frame or suspension).
bool JointGroup::prepareFixedSpan() {
  // A path starting at one support has only adjacent joint blocks. A
  // branch has at least three sharing a body. Exclude single bodies and
  // pairs with no interior body between the two supported ones.
  if (!closed_ || width_ > 2 * JointConstraint::kMaxRows || links_.size() < 4) return false;
  int supports = 0;
  for (Node &n : nodes_) {
    n.reachSq = 0;
    if (n.body->IsKinematic()) return false;
    if (n.body->IsStatic()) ++supports;
  }
  if (supports != 2) return false;
  for (const auto &link : links_) {
    const auto &joint = *link.joint;
    if (!joint.locksPoint() || joint.system_.rows[0].softness > 0.0f) return false;
    auto &a = nodes_[link.a], &b = nodes_[link.b];
    a.reachSq = std::max(a.reachSq, DVec3(joint.local1_).LengthSq());
    b.reachSq = std::max(b.reachSq, DVec3(joint.local2_).LengthSq());
  }
  return true;
}

void JointGroup::setup(float deltaTime) {
  hasSoftAnchors_ = false;
  for (const auto &link : links_) {
    auto *joint = link.joint;
    joint->setupVelocityRows(deltaTime);
    hasSoftAnchors_ |= joint->predictionStep_ != 0.0f;
  }
  fixedSpan_ = prepareFixedSpan();
  velocityIteration_ = 0;
  if (!hasSoftAnchors_) factor(false);
}

void JointGroup::warmStart(float ratio) {
  // Jolt first permits velocity reads here. Predict before replaying any
  // impulses and factor the same rows that will be used in the solve.
  if (hasSoftAnchors_) {
    // A shared body must use one linearization across its incident joints.
    if (std::all_of(links_.begin(), links_.end(),
                    [](const Link &link) { return link.joint->canPredictAnchorMotion(); })) {
      for (const auto &link : links_)
        if (link.joint->predictionStep_ != 0.0f)
          link.joint->predictAnchorMotion(link.joint->predictionStep_);
    }
    factor(false);
  }
  std::size_t i = 0;
  for (const auto &link : links_) {
    auto *joint = link.joint;
    // In a loop the split of the reaction among redundant joints need
    // not be unique. Replaying last step's large opposing impulses after
    // the axes have moved can give a spurious kick.
    joint->warmStart(closed_ ? 0.0f : ratio);
    for (int r = 0; r < joint->system_.count; ++r) equations_[i++].x = joint->total_[r];
  }
  apply(false);
}

bool JointGroup::solveVelocity(float deltaTime) {
  // A straight span admits instantaneous transverse velocities that extend
  // it over a finite step. Predict the mid-step arms from the first solved
  // rates, then use those arms for all remaining velocity iterations.
  if (fixedSpan_ && velocityIteration_++ == 1) {
    for (const auto &link : links_) link.joint->predictAnchorMotion(deltaTime);
    factor(false);
  }
  bool applied = false;
  for (const auto &link : links_) applied |= link.joint->solveMotors(deltaTime);
  std::size_t i = 0;
  for (const auto &link : links_) {
    auto *joint = link.joint;
    const auto &a = *joint->GetBody1(), &b = *joint->GetBody2();
    for (int r = 0; r < joint->system_.count; ++r) {
      const auto &row = joint->system_.rows[r];
      const double rate = DVec3(row.lin1).Dot(DVec3(a.GetLinearVelocity())) +
                          DVec3(row.ang1).Dot(DVec3(a.GetAngularVelocity())) +
                          DVec3(row.lin2).Dot(DVec3(b.GetLinearVelocity())) +
                          DVec3(row.ang2).Dot(DVec3(b.GetAngularVelocity()));
      equations_[i++].x = -(rate + double(row.bias) * row.error + row.softness * joint->total_[r]);
    }
  }
  applied |= solve();
  i = 0;
  for (const auto &link : links_) {
    auto *joint = link.joint;
    for (int r = 0; r < joint->system_.count; ++r) joint->total_[r] += equations_[i++].x;
    joint->saveImpulse();
  }
  apply(false);
  return applied;
}

bool JointGroup::solvePosition(float deltaTime, float baumgarte) {
  // Soft rows correct their own error through velocity bias. In a loop,
  // nearly redundant hard rows can otherwise rotate a body about its centre
  // and stretch a soft support at the far end. Keep its compliance in the
  // projection with zero target displacement. Only hard errors drive it.
  bool moved = false;
  std::size_t i = 0;
  for (const auto &link : links_) {
    auto *joint = link.joint;
    auto &s = joint->system_;
    s.count = joint->Rows(deltaTime, s.rows);
    for (int r = 0; r < s.count; ++r) {
      const auto &row = s.rows[r];
      const float error = row.softness > 0.0f ? 0.0f : row.error;
      moved |= error != 0.0f;
      equations_[i++].x = -double(baumgarte) * error;
    }
  }
  if (!moved) return false;
  factor(true);
  if (!solve()) return false;
  apply(true);
  return true;
}

} // namespace x3d::runtime::jolt
