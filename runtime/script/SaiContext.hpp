// SaiContext.hpp
// The in-process Scene Access Interface surface a Script backend calls back into
// (ISO/IEC 19775-1 §29.4.1, §4.9; ISO 19775-2). Read/set fields, add/delete
// routes, query browser info, print. This is the only sanctioned channel from a
// backend into the running scene, and it enforces the Script's directOutput gate.
//
// Every value crossing this surface is the runtime's own
// std::any field representation, never a scripting-language object.
// This is the runtime's Script-backend API, not a host API: hosts use the
// x3d::sdk facade or the C ABI, and other processes use X3DRC.
//
// directOutput / addRoute / deleteRoute gates (spec-checked, §29.2.6 + §29.4.1):
//   - getField(node, name)        : independent of directOutput.
//   - setField(self, name, value) : always permitted (a script may write its own
//                                   fields — chiefly its outputOnly outputs).
//   - setField(other, name, value): permitted only if directOutput==TRUE; else the
//                                   spec declares the result UNDEFINED, and we
//                                   take the safest conformant response: throw.
//   - addRoute / deleteRoute      : permitted only if directOutput==TRUE; else throw.
// A permitted self-write (to the Script's own field) is posted as an input event
// into the current cascade at the current timestamp, so it fans out along ROUTEs
// (§29.2.4 — the sanctioned output channel). A permitted cross-node write is an
// input event to the target field, sent when the script function completes
// (§29.2.6, ISO/IEC 19777-1 §4.3.5.2.2, ADR-0107): repeated writes to one field
// send the last value, and the event reaches the target's handlers and the
// ROUTEs from that field in the cascade that ran the function.
#ifndef X3D_RUNTIME_SAI_CONTEXT_HPP
#define X3D_RUNTIME_SAI_CONTEXT_HPP

#include "BrowserHooks.hpp"
#include "DynamicField.hpp"
#include "FieldValue.hpp"
#include "FieldTypeMatch.hpp"
#include "NativeMemory.hpp"
#include "NodeHandleTable.hpp"
#include "X3DEventGraph.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DFieldAddress.hpp"
#include "X3DSceneBridge.hpp"
#include "FieldRead.hpp"
#include "RecursionLimits.hpp"
#include "SceneNames.hpp"
#include "SceneTextFactory.hpp"
#include "x3d/core/X3DReflection.hpp"

#include "x3d/nodes/Script.hpp"  // Script::getDirectOutput()
#include "x3d/nodes/StaticGroup.hpp"

#include <algorithm>
#include <any>
#include <chrono>
#include <cstddef>
#include <deque>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {


/**
 * @brief In-process SAI surface for one Script node's backend.
 * @details Bound to (a) the owning Script (for the directOutput gate + browser
 *          identity) and (b) the X3DExecutionContext (the cascade + route graph
 *          + clock the script acts on). A backend is handed this at load() and
 *          calls these methods from script code (e.g. an ECMAScript `Browser`
 *          object and field accessors forward here).
 *
 *          Lifetime: the SaiContext does not own the Script or the context; the
 *          context lease rejects runtime access after context retirement.
 */
class SaiContext {
public:
  /**
   * @brief Construct a SAI surface for one script.
   * @param ctx The execution context (cascade, routes, clock).
   * @param scriptNode The owning Script node (gates direct writes / routes).
   * @param name Browser name reported by getName() (e.g. "x3d-cpp-gen").
   * @param version Browser version reported by getVersion().
   */
  SaiContext(X3DExecutionContext &ctx, x3d::nodes::Script &scriptNode, std::string name,
             std::string version)
      : ctx_(ctx), script_(scriptNode), name_(std::move(name)),
        version_(std::move(version)), active_(ctx.callbackLease()) {}

  /// The account of the values, nodes and names Scripts make the host hold.
  /// ScriptSystem shares one between its Scripts, set before the Script runs.
  void setNativeMemory(std::shared_ptr<NativeMemory> memory) {
    createdNodeCharge_.setMemory(std::move(memory));
  }
  NativeMemory &nativeMemory() const { return createdNodeCharge_.memory(); }

  /// Charge a value this Script's own field is about to hold. setField does so
  /// too; a backend that stores the value first calls this before.
  /// Throws std::length_error when the scene's Scripts hold too much.
  void chargeOwnField(const std::string &field, const std::any &value) {
    chargeWrite(&script_, nullptr, field, value);
  }

