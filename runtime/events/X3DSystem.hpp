// X3DSystem.hpp
// The System abstraction: a behavior family operating over a *collection* of
// nodes of one kind. A browser registers one System per behavior family.
// Two styles, both supported by the same base:
//   - Time-driven systems (e.g. TimeSensor) do their work in `update(now,
//   ctx)`,
//     which the context calls every tick before draining the cascade.
//   - Event-driven systems (the interpolator family) wire their inputOnly
//     handler in `attach(node, ctx)` and leave `update` a no-op; they react to
//     incoming events instead of the clock.
// A System owning its nodes contiguously is the seam for future data-oriented
// batching (iterate the node array in update()) without touching the node
// model.
#ifndef X3D_RUNTIME_SYSTEM_HPP
#define X3D_RUNTIME_SYSTEM_HPP

#include "CallbackLifetime.hpp"

#include <cstdint>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {
using x3d::nodes::X3DNode;

class X3DExecutionContext;

/**
 * @brief A behavior family operating over a collection of nodes of one kind.
 * @details The unit a browser registers with an X3DExecutionContext (via
 *          `addSystem`). `attach` enrolls one node — event-driven systems
 *          register their inputOnly handler there; time-driven systems record
 *          the node for per-tick processing. `update` is called every tick for
 *          time-driven systems and defaults to a no-op for event-driven ones.
 */
class System {
public:
  System() = default;
  System(const System &) = delete;
  System &operator=(const System &) = delete;
  System(System &&) = delete;
  System &operator=(System &&) = delete;
  virtual ~System() { retireCallbacksBeforeDestruction(); }

protected:
  /// A callback-owning most-derived destructor must call this before its
  /// members start destruction. Base destruction alone is too late if member
  /// captures/destructors synchronously invoke a retained node handler.
  /// Standard callback-owning systems do so; custom subclasses must do likewise.
  void retireCallbacksBeforeDestruction() noexcept {
    if (!callbacks_.retire()) std::terminate();
  }

private:
  friend class X3DExecutionContext;
  friend void setAttachmentKinds(System &, std::uint64_t);
  // The bridge supplies the same candidate mask for later mounts as for
  // initial attachment. Unfiltered systems (including host systems) see all nodes.
  std::uint64_t attachmentKinds_ = 0;
  CallbackLifetime callbacks_;

public:

  /**
   * @brief Enroll a node in this system (call after routes are built).
   * @details Event-driven systems register their inputOnly handler here;
   *          time-driven systems stash the node for `update`.
   */
  virtual void attach(X3DNode *node, X3DExecutionContext &ctx) = 0;

  /// Release per-node state before a live Inline removes this node (§9.4.2).
  virtual void detach(X3DNode *, X3DExecutionContext &) {}

  /**
   * @brief Report state that ends because the node leaves the scene.
   * @details Called for every system when a node leaves the scene, before it
   *          is marked removed, while its ROUTEs still exist. Events posted
   *          here drain in the removal's timestamp (§22.4.3: a removed active
   *          sensor reports isActive FALSE). Default no-op.
   */
  virtual void beforeDetach(X3DNode *, X3DExecutionContext &) {}

  /**
   * @brief Advance time-driven nodes to `now`, emitting events into `ctx`.
   * @details Default no-op: event-driven systems do all their work from the
   *          handler wired in `attach`.
   */
  virtual void update(double now, X3DExecutionContext &ctx) {
    (void)now;
    (void)ctx;
  }

  /**
   * @brief Read the scene as the previous frame left it, before this tick's
   *        input events apply.
   * @details Called once per tick, ahead of ingress and `update`. Events
   *          posted here join this tick's cascade. §38.2.2 pick sensors report
   *          here what the previous frame set up. Default no-op.
   */
  virtual void beginTick(double now, X3DExecutionContext &ctx) {
    (void)now;
    (void)ctx;
  }

  /// Sample a continuous source before the tick's discrete input events
  /// (§8.2.3). Its ordinary update can still respond to those inputs.
  virtual void sampleContinuous(double, X3DExecutionContext &) {}

  /**
   * @brief Act once on everything this timestamp delivered.
   * @details Called once per tick, after this tick's input events and `update`
   *          passes settle. Events posted here join this tick's cascade, and
   *          `update` runs again until it settles. §39 followers compute their
   *          output here, so every input of the timestamp is known first and the step's
   *          output is the field's one event. Default no-op.
   */
  virtual void endTick(double now, X3DExecutionContext &ctx) {
    (void)now;
    (void)ctx;
  }
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SYSTEM_HPP
