#ifndef X3D_RUNTIME_FOLLOWER_SYSTEM_HPP
#define X3D_RUNTIME_FOLLOWER_SYSTEM_HPP
#include "FollowerArith.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"
#include <algorithm>
#include <any>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace x3d::nodes {
class ColorChaser;
class ColorDamper;
class CoordinateChaser;
class CoordinateDamper;
class OrientationChaser;
class OrientationDamper;
class PositionChaser;
class PositionChaser2D;
class PositionDamper;
class PositionDamper2D;
class ScalarChaser;
class ScalarDamper;
class TexCoordChaser2D;
class TexCoordDamper2D;
} // namespace x3d::nodes

namespace x3d::runtime {

namespace detail {
// Before the first tick. A host clock can be negative, never infinite.
inline constexpr double kUnstarted = -std::numeric_limits<double>::infinity();
double damperCoefficient(double dt, double tau);
float chaserResponse(double now, double start, double duration);
} // namespace detail

/// DamperSystem<NodeT, ValueT> — §39.3.2 IIR damper cascade.
///
/// Models a cascade of `order` first-order IIR lerp-filters each driven with
/// α = exp(-dt/τ).  When order==0 or τ<=0 the output is a passthrough
/// (immediate snap to destination, then isActive=false).  Convergence is
/// tested before the update step (the end-of-transition snap fires before the
/// next filter pass) using FollowerArith<ValueT>::dist against the per-filter
/// tolerance.  set_value resets all filter states to the received value and
/// restarts the transition towards the destination that is set.
template <typename NodeT, typename ValueT>
class DamperSystem : public System {
  using Filter = FollowerState<ValueT>;
  struct Entry {
    NodeT *node;
    std::vector<typename Filter::State> filters; // size order+1; [0] = input (destination)
    ValueT destination;
    bool active = false;
    bool restart = false; // set_value stopped a transition; the next one starts on a later tick
    double lastTick = detail::kUnstarted;
    double settled = detail::kUnstarted; // timestamp whose output is final: no further step in it
    ValueT held; // the destination at the end of the previous timestamp
  };
  std::vector<std::unique_ptr<Entry>> entries_;

  // An input makes this timestamp's output final. One that comes before the
  // context's first tick has no time yet: the first tick starts the transition.
  static void settleNow(Entry &e, const X3DExecutionContext &ctx) {
    if (ctx.tickGeneration() == 0 && e.lastTick == detail::kUnstarted) return;
    e.lastTick = e.settled = ctx.now();
  }