  // Native resources are separate from the backend's JavaScript heap quota.
  // Scene calls and source text are counted per tick, so a Script can go on
  // creating content; the other limits hold for the context's lifetime.
  // Source/root quotas are not a byte limit on an arbitrary host factory's
  // allocations: embedders must still bound parser expansion and scene memory.
  struct ResourceLimits {
    std::size_t logBytes = 1024 * 1024;
    std::size_t sceneSourceBytes = 16 * 1024 * 1024;
    std::size_t sceneCalls = 4096;
    std::size_t createdRoots = 65536;
    std::size_t heldDeclarations = 4096;
  };

  void setResourceLimits(ResourceLimits limits) {
    if (limits.logBytes < log_.size() ||
        limits.sceneSourceBytes < sceneSourceBytes_ ||
        limits.sceneCalls < sceneCalls_ ||
        limits.createdRoots < createdNodes_.size() ||
        limits.heldDeclarations < declarations_.size())
      throw std::invalid_argument("SaiContext: limits below resources already used");
    limits_ = limits;
  }
  const ResourceLimits &resourceLimits() const { return limits_; }
  bool logTruncated() const { return logTruncated_; }

  // Field access (§29.4.1 paragraph 1: read is unconditional).

  /**
   * @brief Read the last value of `fieldName` on `node` (boxed std::any).
   * @details Permitted regardless of directOutput. Returns an empty std::any if
   *          the node is null, the field is unknown, or the field is not readable
   *          (e.g. an inputOnly field has no get thunk).
   */
  std::any getField(X3DNode *node, const std::string &fieldName) const {
    requireActive();
    if (!node) return {};
    const auto info = fieldInfo(*node, fieldName);
    if (!info || !info->get) return {};
    auto value = info->get(*node);
    // Fields on ordinary nodes can also carry a reference to static content.
    if (auto *ref = std::any_cast<SFNode>(&value); ref && ctx_.isStaticDescendant(ref->get())) ref->reset();
    if (auto *list = std::any_cast<MFNode>(&value))
      std::erase_if(*list, [&](const auto &ref) { return ctx_.isStaticDescendant(ref.get()); });
    return value;
  }

  /**
   * @brief Set `fieldName` on `node` to `value`.
   * @details Gate (§29.2.6/§29.4.1):
   *            - node == owning Script: always allowed (its own fields/outputs).
   *            - node != owning Script: allowed only if directOutput==TRUE;
   *              otherwise throws std::logic_error (spec says "undefined").
   *          Semantics differ by target:
   *            - a self-write is posted as an input event into the current
   *              cascade so it carries the current timestamp and fans out via
   *              ROUTEs (the Script's own output channel, §29.2.4);
   *            - a permitted cross-node write is held until the function
   *              completes, then sent as an input event (commitDirectWrites,
   *              §29.2.6, ADR-0107): the target's handlers run and ROUTEs from
   *              the field fan out.
   * @throws std::logic_error on a gated cross-node write with directOutput FALSE.
   */
  void setField(X3DNode *node, const std::string &fieldName, std::any value) {
    setField(node, nullptr, fieldName, std::move(value));
  }

  /// As above, for a node the caller holds.
  void setField(const SFNode &node, const std::string &fieldName, std::any value) {
    setField(node.get(), node, fieldName, std::move(value));
  }

private:
  void setField(X3DNode *node, SFNode owner, const std::string &fieldName, std::any value) {
    requireActive();
    if (!node || ctx_.isStaticDescendant(node)) return;
    const bool self = node == static_cast<X3DNode *>(&script_);
    if (!self && !script_.getDirectOutput()) {
      // §29.4.1: directOutput FALSE + write to another node -> UNDEFINED.
      // Throwing is the safest conformant response.
      throw std::logic_error(
          "setField: Script directOutput=FALSE forbids writing "
          "field '" + fieldName + "' on another node");
    }
    if (self) {
      chargeWrite(node, owner, fieldName, value);
      // The Script's own field write is its output channel: post it as a
      // cascade seed so it fans out along ROUTEs (§29.2.4). A write to an
      // inputOutput field comes back to the Script as an event on that field;
      // remember its value so the ScriptSystem does not call set_<field> for it
      // (takeSelfPost), while an external write that arrives first still does.
      const auto declared = ctx_.authorFields().authorFieldList(script_);
      for (const FieldInfo &info : *declared) {
        if (info.x3dName != fieldName) continue;
        if (info.access == AccessType::InputOutput)
          selfPosts_[fieldName].push_back(SelfPost::of(info.type, value));
        break;
      }
      ctx_.postPhysicalEvent(node, fieldName, std::move(value));
      return;
    }
    // directOutput cross-node write: an input event sent when the script
    // function completes (§29.2.6, ISO/IEC 19777-1 §4.3.5.2.2, ADR-0107).
    // An unknown, outputOnly or type-mismatched write sends nothing.
    const auto info = fieldInfo(*node, fieldName);
    if (!info || info->access == AccessType::OutputOnly) return;
    const std::string &field = info->x3dName;
    if (!anyMatchesFieldType(value, info->type)) return;
    // The write is sent when the function returns, and the function may have
    // destroyed the node by then (removeRootNode, a field it cleared), so a
    // node whose owner is known (a scene node, one this script created) is
    // held weakly. Any other node's lifetime is the caller's.
    if (!owner) owner = ownerOf(node);
    chargeWrite(node, owner, field, value);
    // Repeated writes to one field send only the last value (§4.3.5.2.2).
    const auto [slot, fresh] =
        directWriteIndex_.try_emplace(FieldAddress{node, field}, directWrites_.size());
    if (!fresh) {
      directWrites_[slot->second].value = std::move(value);
      return;
    }
    directWrites_.push_back({node, owner, owner != nullptr, field, std::move(value)});
  }

public:

