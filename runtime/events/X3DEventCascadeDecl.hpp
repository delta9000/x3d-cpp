// The execution context owns its cascade by value. Standalone users include
// X3DEventCascade.hpp for the retained-input and clock-sampling templates.
#ifndef X3D_RUNTIME_EVENT_CASCADE_DECL_HPP
#define X3D_RUNTIME_EVENT_CASCADE_DECL_HPP

#include "X3DFieldAddress.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <any>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

namespace x3d::runtime {

using x3d::core::FieldInfo;

class DynamicFieldStore;
class EventGraph;
class X3DExecutionContext;

/// The concrete factory types have immutable generated reflection tables.
bool isGeneratedType(const X3DNode &node);

/// resolveFieldAlias() over the node's effective fields: the generated table
/// first, then its author fields, so `set_xxx` / `xxx_changed` also name an
/// inputOutput field added through the DynamicFieldStore (§4.4.2.2).
std::string resolveFieldAlias(const X3DNode *node, const DynamicFieldStore &store,
                              const std::string &name);

/// The values that a delivery carries inline instead of in a std::any.
using AnimationValue = std::variant<core::SFTime, core::SFFloat, core::SFVec3f, core::SFRotation,
                                    core::SFColor, core::SFVec2f>;

// Compiled by the execution context for an effective, immutable generated
// field. Dynamic fields continue to resolve their write effects at delivery.
struct FieldWriteEffects {
  enum class Slot : std::uint8_t {
    Generic, ElapsedTime, Time, Fraction, PositionInput, OrientationInput,
    PositionOutput, OrientationOutput, Translation, Rotation,
    Field,  // a plain store through `write`
    Handler // an input handler called through `write`
  };
  // Takes the complete object of the exact type the effects were compiled for.
  using Write = void (*)(void *node, const AnimationValue &value);
  unsigned flags = 0;
  bool nodeField = false;
  bool reportsNodes = false; // a node field for which reportsOnly() holds
  bool referencesChanged = false;
  bool transform = false;
  bool pickSource = false;
  bool animationValue = false;
  Slot slot = Slot::Generic;
  Write write = nullptr; // set for Field and Handler
};

/**
 * @brief Drives a single logical timestamp over an EventGraph.
 * @details ISO/IEC 19775-1 §4.4.8.3 limits OUTPUT events and ROUTEs, not
 *          inputOnly delivery occurrences. Each ROUTE fires at most once.
 *          postOutputEvent queues a generated outputOnly value; first-admitted
 *          wins before field storage, observers or ROUTEs can see that value.
 *          All inputOnly arrivals (including fan-in and equal repeats) reach
 *          their handlers. First-admitted is our selection policy, not a
 *          uniquely required ISO ordering of simultaneous events.
 *
 *          postEvent also admits the first generated outputOnly seed. Repeated
 *          input seeds can still update their fields, but a field that already
 *          produced an output cannot send another value to a newly added ROUTE.
 *
 *          Guards span every process(false) drain in one timestamp. A fresh
 *          process() or beginTimestamp() opens a new logical timestamp.
 */
class EventCascade {
public:
  explicit EventCascade(const EventGraph &graph,
      std::shared_ptr<DynamicFieldStore> fields = makeAuthorFields());
  EventCascade(const EventCascade &);
  EventCascade(EventCascade &&);
  ~EventCascade();

  DynamicFieldStore &authorFields() const;

  /// Queue external input or a legacy direct seed. Repeated input
  /// occurrences deliver; generated outputs should use postOutputEvent.
  /// Returns false when a generated enum field rejects its input tokens.
  bool postEvent(X3DNode *node, const std::string &field, std::any value);

  void postViewpointUrlBind(X3DNode *node);
  void postViewpointSelection(X3DNode *node);
  bool deliveringViewpointUrlBind() const;
  bool deliveringViewpointSelection() const;

  struct RetainedInput {
    FieldAddress target;
    std::any value;
  };

  /// What happened to one retained input when its batch was staged.
  enum class IngressOutcome : std::uint8_t {
    Applied,  ///< Stored before the tick's cascade ran.
    Filtered, ///< An input filter dropped it; storage is unchanged.
  };