  static float toleranceOf(const NodeT &node) {
    const float tolerance = node.getTolerance();
    return tolerance < 0 ? 0.001f : tolerance;
  }

public:
  ~DamperSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    auto *d = dynamic_cast<NodeT *>(node);
    if (!d) return;
    auto e = std::make_unique<Entry>();
    e->node = d;
    int order = std::clamp(d->getOrder(), 0, 5); // the field range is [0,5]
    const auto &initial = d->getInitialValue();
    e->destination = d->getInitialDestination();
    e->held = e->destination;
    // Run the first convergence check before publishing an active transition.
    // A passthrough or already converged filter settles at initialization.
    using Arith = FollowerArith<ValueT>;
    const bool initiallyActive = order > 0 && d->getTau() > 0.0 &&
        Arith::dist(Arith::reshapeLike(initial, e->destination), e->destination) > toleranceOf(*d);
    e->filters.assign(order + 1, Filter::widen(initiallyActive ? initial : e->destination));
    e->active = initiallyActive;
    Entry *ep = e.get();
    entries_.push_back(std::move(e));
    // Emit isActive `TRUE` now if initial transition is pending (§39 requires
    // isActive to go `TRUE` when a transition begins).
    if (initiallyActive) {
      d->emitIsActive(SFBool{true});
      ctx.postPhysicalEvent(d, "isActive", {});
    } else {
      // ISO/IEC 19775-1 39.3.2–3: publish the settled value once.
      // Read the value when that event drains. A native set_value before
      // the first drain can already have replaced the initialized sample.
      d->emitValue_changed(d->getInitialDestination());
      ctx.postPhysicalEvent(d, "value_changed", {});
    }
    // set_destination: update target, activate if not already active.
    d->setOnSet_destinationHandler(ctx.guardCallback(*this, [ep, d, &ctx](const ValueT &v) {
      ep->destination = v;
      if (std::clamp(d->getOrder(), 0, 5) == 0 || d->getTau() <= 0.0) {
        // §39.3.2: order 0 or tau 0 forwards the destination directly.
        for (auto &f : ep->filters) f = Filter::widen(v);
        ep->held = v;
        ep->restart = false;
        d->emitValue_changed(v);
        ctx.postPhysicalEvent(d, "value_changed", std::any(v));
        if (ep->active) {
          ep->active = false;
          d->emitIsActive(false);
          ctx.postPhysicalEvent(d, "isActive", std::any(SFBool{false}));
        }
        return;
      }
      if (!ep->active && !ep->restart) {
        // The filters rest at the old destination: the first step is the next tick.
        ep->held = v;
        settleNow(*ep, ctx);
        ep->active = true;
        d->emitIsActive(SFBool{true});
        ctx.postPhysicalEvent(d, "isActive", std::any(SFBool{true}));
      }
    }));
    // set_value (§39.3.3): stop the transition, output v, then start a new
    // transition from v towards the destination that is currently set. A
    // stopped transition sends isActive FALSE now, and an output sends one event
    // per timestamp, so the new transition's TRUE follows on the next tick.
    d->setOnSet_valueHandler(ctx.guardCallback(*this, [ep, d, &ctx](const ValueT &v) {
      for (auto &f : ep->filters) f = Filter::widen(v);
      settleNow(*ep, ctx); // the next tick moves from v
      d->emitValue_changed(v);
      ctx.postPhysicalEvent(d, "value_changed", std::any(v));
      const bool wasActive = ep->active;
      const bool moves =
          FollowerArith<ValueT>::dist(FollowerArith<ValueT>::reshapeLike(v, ep->destination), ep->destination) > 0.0f;
      ep->restart = false;
      if (wasActive) {
        ep->active = false;
        ep->restart = moves;
        d->emitIsActive(SFBool{false});
        ctx.postPhysicalEvent(d, "isActive", std::any(SFBool{false}));
      } else if (moves) {
        ep->active = true;
        d->emitIsActive(SFBool{true});
        ctx.postPhysicalEvent(d, "isActive", std::any(SFBool{true}));
      }
    }));
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    auto *n = dynamic_cast<NodeT *>(node);
    if (!n) return;
    n->setOnSet_destinationHandler({});
    n->setOnSet_valueHandler({});
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
        [n](const auto &e) { return e->node == n; }), entries_.end());
  }

  // §39.2: the output follows the events received at earlier times, so the
  // step into a timestamp chases the destination held since the previous one.
  void beginTick(double, X3DExecutionContext &) override {
    for (auto &e : entries_) e->held = e->destination;
  }

  // §39.3.2: one step per timestamp, after its inputs: a set_value in it
  // replaces the step, and the step is the output's one event.
  void endTick(double now, X3DExecutionContext &ctx) override {
    for (auto &e : entries_) {
      if (e->restart && now > e->lastTick) {
        e->restart = false;
        e->active = true;
        e->node->emitIsActive(SFBool{true});
        ctx.postPhysicalEvent(e->node, "isActive", std::any(SFBool{true}));
      }
      if (!e->active) {
        e->lastTick = now;
        continue;
      }
      if (e->settled == now) continue; // set_value or a start in this timestamp
      e->settled = now;
      // The transition starts at the first tick that sees it, whatever the
      // host's clock origin (an epoch-based clock would otherwise snap it).
      double dt = e->lastTick == detail::kUnstarted ? 0.0 : now - e->lastTick;
      e->lastTick = now;
      NodeT *d = e->node;
      int order = std::clamp(d->getOrder(), 0, 5); // the field range is [0,5]
      double tau = d->getTau();
      const float tol = toleranceOf(*d); // §39.3.2: use the default for a negative tolerance

      // Passthrough: order==0 or tau<=0 → snap immediately.
      if (order == 0 || tau <= 0.0) {
        d->emitValue_changed(e->destination);
        ctx.postPhysicalEvent(d, "value_changed", std::any(e->destination));
        e->active = false;
        d->emitIsActive(false);
        ctx.postPhysicalEvent(d, "isActive", std::any(SFBool{false}));
        continue;
      }

      // Resize filter bank if order changed at runtime.
      if ((int)e->filters.size() != order + 1)
        e->filters.assign(order + 1, Filter::widen(e->destination));

      // Drive filter[0] with the destination held since the previous tick.
      e->filters[0] = Filter::widen(e->held);

      // Reconcile inner filter shapes to the destination's length (MF broadcast fix).
      // For SF/scalar types reshapeLike is a no-op; for MF it broadcasts a length-1
      // seed to length-N so the cascade produces output that can converge element-wise.
      const auto shape = Filter::widen(e->destination);
      for (int i = 1; i <= order; ++i)
        e->filters[i] = Filter::reshapeLike(e->filters[i], shape);

      // §39.3.2: test convergence before the update pass.
      bool done = true;
      for (int i = 1; i <= order && done; ++i)
        done = Filter::settled(e->filters[i], e->filters[i - 1], tol);

      if (done) {
        // Snap all filters to the destination reached. A destination that
        // arrived in this timestamp starts the next transition from there.
        for (int i = 1; i <= order; ++i) e->filters[i] = e->filters[0];
        d->emitValue_changed(e->held);
        ctx.postPhysicalEvent(d, "value_changed", std::any(e->held));
        if (FollowerArith<ValueT>::dist(e->held, e->destination) > 0.0f) continue;
        e->active = false;
        d->emitIsActive(false);
        ctx.postPhysicalEvent(d, "isActive", std::any(SFBool{false}));
        continue;
      }

      // IIR cascade: each filter lerps toward the previous with α=e^(-dt/τ).
      const double a = detail::damperCoefficient(dt, tau);
      for (int i = 1; i <= order; ++i)
        e->filters[i] = Filter::step(e->filters[i - 1], e->filters[i], a);

      ValueT out = Filter::narrow(e->filters[order]);
      d->emitValue_changed(out);
      ctx.postPhysicalEvent(d, "value_changed", std::any(std::move(out)));
    }
  }
};