  /**
   * @brief Send the script function's directOutput writes as input events.
   * @details ScriptSystem calls this when each script function returns (or
   *          throws), so the events join the cascade that ran the function, in
   *          first-write order, each carrying its last written value.
   */
  void commitDirectWrites() {
    auto writes = std::exchange(directWrites_, {});
    directWriteIndex_.clear();
    if (!active()) return;
    for (DirectWrite &w : writes)
      if (const auto alive = w.owner.lock(); alive || !w.owned)
        (void)(alive ? ctx_.postEvent(alive, w.field, std::move(w.value))
                     : ctx_.postEvent(w.node, w.field, std::move(w.value)));
  }

  /// Staged value of a canonical field name, for merging a partial write.
  /// Ordinary field reads still see the committed scene value.
  std::any pendingDirectWrite(X3DNode &node, const std::string &field) const {
    requireActive();
    auto slot = directWriteIndex_.find(FieldAddress{&node, field});
    if (slot == directWriteIndex_.end()) return {};
    const DirectWrite &write = directWrites_[slot->second];
    return !write.owned || !write.owner.expired() ? write.value : std::any{};
  }

  /**
   * @brief Descriptor of `fieldName` on `node`, static or author-declared.
   * @details Accepts the `set_xxx` / `xxx_changed` aliases of an inputOutput
   *          field (§4.4.2.2); the returned descriptor carries the canonical
   *          name. nullopt if the node has no such field. Backends use this to
   *          marshal a script's `node.field` read or write by field type. A
   *          field with a fixed set of values is the SFString or MFString it
   *          is in X3D: `type` says so and `get` returns the token strings.
   */
  std::optional<FieldInfo> fieldInfo(const X3DNode &node,
                                     const std::string &fieldName) const {
    requireActive();
    std::optional<FieldInfo> info;
    if (!ctx_.isStaticDescendant(&node)) info = ctx_.protoFieldInfo(node, fieldName);
    if (!info) info = findField(node, resolveFieldAlias(&node, ctx_.authorFields(), fieldName));
    if (info && info->isEnum()) presentAsStrings(*info);
    return info;
  }

  // Routing (§29.4.1: dynamic route add/remove only when directOutput==TRUE).

  /**
   * @brief Dynamically add a ROUTE (from -> to). Requires directOutput==TRUE.
   * @details The route is validated with the same rules as a document ROUTE
   *          (X3DSceneBridge): both nodes must exist, both fields must exist
   *          (inputOutput `set_`/`_changed` aliases accepted, §4.4.2.2), the
   *          source must be an output (outputOnly/inputOutput), the sink an
   *          input (inputOnly/inputOutput), and the types must match exactly —
   *          X3D performs no implicit coercion across a ROUTE. The SAI names
   *          these failures INVALID_NODE / INVALID_FIELD (ISO/IEC 19775-2).
   * @throws std::logic_error if directOutput is FALSE.
   * @throws std::invalid_argument on an invalid node, field, direction or type.
   */
  void addRoute(X3DNode *fromNode, const std::string &fromField,
                X3DNode *toNode, const std::string &toField) {
    requireDirectOutput("addRoute");
    const auto [from, to] = routeEndpoints(fromNode, fromField, toNode, toField);
    if (!sameWireType(from.type, to.type))
      throw std::invalid_argument("addRoute: type mismatch '" +
                                  fromField + "' -> '" + toField + "'");
    for (const auto &source : from.targets)
      for (const auto &sink : to.targets)
        ctx_.addRoute(source, sink, ownerOf(source.node), ownerOf(sink.node));
  }