  /// Check a retained input without touching storage. Returns an empty string
  /// when it can be staged, otherwise the reason it cannot. The target must be
  /// an inputOutput field named canonically (no set_/_changed alias) with
  /// a setter, and the value must hold the field's C++ type. An enum field also
  /// takes its X3D token string(s), which must all be known tokens.
  static std::string checkRetained(const RetainedInput &input,
                                   const DynamicFieldStore *fields = nullptr);

  // Install a retained batch before any observer or handler runs. Every input
  // is checked first (checkRetained); if any fails, invalid_argument names the
  // first failing index and nothing is stored. Then each input passes the
  // input filters and is stored, in batch order. Delivery below announces
  // these occurrences without setting storage twice. A setter that throws after
  // the check can still leave earlier inputs stored; callers must retire or
  // fault that execution. Returns one outcome per input, in batch order.
  template <class Admit, class TrackPlacement>
  std::vector<IngressOutcome> stageRetained(const std::vector<RetainedInput> &batch,
                                           Admit admit, TrackPlacement trackPlacement);

  /// Queue a generated outputOnly value without first mutating node storage.
  /// Validates the writable endpoint now; admission happens when drained. Only
  /// the first admitted value in this timestamp reaches the setter, observer,
  /// or ROUTEs. No synchronous emission or acceptance is implied by queueing.
  /// inputOutput needs a distinct input/output-side contract and is not covered
  /// by this deliberately scoped primitive. Unknown/unwritable/non-outputOnly
  /// endpoints throw invalid_argument; value types follow postEvent's contract.
  void postOutputEvent(X3DNode *node, const std::string &field, std::any value);

  /**
   * @brief Begin a new timestamp: clear the per-field/per-edge produced guards.
   * @details A "timestamp" is one logical instant of event processing, which may
   *          span several `process()` calls (the §4.4.8.3 step-4 re-evaluation
   *          loop alternates System updates with cascade drains). The per-field
   *          cap  and per-edge guard must persist across those drains, so
   *          they are reset here — once per timestamp — not inside `process()`.
   *          `process(freshTimestamp=true)` (the default) calls this for the
   *          common standalone one-shot drain.
   */
  void beginTimestamp();

  void removeNodes(const std::unordered_set<const X3DNode *> &nodes);

  /**
   * @brief Drain breadth-first; admit generated output before field mutation.
   * @param freshTimestamp True opens a timestamp for an outermost drain; nested
   *        drains always continue it. False preserves guards across the enclosing
   *        timestamp's System/cascade passes.
   * @return Number of newly reached field endpoints, used for quiescence.
   *         Input occurrences are not deduplicated by this bookkeeping set.
   */
  std::size_t process(bool freshTimestamp = true);

  /// Register a callback invoked after each field is successfully delivered.
  /// Used by the runtime to feed the dirty-tracking layer; null by default.
  void setFieldObserver(std::function<void(const FieldAddress &)> obs);
  void addInputFilter(std::function<bool(const FieldAddress &, const std::any &)> filter);

  /// Called for every admitted delivery, in delivery order, before the value
  /// reaches the field. `first` is false when the field already received a
  /// value in this timestamp (a system re-posting during the quiescence loop,
  /// or fan-in to an inputOnly field). Taps read; they must not post events or
  /// edit ROUTEs.
  using DeliveryTap =
      std::function<void(const FieldAddress &, const std::any &, bool first)>;
  void addDeliveryTap(DeliveryTap tap);
  bool acceptsInput(const FieldAddress &addr, const std::any &value) const;

  /// Called when an event is delivered to an author-declared inputOnly or
  /// inputOutput field (e.g. a Script's eventIn, ISO/IEC 19775-1 §29.2): the
  /// target, the field's reflection entry, and the value. The script layer
  /// registers here so a ROUTEd event runs the script's handler (inputOnly) or
  /// updates the script's view of the field (inputOutput) in the same cascade.
  /// The listener may post events (they join this timestamp) and add or remove
  /// ROUTEs (process() snapshots sinks before delivering).
  using AuthorInputListener = std::function<void(
      const FieldAddress &, const FieldInfo &, const std::any &)>;
  void addAuthorInputListener(AuthorInputListener listener);