/// ChaserSystem<NodeT, ValueT> — §39.3.1 finite impulse response chaser.
///
/// Each destination delta contributes an independent cosine-shaped duration-long tap.
/// Exactly at t = startTime + duration the output equals destination and the
/// transition ends (isActive → false).  duration≤0 → immediate snap.
/// set_value jumps the output and restarts the transition towards the
/// destination that is set.
template <typename NodeT, typename ValueT>
class ChaserSystem : public System {
  using Arith = FollowerArith<ValueT>;
  using Delta = typename Arith::Delta;
  struct Entry {
    struct Tap { Delta delta; ValueT destination; double startTime; };
    NodeT *node;
    ValueT baseline, destination;
    std::vector<Tap> taps;
    bool active = false;
    bool restart = false; // set_value stopped a transition; the next one starts on a later tick
    double lastTick = detail::kUnstarted; // the current timestamp once the tick began
    std::optional<double> settled; // timestamp whose output a set_value already sent
    bool stoppedAtReset = false;
  };
  std::vector<std::unique_ptr<Entry>> entries_;
  // Overlapping transitions kept per Chaser. Past this, the oldest transition
  // completes early, so a long duration under a fast destination stream costs
  // bounded work per tick.
  static constexpr std::size_t kMaxTaps = 1024;
  // Elements kept across a Chaser's transitions (each holds a delta and a
  // destination): an MF destination stream ends older transitions early
  // instead of holding kMaxTaps copies of a large array.
  static constexpr std::size_t kMaxTapElements = std::size_t{1} << 22;