  /**
   * @brief Dynamically delete a ROUTE (from -> to). Requires directOutput==TRUE.
   *        Deleting a route that does not exist is a no-op.
   * @throws std::logic_error if directOutput is FALSE.
   * @throws std::invalid_argument if either node is null (INVALID_NODE).
   */
  void deleteRoute(X3DNode *fromNode, const std::string &fromField,
                   X3DNode *toNode, const std::string &toField) {
    requireDirectOutput("deleteRoute");
    if (!fromNode || !toNode)
      throw std::invalid_argument(
          "deleteRoute: INVALID_NODE (null or disposed node)");
    const auto from = routeEndpoint(*fromNode, fromField, true);
    const auto to = routeEndpoint(*toNode, toField, false);
    if (!from || !to) return;
    for (const auto &source : from->targets)
      for (const auto &sink : to->targets)
        ctx_.removeRoute(source, sink);
  }

  // Scene creation (SAI createX3DFromString / createVrmlFromString).

  /// Turns X3D source text into root nodes. Throws on unparsable text. The
  /// host injects it (ScriptSystem::setSceneFactory); the script layer itself
  /// has no parser.
  /// Parses scene text; stops (throwing) once `budget` is stopped.
  using SceneFactory = SceneTextFactory;

  void setSceneFactory(SceneFactory factory) { sceneFactory_ = std::move(factory); }
  void setSceneCapabilities(std::function<ModelCapabilities()> containing) {
    sceneCapabilities_ = std::move(containing);
  }

  /**
   * @brief Parse `text` into new nodes (SAI Browser.createX3DFromString).
   * @details Not gated by directOutput: creating nodes does not change the
   *          scene; inserting them into another node's field does, and that
   *          write is gated by setField. The created roots stay owned by this
   *          SaiContext for the script's lifetime, because a script's node
   *          handle does not keep a node alive (ADR-0048) and the script may
   *          insert them at any later time.
   * @throws std::logic_error if the host supplied no scene factory.
   * @throws std::length_error when a native creation quota is exhausted.
   * @details Valid text without nodes gives no roots (ISO/IEC 19775-2 6.3.16).
   * @throws std::runtime_error naming INVALID_X3D when the factory rejects the
   *         text, or reports content that is not X3D. A `lenient` call (a
   *         fetched file) prints that content to the log and keeps the rest.
   *         `baseUrl` is the directory of a fetched file; without it relative
   *         urls resolve as the Script's own do.
   */
  MFNode createX3DFromString(const std::string &text, bool lenient = false,
                             std::optional<std::string> baseUrl = {}) {
    requireActive();
    if (!sceneFactory_)
      throw std::logic_error(
          "createX3DFromString: the host supplied no scene factory");
    if (sceneCallsTick_ != ctx_.tickGeneration()) {
      sceneCallsTick_ = ctx_.tickGeneration();
      sceneCalls_ = sceneSourceBytes_ = 0;
    }
    if (sceneCalls_ >= limits_.sceneCalls ||
        text.size() > limits_.sceneSourceBytes - sceneSourceBytes_ ||
        createdNodes_.size() >= limits_.createdRoots)
      throw std::length_error("createX3DFromString: native resource limit");
    // Charge attempts before calling the host, including failures/empty results.
    ++sceneCalls_;
    sceneSourceBytes_ += text.size();
    clearCreatedNames();
    SceneFactory::Content made;
    try {
      auto references = hooks_.references ? hooks_.references() : SceneFactory::References{};
      if (baseUrl) references.baseUrl = std::move(*baseUrl);
      made = sceneFactory_.content(text, callBudget(), sceneCapabilities_ ? sceneCapabilities_() : ModelCapabilities{},
                                   references);
    } catch (const SceneFactory::NoNodes &) {
      if (text.find_first_not_of(" \t\r\n") == std::string::npos)
        throw std::runtime_error("INVALID_X3D: the text is empty");
    } catch (const ParseResourceLimitError &) {
      throw;
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::length_error &) {
      throw;
    } catch (const std::exception &e) {
      throw std::runtime_error(std::string("INVALID_X3D: ") + e.what());
    }
    if (!made.problems.empty()) {
      if (!lenient) throw std::runtime_error("INVALID_X3D: " + made.problems.front());
      for (const auto &problem : made.problems) printError("createX3DFromURL: " + problem + "\n");
    }
    for (const auto &problem : made.unresolved)
      printError(std::string(lenient ? "createX3DFromURL: " : "createX3DFromString: ") + problem + "\n");
    retainCreated(made.roots, made.scene ? nodeCount(*made.scene) : made.roots.size(), text.size());
    createdNames_ = std::move(made.names);
    if (made.scene) {
      for (const auto &name : scene_names::exported(*made.scene))
        createdExports_.insert(createdExports_.end(),
                               {name, scene_names::defNameOf(*made.scene, scene_names::exportedNode(*made.scene, name).get())});
      for (const auto &import : made.scene->imports)
        if (!import.aliasConflict && !made.scene->defs.contains(import.alias()) && made.scene->resolve(import.inlineDEF))
          createdImports_.insert(createdImports_.end(), {import.alias(), import.inlineDEF, import.importedDEF});
      createdDeclarations_ = proto_declarations::of(*made.scene, false);
      auto external = proto_declarations::of(*made.scene, true);
      createdDeclarations_.insert(createdDeclarations_.end(), external.begin(), external.end());
      if (hooks_.adopt) hooks_.adopt(*made.scene);
    }
    return std::move(made.roots);
  }

