// Tick phases, cascade drains and typed animation delivery.

#include "execution_context/X3DExecutionContextDetail.hpp"
#include "execution_context/X3DEventCascadeDetail.hpp"
#include "X3DEventCascade.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"

#include <chrono>
#include <exception>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <typeinfo>
#include <variant>

namespace x3d::runtime {

void X3DExecutionContext::addSystem(std::shared_ptr<System> system) {
  systems_.push_back(std::move(system));
}

void X3DExecutionContext::addPostCascadeHook(
    std::function<void(X3DExecutionContext &)> hook, PostCascadePhase phase) {
  postCascade_[static_cast<std::size_t>(phase)].push_back(std::move(hook));
}

void X3DExecutionContext::addInputFilter(std::function<bool(const FieldAddress &, const std::any &)> filter) {
  cascade_.addInputFilter(std::move(filter));
}

void X3DExecutionContext::addDeliveryTap(EventCascade::DeliveryTap tap) {
  cascade_.addDeliveryTap(std::move(tap));
}

void X3DExecutionContext::addTimingFilter(std::function<bool(const FieldAddress &, const std::any &)> filter) {
  // Keep registration order with general filters. This predicate is always
  // neutral on the typed animation channels, even when the clock is active.
  cascade_.inputFilters_.push_back([filter = std::move(filter)](const FieldAddress &a, const std::any &value) {
    return (a.field != "startTime" && a.field != "stopTime") || filter(a, value);
  });
}

void X3DExecutionContext::tick(double now) { tick(now, nullptr); }

void X3DExecutionContext::tick(double now, const std::vector<RetainedInput> &ingress) {
  tick(now, nullptr, ingress);
}

void X3DExecutionContext::tick(double now, TickTimings *timings) { tick(now, timings, {}); }

double X3DExecutionContext::now() const { return now_; }

void X3DExecutionContext::startAt(double now) {
  if (tickGeneration_ == 0 && !ticking_) now_ = startedAt_ = now;
}

void X3DExecutionContext::advanceViewer(double seconds) {
  if (std::isfinite(seconds) && seconds > 0.0) viewerLead_ += seconds;
}

double X3DExecutionContext::viewerLead() const { return viewerLead_; }

std::uint64_t X3DExecutionContext::tickGeneration() const { return tickGeneration_; }

std::uint64_t X3DExecutionContext::droppedDirtyGeneration() const {
  return lastDirtyGeneration_ == tickGeneration_ ? previousDirtyGeneration_
                                                 : lastDirtyGeneration_;
}

bool X3DExecutionContext::ticking() const { return ticking_; }

void X3DExecutionContext::tick(double now, TickTimings *timings,
                               const std::vector<RetainedInput> &ingress) {
  tick(now, timings, ingress, nullptr);
}

void X3DExecutionContext::tick(double now, TickTimings *timings,
                               const std::vector<RetainedInput> &ingress,
                               std::vector<IngressOutcome> *outcomes) {
  if (outcomes) outcomes->clear();
  if (!std::isfinite(now)) throw std::invalid_argument("tick time must be finite");
  // An IS-connected inputOutput PROTO interface field stages on its body
  // fields. `owner` maps each staged input back to its batch index.
  std::vector<RetainedInput> expanded;
  std::vector<std::size_t> owner;
  bool redirected = false;
  for (std::size_t i = 0; i < ingress.size(); ++i) {
    const auto &a = ingress[i].target;
    if (a.node)
      if (auto iface = protoInterfaceField(a.node, a.field, false);
          iface && iface->name == a.field && iface->access == AccessType::InputOutput) {
        if (!redirected) {
          expanded.assign(ingress.begin(), ingress.begin() + static_cast<std::ptrdiff_t>(i));
          for (std::size_t j = 0; j < i; ++j) owner.push_back(j);
          redirected = true;
        }
        for (const FieldAddress &target : iface->targets) {
          expanded.push_back({target, ingress[i].value});
          owner.push_back(i);
        }
        continue;
      }
    if (redirected) {
      expanded.push_back(ingress[i]);
      owner.push_back(i);
    }
  }
  const std::vector<RetainedInput> &batch = redirected ? expanded : ingress;
  // Check before the re-entrancy guard and the tick counter: a rejected
  // batch is not an advance.
  for (std::size_t i = 0; i < batch.size(); ++i)
    if (auto why = EventCascade::checkRetained(batch[i], authorFields_.get()); !why.empty())
      throw std::invalid_argument("retained ingress input " +
                                  std::to_string(redirected ? owner[i] : i) + ": " + why);
  auto invocation = callbacks_.enter();
  // Guard against re-entrant tick() (e.g. a System calling tick() from
  // update()).  A recursive tick would clobber the outer tick's timestamp
  // state (now_, dirty_, produced_/fired_ guards) and consume pending
  // events belonging to the outer tick.  Silent no-op is the safest
  // recovery — callers that need nested evaluation should use process().
  if (ticking_) return;
  sendInitialBinds();
  struct Guard {
    bool &ref;
    const PickSystem &pick;
    DirtyTracker &dirty, &pending;
    bool opened = false; // dirty holds this tick's marks and pending is empty
    int exceptions = std::uncaught_exceptions();
    Guard(bool &r, const PickSystem &p, DirtyTracker &d, DirtyTracker &next)
        : ref(r), pick(p), dirty(d), pending(next) { ref = true; }
    ~Guard() {
      ref = false;
      // A tick that throws leaves its writes for the next one to propagate.
      if (std::uncaught_exceptions() <= exceptions) return;
      if (opened) std::swap(dirty, pending);
      pick.invalidateOrder();
    }
  } guard{ticking_, state_->pick_, dirty_, pendingDirty_};

  // Count completed advances independently of simulation time, which may repeat.
  // Increment after the re-entrancy guard so a nested no-op creates no advance.
  ++tickGeneration_;
  state_->detachRounds_ = 0;

  using Clock = std::chrono::steady_clock;
  auto phaseStart = timings ? Clock::now() : Clock::time_point{};
  if (timings) *timings = {};
  const auto finishPhase = [&](double TickTimings::*phase) {
    if (!timings) return;
    const auto end = Clock::now();
    timings->*phase = std::chrono::duration<double, std::milli>(end - phaseStart).count();
    phaseStart = end;
  };
  now_ = now;
  purgeParkedRoutes();                  // destroyed removed nodes lose ROUTEs
  state_->pointerConsumedBySensor_ = false; // reset per-tick arbitration flag
  // §4.4.8.3: a field sends at most one event per timestamp, so a press and a
  // release queued between two ticks take one tick each, oldest first.
  if (state_->pointerBorrowed_) {
    state_->pointerTick_ = *state_->pointerBorrowed_;
    state_->pointer_.edges.clear();
    if (state_->pointerReturning_) state_->returnPointer();
  } else if (state_->pointer_.edges.empty()) {
    state_->pointerTick_ = state_->pointer_;
  } else {
    state_->pointerTick_ = std::move(state_->pointer_.edges.front());
    state_->pointer_.edges.erase(state_->pointer_.edges.begin());
  }
  dirty_.clear();                       // drop last tick's changed-set
  std::swap(dirty_, pendingDirty_);     // carry marks from between ticks
  guard.opened = true;
  cascade_.beginTimestamp();            // open the tick's single timestamp
  for (const auto &s : systems_) s->beginTick(now, *this);
  bool placedStaticChildren = false;
  if (!batch.empty()) {
    // Keep a provisional inventory of nodes placed by earlier entries. The
    // cascade still installs the whole batch before any observer runs.
    std::unordered_set<const X3DNode *> stagedNodes, stagedFrozen;
    auto staged = cascade_.stageRetained(batch,
        [&](const FieldAddress &target, const std::any &value) {
          if (stagedFrozen.contains(target.node)) return false;
          return stagedNodes.empty() || !wouldCrossStaticGroup(value, &stagedNodes, &stagedFrozen);
        }, [&](const FieldAddress &target, const std::any &value) {
          if (!sceneNodes_.contains(target.node) && !stagedNodes.contains(target.node)) return;
          std::unordered_set<const X3DNode *> nodes;
          if (const auto *one = std::any_cast<SFNode>(&value)) collectSubtreeNodes(one->get(), nodes);
          else if (const auto *list = std::any_cast<MFNode>(&value))
            for (const auto &child : *list) collectSubtreeNodes(child.get(), nodes);
          for (const auto *node : nodes)
            if (!sceneNodes_.contains(node) && stagedNodes.insert(node).second)
              freezeStaticChildren(node, stagedFrozen);
        });
    if (outcomes && redirected) {
      // One outcome per batch input: Applied when any of its body fields took it.
      outcomes->assign(ingress.size(), IngressOutcome::Filtered);
      for (std::size_t i = 0; i < staged.size(); ++i)
        if (staged[i] == IngressOutcome::Applied) (*outcomes)[owner[i]] = IngressOutcome::Applied;
    } else if (outcomes) {
      *outcomes = std::move(staged);
    }
    placedStaticChildren = !stagedFrozen.empty();
    cascade_.frozen_.merge(stagedFrozen);
  }

  // §29.2.5 prepareEvents joins queued input and previous-frame sensor
  // reports in the initial cascade. Camera and sensor updates can then read
  // the Viewpoint and scene changes that cascade delivered (§4.4.8.3).
  for (const auto &prepare : beforeInitialCascade_) prepare(*this);

  // Continuous changes must be current when a discrete input is handled
  // (§8.2.3). Drain the clock samples and their ROUTEs before either the
  // pending inputs or the later sensor passes can deliver discrete events.
  cascade_.sampleBeforePending([&] {
    for (const auto &system : systems_) system->sampleContinuous(now, *this);
    cascade_.process(/*freshTimestamp=*/false);
  });
  if (placedStaticChildren) rebuildStaticMembership(sceneNodes_);
  flushDetachedNodes();

  // §4.4.8.3 re-evaluate systems + drain until quiescence.
  const auto settle = [&] {
    std::size_t productions;
    do {
      for (const auto &s : systems_) {
        s->update(now, *this);
      }
      productions = cascade_.process(/*freshTimestamp=*/false);
      flushDetachedNodes();
    } while (productions != 0);
  };
  settle();
  for (const auto &s : systems_) s->endTick(now, *this);
  const std::size_t late = cascade_.process(/*freshTimestamp=*/false);
  flushDetachedNodes();
  if (late != 0) settle();
  finishPhase(&TickTimings::systemsAndCascadeMs);
  // Particles run before physics. Each simulation hook drains its output
  // routes in the current timestamp, so the next phase can use those values.
  for (const auto &phase : postCascade_)
    for (const auto &hook : phase) {
      hook(*this);
      flushDetachedNodes();
    }
  finishPhase(&TickTimings::postCascadeMs);
  state_->transforms_.propagate(dirty_);        // dirtied locals -> world transforms
  finishPhase(&TickTimings::transformsMs);
  state_->bounds_.propagate(dirty_, transforms_); // dirtied geometry -> bounds
  finishPhase(&TickTimings::boundsMs);
  // A write in this tick also marks a node outside the scene, in case it joins.
  // Nothing keeps one that did not alive for those who read the marks later.
  if (sceneGraphBuilt_) {
    std::unordered_set<const X3DNode *> loose;
    for (const auto *n : dirty_.changedNodes())
      if (!sceneNodes_.contains(n)) loose.insert(n);
    dirty_.removeNodes(loose);
  }
  if (!dirty_.changedNodes().empty()) {
    previousDirtyGeneration_ = lastDirtyGeneration_;
    lastDirtyGeneration_ = tickGeneration_;
  }
}

void X3DExecutionContext::process() {
  auto invocation = callbacks_.enter();
  cascade_.process(/*freshTimestamp=*/!ticking_);
  if (!ticking_) flushDetachedNodes();
}

void X3DExecutionContext::processBeforeNow(const std::function<void()> &then) {
  if (ticking_) {
    process();
    if (then) then();
    return;
  }
  struct Restore {
    double &now;
    double saved;
    ~Restore() { now = saved; }
  } restore{now_, now_};
  now_ = std::nextafter(now_, -std::numeric_limits<double>::infinity());
  process();
  if (then) then();
}

void X3DExecutionContext::sendInitialBinds(const std::function<void()> &then) {
  if (ticking_ || !state_->bindings_.hasUnsentDefaults()) return;
  // Inputs already queued belong to a later timestamp.
  cascade_.holdPending([&] {
    state_->bindings_.sendDefaults();
    processBeforeNow(then);
  });
}

void X3DExecutionContext::postElapsedTime(X3DNode *node, SFTime elapsed) {
  if (typeid(*node) != typeid(nodes::TimeSensor)) {
    postPhysicalEvent(node, "elapsedTime", elapsed);
    return;
  }
  if (removedNode(node) || isStaticDescendant(node)) return;
  cascade_.pending_.emplace_back(cascade_.endpoints_.animation(node, "elapsedTime", FieldWriteEffects::Slot::ElapsedTime),
                                 EventCascade::Origin::Seed, elapsed);
}

void X3DExecutionContext::postTimeSensorOutputs(X3DNode *node, SFTime time, SFFloat fraction) {
  if (typeid(*node) != typeid(nodes::TimeSensor)) {
    postPhysicalEvent(node, "time", time);
    postPhysicalEvent(node, "fraction_changed", fraction);
    return;
  }
  if (removedNode(node) || isStaticDescendant(node)) return;
  // The built-in clock supplies both scalars with their declared types.
  // Queue ordinary seeds so each still passes the delivery-time input filters.
  cascade_.pending_.emplace_back(cascade_.endpoints_.animation(node, "time", FieldWriteEffects::Slot::Time),
                                 EventCascade::Origin::Seed, time);
  cascade_.pending_.emplace_back(cascade_.endpoints_.animation(node, "fraction_changed", FieldWriteEffects::Slot::Fraction),
                                 EventCascade::Origin::Seed, fraction);
}

void X3DExecutionContext::postInterpolatorOutput(X3DNode *node, const char *field,
                                                 const AnimationValue &value, bool builtin) {
  if (!builtin) {
    postOutputEvent(node, field, EventCascade::box(value));
    return;
  }
  if (removedNode(node) || isStaticDescendant(node)) return;
  // Each of these nodes has one output, so one slot names it.
  cascade_.pending_.emplace_back(cascade_.endpoints_.animation(node, field, FieldWriteEffects::Slot::Field),
                                 EventCascade::Origin::Output, value);
}

// Only the first arrival at a known generated slot is eligible. A filter
// or tap gets the ordinary boxed delivery, including its pre-admission
// side effects. Recheck on every pop: callbacks can install either one.
std::size_t EventCascade::processAnimation() {
  std::size_t produced = 0;
  X3DNode *lastMarked = nullptr;
  unsigned lastFlags = 0;
  const auto &listeners = context_->state_->fieldListeners_;
  // A scene can have thousands of Appearance listeners and no subscribers
  // to animation writes. Check after the handler, which may register one.
  const auto observed = [&](std::size_t index, X3DNode *node) {
    return listeners.hasSceneWide() || context_->state_->protoInterfaces_.hasSources() ||
           (listeners.hasNodes() && endpoints_.listens(index, listeners.generation(), listeners, node));
  };
  while (!pending_.empty()) {
    const auto &d = pending_.front();
    const auto *payload = std::get_if<AnimationValue>(&d.payload);
    if (!payload || !deliveryTaps_.empty()) break;
    // These non-node channels have no domain constraint or normalization.
    // Preserve the context filter's retirement check and all host filters.
    if (d.origin != Origin::Output &&
        (hasGeneralFilters_ || !context_->retiringBindingSources_.empty())) break;
    const auto index = d.target;
#if defined(__GNUC__) || defined(__clang__)
    // Bring upcoming node headers into cache while prior deliveries run.
    if (pending_.size() > 8) __builtin_prefetch(endpoints_.dispatch(pending_[8].target).node);
#endif
    auto &target = endpoints_.dispatch(index);
    auto *n = target.node;
    if ((!removed_.empty() && removed_.contains(n)) ||
        (!frozen_.empty() && frozen_.contains(n)) || destroyed(n)) break;
    // Same order as AnimationValue. Incompatible programmatic ROUTEs
    // retain the reflected setter's type checks and error behaviour.
    static constexpr X3DFieldType types[] = {X3DFieldType::SFTime, X3DFieldType::SFFloat,
                                             X3DFieldType::SFVec3f, X3DFieldType::SFRotation,
                                             X3DFieldType::SFColor, X3DFieldType::SFVec2f};
    if (target.produced == timestamp_ || target.binding == noIndex ||
        !target.routes.revision || target.routes.revision != graph_.revision_) break;
    const auto &binding = generated_[target.binding];
    const auto *list = std::get_if<BoundRoutes::Short>(&target.routes.value.list);
    if (!list || binding.effects.slot == Slot::Generic || binding.builtin != &typeid(*n) ||
        binding.field->type != types[payload->index()]) break;

    // Snapshot the short fan-out before a callback can replace the binding.
    const auto value = *payload;
    const auto effect = binding.effects;
    const auto slot = effect.slot;
    const auto flags = effect.flags;
    const auto edges = *list;
    markProduced(target);
    ++produced;
    OriginGuard guard{deliveryOrigin_, deliveryOrigin_};
    deliveryOrigin_ = d.origin;
    pending_.pop_front();
    // The exact type check above proves the slot's concrete type. Recover
    // the complete object from its virtual X3DNode base once.
    void *instance = dynamic_cast<void *>(n);
    // Call the installed input handler, which may itself post, drain,
    // replace a handler or edit ROUTEs. Outputs still wait for their turn.
    const auto setFraction = [&](auto *interp) {
#if defined(__GNUC__) || defined(__clang__)
      // Start the two independent reads together before the guarded
      // handler locates a span and then uses it to index the values.
      __builtin_prefetch(interp->getKey().data());
      __builtin_prefetch(interp->getKeyValue().data());
#endif
      interp->onSet_fraction(std::get<SFFloat>(value));
      lastMarked = nullptr;
    };
    switch (slot) {
    case Slot::ElapsedTime: static_cast<nodes::TimeSensor *>(instance)->emitElapsedTime(std::get<SFTime>(value)); break;
    case Slot::Time: static_cast<nodes::TimeSensor *>(instance)->emitTime(std::get<SFTime>(value)); break;
    case Slot::Fraction: static_cast<nodes::TimeSensor *>(instance)->emitFraction_changed(std::get<SFFloat>(value)); break;
    case Slot::PositionInput: setFraction(static_cast<nodes::PositionInterpolator *>(instance)); break;
    case Slot::OrientationInput: setFraction(static_cast<nodes::OrientationInterpolator *>(instance)); break;
    case Slot::PositionOutput: static_cast<nodes::PositionInterpolator *>(instance)->emitValue_changed(std::get<SFVec3f>(value)); break;
    case Slot::OrientationOutput: static_cast<nodes::OrientationInterpolator *>(instance)->emitValue_changed(std::get<SFRotation>(value)); break;
    case Slot::Translation: static_cast<nodes::Transform *>(instance)->setTranslation(std::get<SFVec3f>(value)); break;
    case Slot::Rotation: static_cast<nodes::Transform *>(instance)->setRotation(std::get<SFRotation>(value)); break;
    case Slot::Field: effect.write(instance, value); break;
    case Slot::Handler: effect.write(instance, value); lastMarked = nullptr; break;
    case Slot::Generic: break;
    }
    // Consecutive clock outputs (or transform writes) mark the same
    // dirty bit. Only reuse a mark across plain setters with no observers.
    if (n != lastMarked || flags != lastFlags) {
      if (context_->ticking_ && !((flags & DirtyLocalTransform) && context_->state_->viewpointFrame_.valid())) {
        context_->dirty_.markDirty(n, flags);
        lastMarked = n;
        lastFlags = flags;
      } else {
        // Between-tick marks and viewpoint invalidation need the full observer.
        context_->classifyDirty(endpoints_[index].address, nullptr, &effect);
        lastMarked = nullptr;
      }
      if (observed(index, n)) {
        lastMarked = nullptr;
        context_->notifyFieldListeners(endpoints_[index].address, box(value));
      }
    }
    for (const auto i : edges) {
      if (i == noIndex) break;
      auto &edge = boundEdges_[i];
      if (fire(edge)) pending_.emplace_back(edge.target, Origin::Route, value);
    }
  }
  return produced;
}

} // namespace x3d::runtime