  /// Called when a value posted to an author-declared field cannot be sent
  /// because the field had its event of this timestamp (§4.4.8.3), before the
  /// value is stored: an outputOnly value is dropped, and an inputOutput one
  /// is stored but does not follow the field's ROUTEs. The listener only reads.
  void addUnsentListener(AuthorInputListener listener);

private:
  friend class X3DExecutionContext;
  friend class SceneStage;
  static std::shared_ptr<DynamicFieldStore> makeAuthorFields();
  bool acceptsInput(const FieldAddress &addr, const std::any &value,
                    const FieldWriteEffects *effects) const;

  enum class Origin { Seed, Output, Route, Staged, ViewpointUrl, ViewpointSelection };
  struct OriginGuard;
  struct DepthGuard;

  static constexpr std::size_t noIndex = static_cast<std::size_t>(-1);
  using Slot = FieldWriteEffects::Slot;
  struct BoundRoute;
  struct BoundRoutes;
  struct Endpoint;
  struct GeneratedField;
  struct Dispatch;

  class EndpointTable {
  public:
    // A negative node-listener lookup survives removals, but not registrations.
    template<class Listeners>
    inline bool listens(std::size_t index, std::uint64_t generation,
                        const Listeners &listeners, const X3DNode *node);
    inline Dispatch &dispatch(std::size_t i);
    Endpoint &operator[](std::size_t i);
    const Endpoint &operator[](std::size_t i) const;
    std::size_t size() const;
    void rewind();
    void bind(std::size_t index, std::size_t binding);
    std::size_t animation(X3DNode *node, std::string_view field, Slot slot);
    const Endpoint *nextPost(X3DNode *node, std::string_view field) const;
    std::size_t takeNext(const Endpoint &entry);
    std::size_t intern(X3DNode *node, std::string_view field);

  private:
    std::size_t slotFor(std::size_t hash) const;
    std::size_t vacantSlot(std::size_t hash) const;
    std::size_t remember(std::size_t index);
    struct Page;
    struct Post;
    static constexpr std::size_t pageSize = 64;
    std::vector<Post> posts_;
    std::size_t posted_ = 0;
    std::vector<Page> pages_;
    std::size_t size_ = 0;
    std::size_t first_ = noIndex;
    std::size_t last_ = noIndex;
    std::vector<std::size_t> slots_; // index plus one, zero for an empty slot
    std::size_t next_ = noIndex;
  };

  // Keys borrow names only from immutable generated tables. The number
  // of bindings is bounded by the schema, independent of instance count.
  struct FieldKey {
    const std::type_info *type;
    std::string_view name;
    bool operator==(const FieldKey &) const = default;
  };
  struct FieldKeyHash {
    std::size_t operator()(const FieldKey &key) const noexcept;
  };
  std::unordered_map<FieldKey, std::size_t, FieldKeyHash> fieldIndexes_;
  std::vector<GeneratedField> generated_;
  const FieldInfo *resolveEndpoint(std::size_t &index);

  // Both representations occupy the same FIFO. The typed payload owns a
  // copy, just like a boxed event, even across a nested drain or graph edit.
  static std::any box(const AnimationValue &value);

  struct Boxed {
    std::any value;
    // Kept until delivery: the node values a Staged write replaced, or the
    // owner of a Seed's target that is not in the scene.
    std::any nodes{};
  };

  struct Delivery {
    std::size_t target;
    Origin origin;
    std::variant<Boxed, AnimationValue> payload;

    Delivery(std::size_t to, std::any value, Origin from, std::any previous = {});
    inline Delivery(std::size_t to, Origin from, const AnimationValue &value);
  };

  inline void markProduced(Dispatch &target);
  inline bool fire(BoundRoute &edge);
  std::size_t processAnimation();

  struct RouteEdge {
    std::size_t from;
    std::size_t to;
    bool operator==(const RouteEdge &) const = default;
  };