  /// The DEF names of the last createX3DFromString text.
  using CreatedNames = std::map<std::string, std::shared_ptr<X3DNode>>;
  const CreatedNames &createdNames() const { return createdNames_; }
  /// Its PROTO declarations, then its EXTERNPROTO declarations.
  const std::vector<proto_declarations::Declaration> &createdDeclarations() const { return createdDeclarations_; }
  /// Its EXPORT statements as [name, DEF name] pairs.
  const MFString &createdExports() const { return createdExports_; }
  /// Its IMPORT statements as [name, Inline DEF name, exported name] triples.
  const MFString &createdImports() const { return createdImports_; }
  void clearCreatedNames() {
    createdNames_.clear();
    createdExports_.clear();
    createdImports_.clear();
    createdDeclarations_.clear();
  }

  /// A PROTO or EXTERNPROTO declaration the Script holds.
  struct HeldDeclaration {
    proto_declarations::Declaration declaration;
    /// The load state this Script last saw; empty before it asked for a load.
    std::optional<proto_declarations::LoadState> state{};
  };
  /// The number the Script's side names a declaration by, the same each time.
  std::int32_t holdDeclaration(const proto_declarations::Declaration &declaration) {
    const auto found = std::find_if(declarations_.begin(), declarations_.end(),
                                    [&](const auto &held) { return held.declaration == declaration; });
    if (found == declarations_.end()) {
      if (declarations_.size() >= limits_.heldDeclarations)
        throw std::length_error("SaiContext: held-declaration limit");
      declarations_.push_back({declaration});
      return static_cast<std::int32_t>(declarations_.size());
    }
    return static_cast<std::int32_t>(found - declarations_.begin()) + 1;
  }
  HeldDeclaration &heldDeclaration(std::int32_t id) {
    if (id < 1 || static_cast<std::size_t>(id) > declarations_.size())
      throw std::invalid_argument("INVALID_NODE: not a PROTO declaration");
    return declarations_[static_cast<std::size_t>(id) - 1];
  }

  /**
   * @brief Make a node from a held declaration (SAI createInstance), kept
   *        alive as the roots of createX3DFromString are.
   * @throws INVALID_NODE when an EXTERNPROTO is still loading or cannot be loaded.
   */
  SFNode createInstance(std::int32_t id) {
    auto made = instantiateHeld(id);
    if (!made.node)
      throw std::runtime_error("newInstance: INVALID_NODE '" + heldDeclaration(id).declaration.name() + "': " + made.problem);
    retainCreated({made.node}, nodeCount(*made.scene));
    if (hooks_.adopt) hooks_.adopt(*made.scene);
    return made.node;
  }
  /// SAI requestImmediateLoad. Does nothing for a PROTO or a loaded EXTERNPROTO.
  void loadDeclaration(std::int32_t id) {
    const auto &held = heldDeclaration(id);
    if (held.declaration.external && held.state != proto_declarations::LoadState::Complete) instantiateHeld(id);
  }
  /// SAI checkLoadState of an EXTERNPROTO.
  proto_declarations::LoadState declarationState(std::int32_t id) {
    using proto_declarations::LoadState;
    const auto &held = heldDeclaration(id);
    if (!held.declaration.external) throw std::invalid_argument("loadState: INVALID_NODE: a PROTO is not loaded");
    if (held.state == LoadState::InProgress) return instantiateHeld(id).state;
    if (held.state) return *held.state;
    const auto *scene = hooks_.scene ? hooks_.scene() : nullptr;
    return scene ? proto_declarations::loadState(*scene, hooks_.document ? hooks_.document() : nullptr,
                                                 *held.declaration.external)
                 : LoadState::NotStarted;
  }

  /// What the createX3DFromURL callback now running receives: the root nodes,
  /// or nothing when no url could be loaded.
  const std::optional<MFNode> &loadedScene() const { return loadedScene_; }
  void setLoadedScene(std::optional<MFNode> roots) { loadedScene_ = std::move(roots); }