  static void pushTap(Entry &e, typename Entry::Tap tap) {
    e.taps.push_back(std::move(tap));
    std::size_t elements = 0;
    for (const auto &t : e.taps) elements += followerWeight(t.destination);
    while (e.taps.size() > 1 && (e.taps.size() > kMaxTaps || elements > kMaxTapElements)) {
      elements -= followerWeight(e.taps.front().destination);
      e.baseline = e.taps.front().destination;
      e.taps.erase(e.taps.begin());
    }
  }

public:
  ~ChaserSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    auto *c = dynamic_cast<NodeT *>(node);
    if (!c) return;
    auto e = std::make_unique<Entry>();
    e->node = c;
    e->baseline = c->getInitialValue();
    e->destination = c->getInitialDestination();
    bool initiallyActive = FollowerArith<ValueT>::dist(e->baseline, e->destination) > 0.0f;
    if (initiallyActive) {
      ValueT start = FollowerArith<ValueT>::reshapeLike(e->baseline, e->destination);
      // Represent the initial change as a tap from initialValue to initialDestination.
      Delta delta = Arith::delta(start, e->destination);
      e->taps.push_back({delta, e->destination, detail::kUnstarted});
    }
    e->active = initiallyActive;
    Entry *ep = e.get();
    entries_.push_back(std::move(e)); // push before handlers capture ep

    if (initiallyActive) {
      c->emitIsActive(SFBool{true});
      ctx.postPhysicalEvent(c, "isActive", {});
    } else {
      c->emitValue_changed(c->getInitialValue());
      ctx.postPhysicalEvent(c, "value_changed", {});
    }

    // Keep each event's delta; transitions inside duration add independently.
    c->setOnSet_destinationHandler(ctx.guardCallback(*this, [ep, c, &ctx](const ValueT &v) {
      const bool resetNow = ep->settled == ep->lastTick;
      // §39.3.3: a destination in the same timestamp as set_value replaces
      // the reset's provisional tap. Composing two scaled rotation deltas
      // would retain the old destination in the resulting motion.
      ValueT previous = Arith::reshapeLike(resetNow ? ep->baseline : ep->destination, v);
      const bool moves = !resetNow || Arith::dist(previous, v) > 0.0f;
      if (resetNow) {
        ep->taps.clear();
        ep->restart = moves && ep->stoppedAtReset;
      }
      if (moves)
        pushTap(*ep, {Arith::delta(previous, v), v, ep->lastTick});
      ep->destination = v;
      if (moves && !ep->active && !ep->restart) {
        ep->active = true;
        c->emitIsActive(SFBool{true});
        ctx.postPhysicalEvent(c, "isActive", std::any(SFBool{true}));
      }
    }));