  struct RouteEdgeHash {
    std::size_t operator()(const RouteEdge &edge) const noexcept;
  };

  BoundRoutes bindRoutes(std::size_t from,
                         const std::shared_ptr<const std::vector<FieldAddress>> &sinks);

  static bool carriesEnumTokens(const std::any &value);
  static bool normalizeEnumList(const X3DNode &node, const FieldInfo &field, std::any &value);
  static void setEnumInput(X3DNode &node, const FieldInfo &field,
                           const std::string &tokens);
  static bool acceptsEnumString(const X3DNode &node, const FieldInfo &field,
                                const std::string &tokens);
  static const std::string &normalizedEnumInput(const X3DNode &node, const FieldInfo &field,
                                                 const std::string &tokens,
                                                 std::string &normalized);
  bool isInputOnly(const FieldAddress &addr) const;

  void replaceInitialValue(const FieldAddress &addr, const FieldInfo &input,
                           const std::any &value);
  // `owner` is Boxed::nodes of the delivery, for the ones it queues to the same node.
  void deliver(const FieldAddress &addr, const FieldInfo *info, const std::any &value,
               const FieldWriteEffects *effects, const std::any &owner);
  std::any editNodeList(const FieldAddress &addr, const std::any &value,
                        bool publish, const std::any &owner = {});
  void suspendNodes(const std::unordered_set<const X3DNode *> &nodes);
  void dropPending(const std::unordered_set<const X3DNode *> &nodes);
  void forgetDispatchHistory(const std::unordered_set<const X3DNode *> &nodes);
  template <class Sample> void sampleBeforePending(Sample sample);
  // Runs `run` with the queued deliveries set aside, then queues them again.
  template <class Run> void holdPending(Run &&run);
  void bindAuthorFields(const std::shared_ptr<DynamicFieldStore> &fields);

  const EventGraph &graph_;
  std::shared_ptr<DynamicFieldStore> authorFields_;
  std::deque<Delivery> pending_;
  Origin deliveryOrigin_ = Origin::Seed;
  std::unordered_set<const X3DNode *> removed_;
  std::unordered_set<const X3DNode *> frozen_; // §10.4.2 StaticGroup descendants
  // Routed nodes outside the scene, by owner (X3DExecutionContext::addRoute):
  // a delivery to one that has been destroyed is dropped.
  std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>> loose_;
  inline bool destroyed(const X3DNode *node) const;
  std::size_t processDepth_ = 0;  // nested drains share the active timestamp
  // (address, retained old node value or empty, delivered value)
  using FieldObserver = std::function<void(const FieldAddress &, std::any, const std::any &, const FieldWriteEffects *)>;
  FieldWriteEffects (*prepareField_)(const X3DNode &, const FieldInfo &) = nullptr;
  std::function<bool(const FieldAddress &, const std::any &, const FieldWriteEffects *)> fieldFilter_;
  FieldObserver observer_;
  X3DExecutionContext *context_ = nullptr;
  bool hasGeneralFilters_ = false;
  std::vector<std::function<bool(const FieldAddress &, const std::any &)>> inputFilters_;
  void (*normalizeInput_)(const FieldAddress &, std::any &) = nullptr;
  void reportUnsent(const FieldAddress &addr, const FieldInfo &field, const std::any &value) const;
  std::vector<AuthorInputListener> authorInputListeners_;
  std::vector<AuthorInputListener> unsentListeners_;
  std::vector<DeliveryTap> deliveryTaps_;
  // Per-timestamp guards (reset by beginTimestamp). They persist across the
  // several process() calls one tick may make (the §4.4.8.3 step-4 re-eval
  // loop), so the per-field cap bounds the whole tick — not just one drain.
  std::unordered_map<RouteEdge, std::size_t, RouteEdgeHash> fired_;
  std::vector<BoundRoute> boundEdges_;
  std::size_t activeEdges_ = 0;
  EndpointTable endpoints_;
  std::size_t heldQueues_ = 0;
  std::size_t activeEndpoints_ = 0;
  std::uint64_t timestamp_ = 1;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EVENT_CASCADE_DECL_HPP