  /// The deadline of the script call in progress, which bounds scene parsing
  /// (createX3DFromString); none while no call runs or without a call budget.
  /// ScriptSystem sets it around each outermost engine call.
  void setCallDeadline(std::optional<std::chrono::steady_clock::time_point> deadline) {
    callDeadline_ = deadline;
  }
  std::optional<std::chrono::steady_clock::time_point> callDeadline() const { return callDeadline_; }
  /// Parsing and PROTO expansion run native code the engine cannot interrupt,
  /// so they stop at the deadline of the script call that asked.
  Budget callBudget() const {
    Budget budget;
    budget.deadline = callDeadline_;
    return budget;
  }

  /**
   * @brief Keep nodes the script created alive for its lifetime (see
   *        createX3DFromString), charged to the created-root quota.
   * @param made How many nodes `nodes` and their descendants are, charged to
   *        nativeMemory() while the script lives.
   * @param source Size of the text they came from, charged with them: their
   *        field values can be as long as it.
   * @throws std::length_error when a quota cannot hold them; nothing is kept.
   */
  void retainCreated(const MFNode &nodes, std::size_t made, std::size_t source = 0) {
    requireActive();
    const auto count = static_cast<std::size_t>(std::count_if(
        nodes.begin(), nodes.end(), [](const auto &node) { return bool(node); }));
    if (count > limits_.createdRoots - createdNodes_.size())
      throw std::length_error("SaiContext: created-root limit");
    // Reserve first: allocation failure must not leave partially retained roots.
    const auto required = createdNodes_.size() + count;
    if (required > createdNodes_.capacity()) {
      const auto growth = std::min(createdNodes_.capacity(),
                                   limits_.createdRoots - required);
      createdNodes_.reserve(required + growth);
    }
    if (made) createdNodeCharge_.add(made * NativeMemory::kNodeBytes + source);
    for (const auto &node : nodes)
      if (node) createdNodes_.push_back(node);
  }

  /// Services that reach past this Script (currentScene, createX3DFromURL,
  /// loadURL, replaceWorld, currentSpeed). ScriptSystem sets them; see
  /// BrowserHooks.hpp.
  void setBrowserHooks(BrowserHooks hooks) { hooks_ = std::move(hooks); }
  const BrowserHooks &browserHooks() const { return hooks_; }

  /// A write to a field of `node` would pass the directOutput gate.
  bool mayWrite(const X3DNode *node) const {
    return node == static_cast<const X3DNode *>(&script_) || script_.getDirectOutput();
  }

  // Browser info (§29.4.1; SAI Browser object).

  /** @brief Browser name (SAI Browser.getName()). */
  const std::string &getName() const { return name_; }

  /** @brief Browser version (SAI Browser.getVersion()). */
  const std::string &getVersion() const { return version_; }

  /** @brief Current scene time = the execution context clock (§29.2). */
  double currentTime() const { requireActive(); return ctx_.now(); }

  /** @brief Current frame rate (frames/sec). 0 until the embedder supplies it. */
  double currentFrameRate() const { return frameRate_; }

  /** @brief Set the reported frame rate (the embedder/ScriptSystem updates it). */
  void setCurrentFrameRate(double fps) { frameRate_ = fps; }

  /** @brief Capture output up to logBytes, then discard excess output.
   *         Inspect logTruncated() to detect truncation. No per-call reset. */
  void print(std::string_view message) {
    const auto count = std::min(message.size(), limits_.logBytes - log_.size());
    if (count) log_.append(message.data(), count);
    if (count != message.size()) logTruncated_ = true;
  }

  /** @brief print() an engine's error message on a line of its own: a line break first when
   *         the log does not end with one. */
  void printError(std::string_view message) {
    if (!log_.empty() && log_.back() != '\n') print("\n");
    print(message);
  }

  /** @brief Accumulated print() output (test/inspection surface). */
  const std::string &log() const { return log_; }

  /** @brief The owning Script node. */
  x3d::nodes::Script &script() const { requireActive(); return script_; }

  /** @brief The execution context this SAI acts on. */
  X3DExecutionContext &context() const { requireActive(); return ctx_; }

  /** @brief This script's SFNode handle table (see NodeHandleTable.hpp). The
   *         engine backends intern every node they hand to script code here and
   *         resolve script-supplied handles back through it. */
  NodeHandleTable &nodeHandles() { requireActive(); return nodeHandles_; }

  /// False once the execution context has retired. Backend callbacks run
  /// inside JavaScript engine frames, where a C++ exception must not unwind
  /// (QuickJS is C), so they check this instead of relying on requireActive.
  bool active() const noexcept {
    try { return active_ && active_(); } catch (...) { return false; }
  }