    // set_value (§39.3.3): stop the transition, output v, then start a new
    // transition from v towards the destination that is currently set, shaped
    // as if set_destination had just arrived with that destination. A stopped
    // transition sends isActive FALSE now, and an output sends one event per
    // timestamp, so the new transition's TRUE follows on the next tick.
    c->setOnSet_valueHandler(ctx.guardCallback(*this, [ep, c, &ctx](const ValueT &v) {
      ep->baseline = v;
      ep->taps.clear();
      ep->settled = ep->lastTick; // the value is this timestamp's output
      c->emitValue_changed(v);
      ctx.postPhysicalEvent(c, "value_changed", std::any(v));
      const bool wasActive = ep->active;
      ep->stoppedAtReset = wasActive;
      ValueT start = Arith::reshapeLike(v, ep->destination);
      const bool moves = Arith::dist(start, ep->destination) > 0.0f;
      if (moves)
        ep->taps.push_back({Arith::delta(start, ep->destination), ep->destination, ep->lastTick});
      ep->restart = false;
      if (wasActive) {
        ep->active = false;
        ep->restart = moves;
        c->emitIsActive(SFBool{false});
        ctx.postPhysicalEvent(c, "isActive", std::any(SFBool{false}));
      } else if (moves) {
        ep->active = true;
        c->emitIsActive(SFBool{true});
        ctx.postPhysicalEvent(c, "isActive", std::any(SFBool{true}));
      }
    }));
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    auto *n = dynamic_cast<NodeT *>(node);
    if (!n) return;
    n->setOnSet_destinationHandler({});
    n->setOnSet_valueHandler({});
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
        [n](const auto &e) { return e->node == n; }), entries_.end());
  }

  // Events received in a timestamp, by the host's batch, a ROUTE or a Script,
  // all take the timestamp's time (Equation 1's T_n).
  void beginTick(double now, X3DExecutionContext &) override {
    for (auto &e : entries_) {
      e->lastTick = now;
      // Taps queued before the first tick start now, whatever the clock origin.
      for (auto &tap : e->taps)
        if (tap.startTime == detail::kUnstarted) tap.startTime = now;
    }
  }

  // The output once the timestamp's inputs are known: one value_changed per
  // timestamp, and a set_value in it is that value.
  void endTick(double now, X3DExecutionContext &ctx) override {
    for (auto &e : entries_) {
      NodeT *c = e->node;
      if (e->settled == now) continue;
      if (e->restart) {
        e->restart = false;
        e->active = true;
        c->emitIsActive(SFBool{true});
        ctx.postPhysicalEvent(c, "isActive", std::any(SFBool{true}));
      }
      e->lastTick = now;
      for (auto &tap : e->taps)
        if (tap.startTime == detail::kUnstarted) tap.startTime = now;
      double D = c->getDuration();
      ValueT out = e->baseline;
      while (!e->taps.empty() && (D <= 0.0 || now >= e->taps.front().startTime + D)) {
        e->baseline = e->taps.front().destination;
        e->taps.erase(e->taps.begin());
      }
      if (e->taps.empty() && !e->active) continue;
      out = e->baseline;
      for (const auto &tap : e->taps) {
        // A longer destination extends the output as its delta was taken.
        if (followerWeight(out) != followerWeight(tap.destination))
          out = Arith::reshapeLike(out, tap.destination);
        const float response = detail::chaserResponse(now, tap.startTime, D);
        out = Arith::applyTap(out, tap.delta, response);
      }
      c->emitValue_changed(out);
      ctx.postPhysicalEvent(c, "value_changed", std::any(out));
      if (e->taps.empty() && e->active) {
        e->active = false;
        c->emitIsActive(SFBool{false});
        ctx.postPhysicalEvent(c, "isActive", std::any(SFBool{false}));
      }
    }
  }
};

// Compile the registered node/value pairs once for the bridge and its clients.
extern template class DamperSystem<x3d::nodes::ScalarDamper, float>;
extern template class ChaserSystem<x3d::nodes::ScalarChaser, float>;
extern template class DamperSystem<x3d::nodes::PositionDamper, SFVec3f>;
extern template class ChaserSystem<x3d::nodes::PositionChaser, SFVec3f>;
extern template class DamperSystem<x3d::nodes::PositionDamper2D, SFVec2f>;
extern template class ChaserSystem<x3d::nodes::PositionChaser2D, SFVec2f>;
extern template class DamperSystem<x3d::nodes::ColorDamper, SFColor>;
extern template class ChaserSystem<x3d::nodes::ColorChaser, SFColor>;
extern template class DamperSystem<x3d::nodes::OrientationDamper, SFRotation>;
extern template class ChaserSystem<x3d::nodes::OrientationChaser, SFRotation>;
extern template class DamperSystem<x3d::nodes::CoordinateDamper, MFVec3f>;
extern template class ChaserSystem<x3d::nodes::CoordinateChaser, MFVec3f>;
extern template class DamperSystem<x3d::nodes::TexCoordDamper2D, MFVec2f>;
extern template class ChaserSystem<x3d::nodes::TexCoordChaser2D, MFVec2f>;

} // namespace x3d::runtime
#endif // X3D_RUNTIME_FOLLOWER_SYSTEM_HPP