  /// True, once per write, when an event on inputOutput `fieldName` is the
  /// script's own write to it (see setField): it carries the value of the
  /// oldest unmatched write. A value that cannot be compared (no FieldValue
  /// form) matches in write order.
  bool takeSelfPost(const std::string &fieldName, X3DFieldType type,
                    const std::any &value) {
    auto it = selfPosts_.find(fieldName);
    if (it == selfPosts_.end() || it->second.empty()) return false;
    auto &pending = it->second;
    if (!pending.front().matches(type, value)) return false;
    pending.pop_front();
    return true;
  }
  /// The next event on inputOutput `fieldName` is the script's own write of
  /// `value` (takeSelfPost would answer true).
  bool ownPost(const std::string &fieldName, X3DFieldType type, const std::any &value) const {
    const auto it = selfPosts_.find(fieldName);
    return it != selfPosts_.end() && !it->second.empty() && it->second.front().matches(type, value);
  }
  /// Two values of a field hold the same: node values when they name the same nodes.
  static bool sameValue(X3DFieldType type, const std::any &a, const std::any &b) {
    return SelfPost::of(type, a).matches(type, b);
  }
  /// Forget writes whose event never arrived (the cascade refused the value).
  void clearSelfPosts() { selfPosts_.clear(); }

private:
  static void presentAsStrings(FieldInfo &info) {
    const bool list = info.type == X3DFieldType::MFEnum;
    info.type = list ? X3DFieldType::MFString : X3DFieldType::SFString;
    if (info.get)
      info.get = [list, read = info.getEnumString](const X3DNode &node) -> std::any {
        if (list) return MFString(x3d::core::parseEnumTokens(read(node)));
        return SFString(read(node));
      };
    info.view = nullptr;
    info.set = nullptr;
    info.getEnumString = nullptr;
    info.setEnumString = nullptr;
  }
  void requireActive() const {
    if (!active_()) throw std::logic_error("SaiContext: execution context retired");
  }

  void chargeWrite(X3DNode *node, const SFNode &owner, const std::string &field, const std::any &value) {
    nativeMemory().chargeField(node, owner ? owner : ctx_.sceneNodeRef(node), field, NativeMemory::bytesOf(value));
  }
  static std::size_t nodeCount(const Scene &scene) {
    std::size_t count = 0;
    detail::forEachNode(scene, [&](X3DNode *) { ++count; });
    return count;
  }

  void requireDirectOutput(const char *op) const {
    requireActive();
    if (!script_.getDirectOutput()) {
      throw std::logic_error(std::string(op) +
          ": Script directOutput=FALSE forbids dynamic route changes");
    }
  }

  using RouteEndpoint = X3DExecutionContext::ProtoInterfaceField;

  std::optional<RouteEndpoint> routeEndpoint(X3DNode &node, const std::string &field,
                                              bool asSource) const {
    return ctx_.routeEndpoint(node, field, asSource);
  }

  std::pair<RouteEndpoint, RouteEndpoint> routeEndpoints(
      X3DNode *fromNode, const std::string &fromField,
      X3DNode *toNode, const std::string &toField) const {
    if (!fromNode || !toNode)
      throw std::invalid_argument(
          "addRoute: INVALID_NODE (null or disposed node)");
    if (ctx_.isStaticDescendant(fromNode) || ctx_.isStaticDescendant(toNode))
      throw std::invalid_argument("addRoute: StaticGroup descendants cannot send or receive events");
    auto from = routeEndpoint(*fromNode, fromField, true);
    if (!from)
      throw std::invalid_argument("addRoute: INVALID_FIELD '" +
                                  fromField + "' on " + fromNode->nodeTypeName());
    auto to = routeEndpoint(*toNode, toField, false);
    if (!to)
      throw std::invalid_argument("addRoute: INVALID_FIELD '" +
                                  toField + "' on " + toNode->nodeTypeName());
    if (from->access != AccessType::OutputOnly &&
        from->access != AccessType::InputOutput)
      throw std::invalid_argument("addRoute: source field '" +
                                  fromField + "' is not an output");
    if (to->access != AccessType::InputOnly &&
        to->access != AccessType::InputOutput)
      throw std::invalid_argument("addRoute: sink field '" +
                                  toField + "' is not an input");
    return {std::move(*from), std::move(*to)};
  }

  // Include static and author fields. nullopt if absent.
  std::optional<FieldInfo> findField(const X3DNode &node,
                                            const std::string &name) const {
    if (ctx_.isStaticDescendant(&node) ||
        (name == "children" && dynamic_cast<const x3d::nodes::StaticGroup *>(&node)))
      return std::nullopt;
    return findEffectiveField(node, ctx_.authorFields(), name);
  }

  X3DExecutionContext &ctx_;
  x3d::nodes::Script &script_;
  // One pending self-write. Node values are kept as identities, not owning
  // references: a queued write must not keep a node the scene dropped alive.
  struct SelfPost {
    std::any value;                       // non-node types
    std::vector<const X3DNode *> nodes;   // SFNode/MFNode identity
    bool comparable = false;              // false: matches in write order

    static std::vector<const X3DNode *> identities(X3DFieldType type, const std::any &v,
                                                   bool &ok) {
      std::vector<const X3DNode *> out;
      ok = true;
      if (type == X3DFieldType::SFNode) {
        if (const auto *n = std::any_cast<SFNode>(&v)) out.push_back(n->get());
        else ok = false;
      } else if (const auto *list = std::any_cast<MFNode>(&v)) {
        for (const auto &n : *list) out.push_back(n.get());
      } else {
        ok = false;
      }
      return out;
    }
    static SelfPost of(X3DFieldType type, const std::any &v) {
      SelfPost p;
      if (type == X3DFieldType::SFNode || type == X3DFieldType::MFNode) {
        p.nodes = identities(type, v, p.comparable);
      } else {
        p.comparable = FieldValue::fromAny(type, v).has_value();
        if (p.comparable) p.value = v;
      }
      return p;
    }
    bool matches(X3DFieldType type, const std::any &v) const {
      if (!comparable) return true;
      if (type == X3DFieldType::SFNode || type == X3DFieldType::MFNode) {
        bool ok = false;
        return identities(type, v, ok) == nodes && ok;
      }
      return sameFieldValue(type, value, v);
    }
  };
  std::unordered_map<std::string, std::deque<SelfPost>> selfPosts_;
  proto_declarations::Instance instantiateHeld(std::int32_t id) {
    requireActive();
    if (!hooks_.instantiate) throw std::logic_error("newInstance: this host provides no currentScene");
    const auto declaration = heldDeclaration(id).declaration;
    auto made = hooks_.instantiate(declaration);
    if (declaration.external) heldDeclaration(id).state = made.state;
    return made;
  }

  // The owning pointer of a node this script can reach: a scene node, or a
  // node it created (a created root or a node inside one). Null otherwise.
  SFNode ownerOf(const X3DNode *node) const {
    if (!node) return nullptr;
    if (auto owner = ctx_.sceneNodeRef(node)) return owner;
    if (auto owner = nodeHandles_.find(node)) return owner; // most nodes a script passes; the walk is slow
    SFNode found;
    std::unordered_set<const X3DNode *> seen;
    const std::function<void(const SFNode &, std::size_t)> walk = [&](const SFNode &n,
                                                                      std::size_t depth) {
      if (found || !n || depth >= kMaxNestingDepth || !seen.insert(n.get()).second) return;
      if (n.get() == node) { found = n; return; }
      forEachChildNode(*n, [&](const FieldInfo &, const SFNode &child) { walk(child, depth + 1); });
    };
    // Newest first: a Script mostly works on what it just made.
    for (auto root = createdNodes_.rbegin(); !found && root != createdNodes_.rend(); ++root) walk(*root, 0);
    return found;
  }

  struct DirectWrite {
    X3DNode *node;
    std::weak_ptr<X3DNode> owner;
    bool owned;  ///< owner known: drop the write once it expires
    std::string field;
    std::any value;
  };
  std::vector<DirectWrite> directWrites_;  // sent by commitDirectWrites
  std::unordered_map<FieldAddress, std::size_t> directWriteIndex_; // into directWrites_
  std::string name_;
  std::string version_;
  double frameRate_ = 0.0;
  ResourceLimits limits_;
  NativeCharge createdNodeCharge_;
  std::size_t sceneSourceBytes_ = 0;
  std::size_t sceneCalls_ = 0;
  std::uint64_t sceneCallsTick_ = 0; // the tick the two count
  bool logTruncated_ = false;
  std::string log_;
  NodeHandleTable nodeHandles_;
  SceneFactory sceneFactory_;
  std::function<ModelCapabilities()> sceneCapabilities_;
  std::optional<std::chrono::steady_clock::time_point> callDeadline_;
  BrowserHooks hooks_;
  MFString createdExports_, createdImports_;
  CreatedNames createdNames_;
  std::vector<proto_declarations::Declaration> createdDeclarations_;
  std::vector<HeldDeclaration> declarations_;
  std::optional<MFNode> loadedScene_;
  MFNode createdNodes_;  // roots made by createX3DFromString (see there)
  std::function<bool()> active_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SAI_CONTEXT_HPP
