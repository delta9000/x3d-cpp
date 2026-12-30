// X3DRC 0.2 server core: sessions, admission, the one-submission-per-tick
// gate and event frames. The wire contract is docs/wiki/reference/x3drc.md.
#include "x3drc/server.hpp"

#include "address.hpp"
#include "codec.hpp"
#include "fail.hpp"
#include "json.hpp"
#include "rights.hpp"
#include "structure.hpp"

#include "DynamicField.hpp"
#include "FieldValue.hpp"
#include "AnchorSystem.hpp"
#include "NodePath.hpp"
#include "PointingSensorSystem.hpp"
#include "RuntimeSession.hpp"
#include "SceneNames.hpp"
#include "Validate.hpp"
#include "X3DParse.hpp"
#include "X3DEventGraph.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <exception>
#include <new>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace x3d::x3drc {

namespace {

using Clock = std::chrono::steady_clock;
using runtime::NodeId;
using runtime::RuntimeSession;
using x3d::core::AccessType;
using x3d::core::FieldInfo;
using x3d::nodes::X3DNode;
using ListenerId = runtime::X3DExecutionContext::ListenerId;

/// The versions spoken, oldest first. A later one only adds to an earlier one,
/// so a session's version changes nothing but what hello answers.
constexpr std::pair<int, int> kVersions[] = {{0, 1}, {0, 2}};
/// A host that has not ticked for this long reports `ticking: false`.
constexpr auto kTickingWindow = std::chrono::milliseconds(1000);

/// How much of a client's name and version the audit log keeps.
constexpr std::size_t kClientNameBytes = 128;

/// events.structure names at most this many parents, and scene.describe lists
/// at most this many placements.
constexpr std::size_t kNamedParents = 1000, kPlacements = 64;
/// The status of an update.structure lists at most this many DEF names.
constexpr std::size_t kNewNames = 1024;
/// How many nodes a session has removed can still be put back.
constexpr std::size_t kRemovedNodes = 32;

const char *accessName(AccessType a) {
  switch (a) {
  case AccessType::InitializeOnly: return "initializeOnly";
  case AccessType::InputOnly: return "inputOnly";
  case AccessType::OutputOnly: return "outputOnly";
  case AccessType::InputOutput: return "inputOutput";
  }
  return "initializeOnly";
}

bool isMF(x3d::core::X3DFieldType t) { return FieldValue(t).isMF(); }

std::uint64_t key(NodeId id) { return (std::uint64_t(id.slot) << 32) | id.generation; }

/// Whether `name` is an XML encoding attribute that the generated field tables
/// carry but that is not an X3D field (ISO/IEC 19776-1 §5.1).
bool encodingAttribute(std::string_view name) {
  return name == "DEF" || name == "USE" || name == "class" || name == "id" || name == "style" ||
         name == "IS";
}

// --- params helpers ----------------------------------------------------------

const JsonValue *member(const JsonValue &obj, const char *name) { return obj.member(name); }

std::string stringMember(const JsonValue &obj, const char *name, bool required) {
  const JsonValue *v = obj.member(name);
  if (!v) {
    if (required) throw invalidParams(std::string(name) + " is required");
    return {};
  }
  if (!v->isString()) throw invalidParams(std::string(name) + " must be a string");
  return std::string(v->str());
}

std::optional<bool> boolMember(const JsonValue &obj, const char *name) {
  const JsonValue *v = obj.member(name);
  if (!v) return std::nullopt;
  if (!v->isBool()) throw invalidParams(std::string(name) + " must be true or false");
  return v->boolean;
}

/// A non-negative integer member, or nothing when absent.
std::optional<std::size_t> indexMember(const JsonValue &obj, const char *name) {
  const JsonValue *v = obj.member(name);
  if (!v) return std::nullopt;
  if (!v->isNumber() || v->number < 0 || v->number != std::floor(v->number) ||
      v->number > 9007199254740991.0 ||
      v->numberLexeme().find_first_of(".eE") != std::string::npos)
    throw invalidParams(std::string(name) + " must be a non-negative integer");
  return static_cast<std::size_t>(v->number);
}

std::pair<int, int> parseVersion(const std::string &s) {
  const auto dot = s.find('.');
  if (dot == std::string::npos || dot == 0 || dot + 1 == s.size())
    throw invalidParams("a protocol version is major.minor");
  int major = 0, minor = 0;
  auto a = std::from_chars(s.data(), s.data() + dot, major);
  auto b = std::from_chars(s.data() + dot + 1, s.data() + s.size(), minor);
  if (a.ec != std::errc{} || a.ptr != s.data() + dot || b.ec != std::errc{} ||
      b.ptr != s.data() + s.size())
    throw invalidParams("a protocol version is major.minor");
  return {major, minor};
}

std::string versionText(const std::pair<int, int> &version) {
  return std::to_string(version.first) + "." + std::to_string(version.second);
}

/// A name for this server's world that no other server's has, so that a client
/// that reconnects can tell whether its handles still mean anything.
std::string newWorldId() {
  std::random_device random;
  char hex[17];
  std::snprintf(hex, sizeof hex, "%08x%08x", unsigned(random()), unsigned(random()));
  return std::string("w-") + hex;
}

/// The offset a list cursor `<prefix>N` stands for; an empty cursor is the start.
std::size_t cursorOffset(const std::string &cursor, std::string_view prefix) {
  if (cursor.empty()) return 0;
  std::size_t offset = 0;
  if (cursor.starts_with(prefix)) {
    const auto end = cursor.data() + cursor.size();
    const auto r = std::from_chars(cursor.data() + prefix.size(), end, offset);
    if (r.ec == std::errc{} && r.ptr == end) return offset;
  }
  throw invalidParams("unknown cursor");
}

/// The id echoed in a response; null when absent or not a string or number
/// (JSON-RPC 2.0 §5: the id of an invalid request is null).
std::string idText(const JsonValue *id) {
  if (!id) return "null";
  if (id->isString()) return quote(id->str());
  if (!id->isNumber()) return "null";
  return std::string(id->numberLexeme()).empty() ? number(id->number) : std::string(id->numberLexeme());
}

std::string response(const std::string &id, const std::string &result) {
  return R"({"jsonrpc":"2.0","id":)" + id + R"(,"result":)" + result + "}";
}
std::string errorResponse(const std::string &id, const Fail &f) {
  return R"({"jsonrpc":"2.0","id":)" + id + R"(,"error":)" + f.json() + "}";
}
std::string notification(const char *method, const std::string &params) {
  return std::string(R"({"jsonrpc":"2.0","method":")") + method + R"(","params":)" + params + "}";
}

} // namespace

// --- Wakeup and Channel ----------------------------------------------------------

void Wakeup::notify() {
  {
    std::lock_guard lock(mutex);
    pending = true;
  }
  cv.notify_all();
}

void Channel::receive(std::string message) {
  {
    std::lock_guard lock(mutex_);
    if (closing_ || peerClosed_ || inOverflow_) return;
    // The transport threads run ahead of service(); a peer that sends faster
    // than the host services it is cut off instead of queueing without bound.
    if (message.size() > maxInBytes_ - inBytes_) {
      inOverflow_ = true;
    } else {
      inBytes_ += message.size();
      inbound_.push_back(std::move(message));
    }
  }
  serverWake_->notify();
}

void Channel::closedByPeer() {
  {
    std::lock_guard lock(mutex_);
    peerClosed_ = true;
  }
  serverWake_->notify();
}

bool Channel::popOutgoing(std::string &message) {
  std::lock_guard lock(mutex_);
  if (outbound_.empty()) return false;
  message = std::move(outbound_.front());
  outbound_.pop_front();
  outBytes_ -= message.size();
  return true;
}

bool Channel::closeRequested(int &code, std::string &reason) const {
  std::lock_guard lock(mutex_);
  if (!closing_) return false;
  code = closeCode_;
  reason = closeReason_;
  return true;
}

std::size_t Channel::outgoingBytes() const {
  std::lock_guard lock(mutex_);
  return outBytes_;
}

void Channel::setWake(std::function<void()> wake) {
  std::lock_guard lock(mutex_);
  wake_ = std::move(wake);
}

Channel::Push Channel::push(std::string message, bool lossy, const Limits &limits) {
  std::function<void()> wake;
  {
    std::lock_guard lock(mutex_);
    if (closing_) return Push::Rejected;
    const std::size_t after = outBytes_ + message.size();
    if (lossy && after > limits.softOutgoingBytes) return Push::OverSoft;
    if (!lossy && after > limits.hardOutgoingBytes) return Push::Rejected;
    outBytes_ = after;
    outbound_.push_back(std::move(message));
    wake = wake_;
  }
  if (wake) wake();
  return Push::Queued;
}

void Channel::requestClose(int code, std::string reason) {
  std::function<void()> wake;
  {
    std::lock_guard lock(mutex_);
    if (closing_) return;
    closing_ = true;
    closeCode_ = code;
    closeReason_ = std::move(reason);
    inbound_.clear(); // nothing reads them any more
    inBytes_ = 0;
    wake = wake_;
  }
  if (wake) wake();
}

Channel::State Channel::state() const {
  std::lock_guard lock(mutex_);
  return {peerClosed_, inOverflow_, closing_};
}

bool Channel::takeInbound(std::string &message) {
  std::lock_guard lock(mutex_);
  if (inbound_.empty()) return false;
  message = std::move(inbound_.front());
  inbound_.pop_front();
  inBytes_ -= message.size();
  return true;
}

bool Channel::hasInbound() const {
  std::lock_guard lock(mutex_);
  return !inbound_.empty();
}

// --- Server state ------------------------------------------------------------------

namespace {

/// One subscribed field.
struct Selection {
  std::string at; ///< as the client wrote it
  X3DNode *node = nullptr;
  NodeId id;
  std::string handle;
  std::string field; ///< canonical
  FieldInfo info;
  ListenerId listener = 0;
  bool dirty = false; ///< latest: written since the last frame
  bool live = true;
};

struct Subscription {
  std::string id;
  bool every = false;
  bool structure = false; ///< events.structure; has no selections
  std::uint64_t seenScene = 0, seenRoutes = 0; ///< structure: the revisions last announced
  std::vector<Selection> selections;
  bool dropped = false; ///< every: frames dropped since the last overflow notice
  std::uint64_t dropFrom = 0, dropTo = 0;
};

/// One op of a submission after admission.
struct OpPlan {
  enum Kind { Set, SetIndex, Append, RemoveIndex, Clear, Send } kind = Set;
  std::size_t index = 0;
  FieldValue value; ///< Set: the value; SetIndex/Append: one-element MF
  std::size_t target = 0;
};

/// A `send`: one event for an inputOnly field.
struct SendPlan {
  X3DNode *node = nullptr;
  NodeId id; ///< none for a node of this request
  std::string field;
  FieldValue value;
  std::size_t op = 0;
};

/// One canonical (node, field) target and its composed candidate.
struct TargetPlan {
  X3DNode *node = nullptr;
  NodeId id; ///< none for a node of this request
  std::string field;
  FieldInfo info;
  bool urls = false; ///< a url field whose new urls the policy allows
  bool whole = false; ///< a set or clear decided the candidate at admission
  FieldValue candidate;
  std::vector<std::size_t> deferred; ///< indexed ops checked at preflight
  std::vector<std::size_t> ops;      ///< every op on this target, in order
  std::map<std::size_t, std::size_t> lastSetIndex;
};

/// pointer.click: a press, a drag when `to` is set, and a release, one tick each step.
struct ClickPlan {
  runtime::ViewRequest view;
  NodeId viewpoint, frame; ///< the nodes `view` names
  X3DNode *target = nullptr;
  NodeId targetId;
  std::string at; ///< the target as the client wrote it
  float x = 0, y = 0; ///< without a target
  std::optional<std::pair<float, float>> to;
  int width = 0, height = 0;
  // Once pressed:
  runtime::SessionView camera;
  runtime::PointerState pointer; ///< the click's own, which ticks see in place of the host's
  float fromX = 0, fromY = 0;
  int step = 0;
  bool released = false;
  std::uint64_t pressTick = 0;
  std::string met; ///< what the press met, as members of the status
};

struct Submission {
  std::string id;
  std::uint64_t session = 0;
  Role role = Role::Observer;
  std::size_t bytes = 0;
  std::vector<OpPlan> ops;
  std::vector<TargetPlan> targets;
  std::vector<SendPlan> sends;
  std::unique_ptr<EditPlan> edits; ///< update.structure
  std::unique_ptr<ClickPlan> click; ///< pointer.click
  std::vector<const char *> outcomes; ///< per op: "applied" or "superseded"
};

struct Session {
  std::uint64_t id = 0;
  std::shared_ptr<Channel> channel;
  Clock::time_point opened;
  std::size_t preHelloBytes = 0;
  bool hello = false;
  bool ended = false;
  Role role = Role::Observer;
  std::set<std::string> granted;
  std::string client;
  std::unordered_map<std::string, NodeId> handles;
  std::unordered_map<std::uint64_t, std::string> handleOf;
  std::size_t sweepAt = 1024; ///< the table size at which dead handles are dropped
  /// Nodes this session removed, oldest first, for an insert to put back.
  struct Removed {
    std::string handle;
    std::shared_ptr<X3DNode> node;
    std::vector<std::pair<std::string, std::shared_ptr<X3DNode>>> names; ///< DEF names it held, below it too
  };
  std::deque<Removed> removed;
  std::map<std::string, std::unique_ptr<Subscription>> subs;
  std::uint64_t nextSub = 1;
  std::size_t selected = 0;
  std::size_t queued = 0, queuedBytes = 0;
  /// every-mode changes captured since the last frame: (subscription, change)
  std::vector<std::pair<std::string, std::string>> captured;
  std::size_t capturedBytes = 0;
  bool captureFull = false;           ///< a change no longer fit in the next frame
  std::set<std::string> captureLost;  ///< subscriptions with a change left out since
  std::size_t waitingFrame = 0;       ///< size of the last frame the queue had no room for

  void clearCaptured() {
    captured.clear();
    capturedBytes = 0;
    captureFull = false;
    captureLost.clear();
  }
};

/// Field values as wire text, encoded once however many selections or sessions
/// ask within one read or one tick's frames. Holds no node values: their text
/// depends on the session.
struct ValueTexts {
  struct Entry {
    std::optional<std::string> text;
    std::size_t over = 0; ///< the text is known to be longer than this
  };
  std::map<std::pair<const X3DNode *, std::string>, Entry> entries;
};

/// Bytes one reply or frame may spend on values. A value that turns out not to
/// fit costs encoding time and adds nothing, so past a few budgets' worth of
/// those only small values are tried.
struct EncodeBudget {
  static constexpr std::size_t kSmall = 4096;
  std::size_t max = 0;  ///< the reply or frame
  std::size_t used = 0; ///< what it holds so far
  std::size_t wasted = 0;

  std::size_t room() const {
    const std::size_t left = max - std::min(max, used);
    return wasted > 4 * max ? std::min(left, kSmall) : left;
  }
  bool take(std::size_t bytes) {
    if (bytes > max - std::min(max, used)) return false;
    used += bytes;
    return true;
  }
};

struct NodeRule {
  const ExposeRule *rule;
  runtime::NodePath path; ///< when rule->at is set
  /// The node `path` named when it was last looked up. The rule stays with it
  /// while it lives, whatever moves in front of it or takes its name.
  mutable NodeId bound{};
  mutable bool wasBound = false;
};

} // namespace

struct Server::Impl {
  RuntimeSession &rt;
  const std::string world = newWorldId();
  ServerOptions options;
  std::shared_ptr<Wakeup> wake = std::make_shared<Wakeup>();

  std::mutex openMutex;
  std::vector<std::shared_ptr<Channel>> opening;
  std::atomic<std::size_t> count{0};
  /// Open connections that have not said hello and brought no role, oldest first.
  std::vector<std::shared_ptr<Channel>> waiting;
  std::vector<std::string> refusedLogins; ///< peers, for the audit log
  std::size_t refusedLoginsLost = 0;      ///< past kRefusedLogins since the last service()
  static constexpr std::size_t kRefusedLogins = 64;
  std::atomic<std::uint64_t> nextChannel{1};

  std::map<std::uint64_t, std::unique_ptr<Session>> sessions;
  std::deque<Submission> queue;
  std::uint64_t nextSubmission = 1;
  std::uint64_t nextHandle = 1; ///< of all sessions: a handle names one node for as long as the world runs
  static constexpr std::size_t kNearWork = 20'000;
  std::size_t nearWork = kNearWork; ///< what is left for noNodeText() in this message
  std::optional<Submission> clicking; ///< pressed and not yet released
  std::vector<NodeRule> rules;
  ListenerId detachListener = 0;
  bool faulted = false;
  ClientContent content{rt, options.limits};
  std::string faultReason; // the submission, tick and exception of the fault
  bool ticked = false;
  Clock::time_point lastTick;
  bool inFaultedTick = false;

  Impl(RuntimeSession &session, ServerOptions opts) : rt(session), options(std::move(opts)) {
    for (const auto &r : options.policy.expose) {
      NodeRule nr{&r, {}};
      if (!r.at.empty()) {
        std::string why;
        auto a = parseAddress(r.at, why);
        if (!a) throw std::invalid_argument("policy expose.at '" + r.at + "': " + why);
        if (!a->handle.empty() || a->hasField)
          throw std::invalid_argument("policy expose.at '" + r.at +
                                      "' must name a node by DEF name or root path");
        nr.path = a->path;
      }
      checkRule(nr);
      if (!r.at.empty()) (void)ruleNode(nr);
      rules.push_back(std::move(nr));
    }
    detachListener = ctx().addNodeDetachListener([this](const X3DNode *n) { onDetach(n); });
  }

  /// Reject an expose rule whose type, node or field names match nothing, so a
  /// typo does not silently expose less than intended. A node inside an Inline
  /// may load later and is not checked.
  void checkRule(const NodeRule &nr) {
    const ExposeRule &r = *nr.rule;
    const std::string where =
        r.at.empty() ? "policy expose type '" + r.type + "'" : "policy expose.at '" + r.at + "'";
    std::vector<std::shared_ptr<X3DNode>> made;
    std::vector<const X3DNode *> nodes;
    if (!r.type.empty()) {
      if (auto n = x3d::nodes::X3DNodeFactory::create(r.type)) {
        nodes.push_back(n.get());
        made.push_back(std::move(n));
      }
      runtime::detail::forEachNode(rt.scene(), [&](X3DNode *n) {
        if (n->nodeTypeName() == r.type) nodes.push_back(n);
      });
      if (nodes.empty()) throw std::invalid_argument(where + ": no such node type");
    } else if (const X3DNode *n = rt.findByPath(nr.path)) {
      nodes.push_back(n);
    } else if (nr.path.contexts.empty()) {
      throw std::invalid_argument(where + ": no such node in the scene");
    } else {
      return;
    }
    auto check = [&](const std::string &name) {
      if (name == "*") return;
      for (const X3DNode *n : nodes)
        for (const auto &f : fieldTable(*n))
          if (f.x3dName == name) return;
      const std::string canonical = runtime::resolveFieldAlias(fieldTable(*nodes.front()), name);
      if (canonical != name)
        throw std::invalid_argument(where + ": name the field " + canonical + ", not " + name);
      throw std::invalid_argument(where + ": " + nodes.front()->nodeTypeName() + " has no field " +
                                  name);
    };
    for (const auto &f : r.fields) check(f);
    for (const auto &[f, range] : r.ranges) check(f);
    for (const auto &[f, label] : r.labels) check(f);
  }

  ~Impl() {
    if (clicking) ctx().borrowPointer({}); // the session may live on without this server
    for (auto &[id, s] : sessions) dropSubscriptions(*s);
    ctx().removeListener(detachListener);
  }

  runtime::X3DExecutionContext &ctx() { return rt.context(); }

  // --- output ------------------------------------------------------------------

  /// Queue a message that must not be dropped; closes the connection with 4008
  /// when it cannot be queued.
  void send(Session &s, std::string message) {
    if (s.ended) return;
    if (s.channel->push(std::move(message), false, options.limits) != Channel::Push::Queued) {
      s.channel->requestClose(4008, "outgoing queue full");
      endSession(s);
    }
  }

  void audit(const std::string &line) {
    if (options.audit) options.audit(line);
  }

  std::string who(const Session &s) const {
    return "session=" + std::to_string(s.id) + " client=" + quote(s.client) +
           " peer=" + quote(s.channel->info().peer) + " role=" + roleName(s.role);
  }

  bool ticking() const { return ticked && Clock::now() - lastTick < kTickingWindow; }

  std::string clock() {
    return Obj()
        .str("world", world)
        .num("tick", ctx().tickGeneration())
        .num("time", ctx().now())
        .flag("ticking", ticking())
        .done();
  }

  // --- visibility --------------------------------------------------------------

  /// The node an `at` rule names. A position in the root scene is looked up
  /// once: whatever stands there later is not the node the policy meant.
  const X3DNode *ruleNode(const NodeRule &r) const {
    if (r.wasBound) {
      if (const X3DNode *n = rt.nodeById(r.bound)) return n;
      if (r.path.contexts.empty() && r.path.name.empty()) return nullptr;
    }
    const X3DNode *n = rt.findByPath(r.path);
    if (const NodeId id = n ? rt.idOf(n) : NodeId{}) {
      r.bound = id;
      r.wasBound = true;
    }
    return n;
  }

  bool ruleMatches(const NodeRule &r, const X3DNode *node) const {
    if (!r.rule->type.empty()) return node->nodeTypeName() == r.rule->type;
    return ruleNode(r) == node;
  }

  bool exposedByPolicy(const X3DNode *node) const {
    return std::any_of(rules.begin(), rules.end(),
                       [&](const NodeRule &r) { return ruleMatches(r, node); });
  }

  /// exposedByPolicy for a walk over many nodes: resolves each rule's address once.
  auto exposureTest() const {
    std::unordered_set<std::string_view> types;
    std::unordered_set<const X3DNode *> nodes;
    for (const auto &r : rules) {
      if (!r.rule->type.empty()) types.insert(r.rule->type);
      else if (const X3DNode *n = ruleNode(r)) nodes.insert(n);
    }
    return [types = std::move(types), nodes = std::move(nodes)](const X3DNode *n) {
      return nodes.count(n) > 0 || (!types.empty() && types.count(n->nodeTypeName()) > 0);
    };
  }

  bool visible(const Session &s, const X3DNode *node) const {
    return s.role >= Role::Editor || exposedByPolicy(node);
  }

  bool fieldExposed(const Session &s, const X3DNode *node, const std::string &field) const {
    return s.role >= Role::Editor || exposedByPolicy(node, field);
  }

  bool exposedByPolicy(const X3DNode *node, const std::string &field) const {
    for (const auto &r : rules) {
      if (!ruleMatches(r, node)) continue;
      for (const auto &f : r.rule->fields)
        if (f == "*" || f == field) return true;
    }
    return false;
  }

  /// Why this session may not write `field`, or nothing. A field the policy
  /// exposes brings its authored behaviour with it.
  std::optional<Fail> writeDenied(Role role, const X3DNode *node, const std::string &field,
                                  RouteWalk &walk, bool urls = false) {
    if (role == Role::Admin) return std::nullopt;
    const auto name = [&] { return node->nodeTypeName() + "." + field; };
    if (deniedBelowAdmin(*node, field) && !urls) return denied(name() + " needs the admin role");
    if (role == Role::Editor && !exposedByPolicy(node, field))
      if (auto hit = leadsOutside(ctx(), node, field, walk))
        return denied(name() + " needs the admin role: a ROUTE leads from it to " + *hit);
    return std::nullopt;
  }

  /// The intersection of the ranges every matching rule sets for `field`.
  std::optional<std::pair<double, double>> policyRange(const X3DNode *node,
                                                        const std::string &field) const {
    std::optional<std::pair<double, double>> range;
    for (const auto &r : rules)
      if (ruleMatches(r, node))
        if (auto it = r.rule->ranges.find(field); it != r.rule->ranges.end()) {
          if (!range) range = it->second;
          range->first = std::max(range->first, it->second.first);
          range->second = std::min(range->second, it->second.second);
        }
    return range;
  }

  const std::string *policyLabel(const X3DNode *node, const std::string &field) const {
    for (const auto &r : rules)
      if (ruleMatches(r, node))
        if (auto it = r.rule->labels.find(field); it != r.rule->labels.end()) return &it->second;
    return nullptr;
  }

  // --- handles and addresses -----------------------------------------------------

  std::string handleFor(Session &s, NodeId id) {
    if (auto it = s.handleOf.find(key(id)); it != s.handleOf.end()) return it->second;
    if (s.handles.size() >= s.sweepAt) {
      std::erase_if(s.handles, [&](const auto &entry) {
        return !ctx().nodeById(entry.second) && s.handleOf.erase(key(entry.second));
      });
      s.sweepAt = std::max<std::size_t>(1024, 2 * s.handles.size());
    }
    std::string h = "n-" + std::to_string(nextHandle++);
    s.handleOf.emplace(key(id), h);
    s.handles.emplace(h, id);
    return h;
  }

  /// Whether some session was once given `handle`: a dead one is not kept, and
  /// neither are those of a session that ended.
  bool gaveHandle(const std::string &handle) const {
    std::uint64_t n = 0;
    const auto end = handle.data() + handle.size();
    if (!handle.starts_with("n-") || handle.size() < 3 || handle[2] == '0') return false;
    const auto r = std::from_chars(handle.data() + 2, end, n);
    return r.ec == std::errc{} && r.ptr == end && n < nextHandle;
  }

  static constexpr std::size_t kNearLetters = 64;

  /// How many letters to add, drop or change to get from `a` to `b`, in any
  /// letter case; 3 for more than two. Looks at five places a letter.
  static std::size_t lettersApart(std::string_view a, std::string_view b) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    if (a.size() > b.size()) std::swap(a, b);
    if (b.size() - a.size() > 2 || b.size() > kNearLetters) return 3;
    std::array<std::uint8_t, kNearLetters + 3> before{}, row{};
    before.fill(3);
    for (std::size_t i = 0; i <= std::min<std::size_t>(2, a.size()); ++i) before[i] = static_cast<std::uint8_t>(i);
    for (std::size_t j = 1; j <= b.size(); ++j) {
      row.fill(3);
      std::uint8_t least = 3;
      for (std::size_t i = j > 2 ? j - 2 : 0; i <= std::min(j + 2, a.size()); ++i) {
        int here = before[i] + 1;
        if (i > 0) here = std::min({here, row[i - 1] + 1, before[i - 1] + (lower(a[i - 1]) != lower(b[j - 1]))});
        row[i] = static_cast<std::uint8_t>(std::min(here, 3));
        least = std::min(least, row[i]);
      }
      if (least == 3) return 3;
      std::swap(before, row);
    }
    return before[a.size()];
  }

  /// Why an address finds nothing, with the name that was probably meant. All
  /// addresses of one message share a bound on the search, `nearWork`.
  std::string noNodeText(const Session &s, const Address &a, std::string_view node) {
    std::string text = "no node at " + std::string(node);
    if (serverHandle(node)) return text + "; write $" + std::string(node) + " for the handle";
    const std::string *near = nullptr;
    if (const std::string &meant = a.path.name; a.path.contexts.empty() && !meant.empty() && meant.size() <= kNearLetters + 2) {
      std::size_t best = meant.size() < 4 ? 1 : 2;
      const std::size_t cost = 1 + rules.size() + meant.size() / 4;
      for (const auto &[name, there] : rt.scene().defs) {
        if (nearWork < cost) break;
        nearWork -= cost;
        if (!there || !visible(s, there.get())) continue;
        const auto apart = lettersApart(meant, name);
        if (apart > best || (near && apart == best)) continue;
        near = &name;
        best = apart;
      }
    }
    return text + (near ? "; did you mean " + *near + "?" : "") + (near ? " scene.query" : "; scene.query") + " lists the nodes";
  }

  struct NodeTarget {
    X3DNode *node;
    NodeId id;
  };

  /// `edits`: the request, whose own `$name` and `$name::DEF` count too.
  NodeTarget resolveNode(Session &s, const Address &a, std::string_view text, const EditPlan *edits = nullptr) {
    X3DNode *node = nullptr;
    NodeId id;
    if (edits && !a.handle.empty())
      if (const auto made = edits->find(a.handle, a.inner)) return {made.get(), {}};
    if (edits && !a.handle.empty() && (!a.inner.empty() || !serverHandle(a.handle)))
      throw notFound("no insert before this one in the request has as: \"" + a.handle + "\"");
    if (!a.handle.empty()) {
      auto it = s.handles.find(a.handle);
      if (it == s.handles.end() && !gaveHandle(a.handle))
        throw notFound("no handle $" + a.handle + " in this world");
      if (it != s.handles.end()) id = it->second;
      node = it != s.handles.end() ? ctx().nodeById(id) : nullptr;
      if (!node) throw err(code::StaleHandle, "stale_handle", "$" + a.handle + " names a deleted node, or came from another connection");
    } else {
      node = rt.findByPath(a.path);
      if (node) id = ctx().idOf(node);
      // A node that the session may not see gives the same answer as none.
      if (!node || !id || !visible(s, node)) throw notFound(noNodeText(s, a, text.substr(0, text.find('#'))));
    }
    if (!visible(s, node)) throw denied("the node is not exposed to the " + std::string(roleName(s.role)) + " role");
    return {node, id};
  }

  struct FieldTarget {
    std::string name;
    FieldInfo info;
    bool author = false;
  };

  /// The node's X3D fields: the generated table without its encoding
  /// attributes, then the author fields.
  std::vector<FieldInfo> fieldTable(const X3DNode &node) {
    auto table = runtime::effectiveFields(node, ctx().authorFields());
    const std::size_t generated = node.fields().size();
    std::size_t i = 0;
    std::erase_if(table, [&](const FieldInfo &f) {
      return i++ < generated && encodingAttribute(f.x3dName);
    });
    return table;
  }

  FieldTarget resolveField(Session &s, X3DNode *node, const std::string &name) {
    const bool hasAuthorFields = ctx().authorFields().hasAuthorFields(*node);
    // Only a node with author fields needs its effective interface assembled.
    x3d::core::FieldTable effective;
    if (hasAuthorFields) effective = fieldTable(*node);
    const auto &table = hasAuthorFields ? effective : node->fields();
    const auto *f = runtime::resolveReflectedField(table, name);
    if (f && (hasAuthorFields || !encodingAttribute(f->x3dName))) {
      const auto &canonical = f->x3dName;
      if (!fieldExposed(s, node, canonical))
        throw denied(canonical + " is not exposed to the " + std::string(roleName(s.role)) + " role");
      // A generated and an author field can share the canonical name.
      if (hasAuthorFields && canonical != name) f = runtime::resolveReflectedField(table, canonical);
      return {canonical, *f, hasAuthorFields && runtime::findField(*node, canonical) == nullptr};
    }
    throw notFound(node->nodeTypeName() + " has no field " + name + "; scene.describe lists its fields");
  }

  Address parse(const JsonValue *at, bool needField, const char *what = "at", bool requestNames = false) {
    if (!at || !at->isString()) throw invalidParams(std::string(what) + " must be an address string");
    std::string why;
    auto a = parseAddress(at->str(), why, requestNames);
    if (!a) throw invalidParams("address '" + std::string(at->str()) + "': " + why);
    if (needField && !a->hasField) throw invalidParams("address '" + std::string(at->str()) + "' names no field; write node#field, such as Lamp#intensity");
    return *a;
  }

  // --- values ------------------------------------------------------------------

  /// A value's wire text, or why there is none.
  struct Encoded {
    enum Kind { Text, NoValue, TooLarge, Hidden } kind = Text;
    std::string text;
  };

  static bool isNodeValue(const FieldValue &v) {
    return v.type() == x3d::core::X3DFieldType::SFNode || v.type() == x3d::core::X3DFieldType::MFNode;
  }

  /// `v` for this session in at most `max` bytes; Hidden when it would reveal a
  /// node the session cannot see.
  Encoded encodeFor(Session &s, const FieldValue &v, std::size_t max) {
    auto ref = [&](X3DNode *n) -> std::optional<std::string> {
      if (!n) return "null";
      const NodeId id = ctx().idOf(n);
      if (!id || !visible(s, n)) return std::nullopt;
      return Obj().str("$ref", handleFor(s, id)).done();
    };
    if (!isNodeValue(v)) {
      auto text = encodeValueWithin(v, max);
      if (!text) return {Encoded::TooLarge, {}};
      return {Encoded::Text, std::move(*text)};
    }
    std::string text;
    if (const auto *sf = v.get<x3d::core::SFNode>()) {
      auto r = ref(sf->get());
      if (!r) return {Encoded::Hidden, {}};
      text = std::move(*r);
    } else if (const auto *mf = v.get<x3d::core::MFNode>()) {
      Arr out;
      for (const auto &n : *mf) {
        auto r = ref(n.get());
        if (!r) return {Encoded::Hidden, {}};
        out.raw(*r);
        if (out.size() > max) return {Encoded::TooLarge, {}};
      }
      text = out.done();
    }
    if (text.size() > max) return {Encoded::TooLarge, {}};
    return {Encoded::Text, std::move(text)};
  }

  /// The field's current value within what `budget` has room for.
  Encoded encodeField(Session &s, ValueTexts &cache, EncodeBudget &budget, X3DNode *node,
                      const FieldInfo &info) {
    const std::size_t max = budget.room();
    ValueTexts::Entry *entry = nullptr;
    if (!info.isNode()) {
      entry = &cache.entries[{node, info.x3dName}];
      if (entry->text)
        return entry->text->size() > max ? Encoded{Encoded::TooLarge, {}} : Encoded{Encoded::Text, *entry->text};
      if (entry->over && max <= entry->over) return {Encoded::TooLarge, {}};
    }
    auto v = runtime::readFieldValue(*node, info);
    if (!v) return {Encoded::NoValue, {}};
    Encoded e = encodeFor(s, *v, max);
    if (e.kind == Encoded::TooLarge) budget.wasted += max;
    if (entry && e.kind == Encoded::TooLarge) entry->over = max;
    if (entry && e.kind == Encoded::Text) entry->text = e.text;
    return e;
  }

  static std::string hiddenValue() {
    return denied("the value names a node that is not exposed").json();
  }

  /// The JSON for one field's current value: `{"value":...}` or `{"error":...}`.
  std::string readOne(Session &s, ValueTexts &cache, EncodeBudget &budget, X3DNode *node,
                      const FieldInfo &info) {
    const Encoded e = encodeField(s, cache, budget, node, info);
    switch (e.kind) {
    case Encoded::NoValue: return Obj().raw("value", "null").done();
    case Encoded::Hidden: return Obj().raw("error", hiddenValue()).done();
    case Encoded::TooLarge: return Obj().raw("error", tooLargeToRead(budget).json()).done();
    case Encoded::Text: break;
    }
    return Obj().raw("value", e.text).done();
  }

  static Fail tooLargeToRead(const EncodeBudget &budget) {
    return resourceLimit("maxMessageBytes", budget.used == 0
                                                ? "the value is larger than a message"
                                                : "the reply is larger than a message; ask for fewer fields");
  }

  static std::string fieldTypeError(const FieldInfo &info, const char *op) {
    return std::string(op) + " needs an MF field; " + info.x3dName + " is " + wireTypeName(info.type);
  }

  /// Every enum token in `v` must be one of the field's tokens.
  static void checkTokens(const FieldInfo &info, const FieldValue &v, const std::string &base) {
    if (!info.isEnum() || info.enumTokens.empty()) return;
    auto known = [&](const std::string &t) {
      return std::any_of(info.enumTokens.begin(), info.enumTokens.end(),
                         [&](const char *k) { return t == k; });
    };
    if (const auto *one = v.get<std::string>()) {
      if (!known(*one))
        throw invalidValue("'" + *one + "' is not a token of " + info.x3dName)
            .with("pointer", quote(base))
            .with("tokens", tokens(info));
      return;
    }
    if (const auto *many = v.get<std::vector<std::string>>())
      for (std::size_t i = 0; i < many->size(); ++i)
        if (!known((*many)[i]))
          throw invalidValue("'" + (*many)[i] + "' is not a token of " + info.x3dName)
              .with("pointer", quote(base + pointerToken(i)))
              .with("tokens", tokens(info));
  }

  static std::string tokens(const FieldInfo &info) {
    Arr a;
    for (const char *t : info.enumTokens) a.str(t);
    return a.done();
  }

  /// Each numeric component of `v` must lie in the policy range.
  void checkPolicyRange(const X3DNode *node, const std::string &field, const FieldValue &v,
                        const std::string &base) const {
    const auto range = policyRange(node, field);
    if (!range) return;
    auto fail = [&](std::size_t i, bool scalar) {
      throw invalidValue(field + " is outside [" + number(range->first) + "," + number(range->second) + "]")
          .with("pointer", quote(scalar ? base : base + pointerToken(i)))
          .with("range", Arr().raw(number(range->first)).raw(number(range->second)).done());
    };
    auto check = [&](auto span, bool scalar) {
      for (std::size_t i = 0; i < span.size(); ++i)
        if (!(span[i] >= range->first && span[i] <= range->second)) fail(i, scalar);
    };
    const bool scalar = !v.isMF() && (v.floats().size() == 1 || v.doubles().size() == 1);
    check(v.floats(), scalar);
    check(v.doubles(), scalar);
    if (const auto *i = v.get<int>()) check(std::span<const int>(i, 1), true);
    if (const auto *is = v.get<std::vector<int>>()) check(std::span<const int>(*is), false);
  }

  /// The specification's range check on `candidate` (validateRanges on a
  /// scratch node), or empty when it passes.
  static std::string specRangeError(const X3DNode &node, const FieldInfo &info,
                                    const FieldValue &candidate) {
    if (info.isEnum() || !info.set) return {};
    auto scratch = x3d::nodes::createX3DNode(node.nodeTypeName());
    if (!scratch) return {};
    const FieldInfo *f = runtime::findField(*scratch, info.x3dName);
    if (!f || !f->set) return {};
    f->set(*scratch, candidate.toAny());
    std::vector<x3d::core::RangeDiagnostic> out;
    scratch->validateRanges(out);
    for (const auto &d : out)
      if (d.fieldName == info.x3dName) return d.detail;
    return {};
  }

  // --- sessions ------------------------------------------------------------------

  void acceptOpened() {
    std::vector<std::shared_ptr<Channel>> opened;
    {
      std::lock_guard lock(openMutex);
      opened.swap(opening);
    }
    for (auto &ch : opened) {
      auto s = std::make_unique<Session>();
      s->id = ch->id();
      s->channel = ch;
      s->opened = Clock::now();
      sessions.emplace(s->id, std::move(s));
    }
  }

  void dropSubscriptions(Session &s) {
    for (auto &[id, sub] : s.subs)
      for (auto &sel : sub->selections)
        if (sel.live) ctx().removeListener(sel.listener);
    s.subs.clear();
    s.selected = 0;
    s.clearCaptured();
  }

  /// End a session: its subscriptions stop and its queued submissions are
  /// cancelled. The connection is gone or closing, so no status is sent.
  void endSession(Session &s) {
    if (s.ended) return;
    s.ended = true;
    dropSubscriptions(s);
    cancelQueued(s, "the session ended");
    s.channel->requestClose(1000, "session ended");
  }

  void cancelQueued(Session &s, const std::string &why) {
    std::vector<std::string> out;
    for (auto it = queue.begin(); it != queue.end();) {
      if (it->session != s.id) {
        ++it;
        continue;
      }
      audit("cancelled submission=" + it->id + " " + who(s) + " reason=" + quote(why));
      if (!s.ended) out.push_back(cancelledStatus(*it, why));
      it = queue.erase(it);
    }
    s.queued = 0;
    s.queuedBytes = 0;
    sendAll(s, out);
  }

  static std::string cancelledStatus(const Submission &sub, const std::string &why) {
    return notification("update.status",
                        Obj()
                            .str("submission", sub.id)
                            .str("state", "cancelled")
                            .raw("error", err(code::Cancelled, "cancelled", why).json())
                            .done());
  }

  void removeEnded() {
    for (auto it = sessions.begin(); it != sessions.end();) {
      if (it->second->ended) {
        {
          std::lock_guard lock(openMutex);
          const auto &ch = it->second->channel;
          std::erase(waiting, ch);
          if (ch->counted_) --count;
        }
        it = sessions.erase(it);
      } else {
        ++it;
      }
    }
  }

  void close(Session &s, int code, const std::string &reason) {
    s.channel->requestClose(code, reason);
    endSession(s);
  }

  // --- dispatch ------------------------------------------------------------------

  void auditRefusedLogins() {
    std::vector<std::string> peers;
    std::size_t lost = 0;
    {
      std::lock_guard lock(openMutex);
      peers.swap(refusedLogins);
      std::swap(lost, refusedLoginsLost);
    }
    for (const auto &peer : peers) audit("auth_failed peer=" + quote(peer));
    if (lost) audit("auth_failed more=" + std::to_string(lost));
  }

  void service() {
    acceptOpened();
    auditRefusedLogins();
    const auto now = Clock::now();
    const auto deadline = now + options.limits.serviceBudget;
    std::vector<Session *> leaving;
    for (auto &[id, sp] : sessions) {
      Session &s = *sp;
      if (s.ended) continue;
      const auto state = s.channel->state();
      if (state.overflowed) {
        audit("inbound_overflow " + who(s));
        close(s, 4008, "inbound queue full");
      } else if (state.closing) {
        endSession(s); // its slot went to a newer connection
      } else if (state.closed) {
        leaving.push_back(&s);
      }
    }
    // One message per session per round. The first round always completes; the
    // later ones stop at the deadline.
    std::string message;
    bool more = true;
    for (bool first = true; more; first = false) {
      more = false;
      for (auto &[id, sp] : sessions) {
        if (sp->ended) continue;
        if (!first && Clock::now() >= deadline) break;
        if (!sp->channel->takeInbound(message)) continue;
        more = true;
        handle(*sp, message);
      }
      if (Clock::now() >= deadline) break;
    }
    // Messages a departed WebSocket peer left behind have no effect: nobody reads
    // the answers, and leaving cancels its submissions. A stdio peer that ended
    // its input may still read the answers, so its messages are all handled.
    for (Session *s : leaving) {
      if (s->ended) continue;
      if (s->channel->info().kind != ChannelInfo::Kind::WebSocket && s->channel->hasInbound()) continue;
      audit("closed " + who(*s));
      endSession(*s);
    }
    bool pending = false;
    for (auto &[id, sp] : sessions) {
      Session &s = *sp;
      if (!s.ended && !s.hello && now - s.opened > options.limits.helloTimeout)
        close(s, 4001, "no session.hello in time");
      if (!s.ended && s.channel->hasInbound()) pending = true;
    }
    if (pending) wake->notify(); // waitForWork must not sleep on them
    removeEnded();
  }

  void handle(Session &s, const std::string &text) {
    nearWork = kNearWork;
    if (!s.hello) {
      s.preHelloBytes += text.size();
      if (s.preHelloBytes > options.limits.preHelloBytes) {
        close(s, 4001, "too much data before session.hello");
        return;
      }
    }
    if (text.size() > options.limits.maxMessageBytes) {
      send(s, errorResponse("null", resourceLimit("maxMessageBytes", "the message is too large")));
      return;
    }
    x3d::json::Document root;
    try {
      root = x3d::json::parseComplete(text);
    } catch (const std::exception &e) {
      send(s, errorResponse("null", rpc(code::ParseError, std::string("parse error: ") + e.what())));
      return;
    }
    if (root->isArray()) {
      send(s, errorResponse("null", rpc(code::InvalidRequest, "batches are not allowed")));
      return;
    }
    if (!root->isObject()) {
      send(s, errorResponse("null", rpc(code::InvalidRequest, "a message is a JSON object")));
      return;
    }
    const JsonValue *idv = root->member("id");
    const bool isRequest = idv != nullptr;
    const std::string id = idText(idv);
    try {
      const JsonValue *version = root->member("jsonrpc");
      if (!version || !version->isString() || version->str() != "2.0")
        throw rpc(code::InvalidRequest, "jsonrpc must be \"2.0\"");
      if (idv && !idv->isString() && !idv->isNumber() && !idv->isNull())
        throw rpc(code::InvalidRequest, "id must be a string or a number");
      const JsonValue *method = root->member("method");
      if (!method || !method->isString()) throw rpc(code::InvalidRequest, "method must be a string");
      static const JsonValue empty = [] {
        JsonValue v;
        v.type = JsonType::Object;
        return v;
      }();
      const JsonValue *params = root->member("params");
      if (params && !params->isObject()) throw invalidParams("params must be an object");
      if (!params) params = &empty;
      const std::string m(method->str());
      if (!s.hello && m != "session.hello")
        throw err(code::NotInitialized, "not_initialized", "the first request must be session.hello");
      std::string result;
      bool closeAfter = false;
      if (m == "session.hello") result = hello(s, *params);
      else if (m == "session.close") {
        result = "{}";
        closeAfter = true;
      } else if (m == "session.ping") result = ping();
      else if (m == "scene.query") result = query(s, *params);
      else if (m == "scene.describe") result = describe(s, *params);
      else if (m == "scene.read") result = read(s, *params);
      else if (m == "scene.tree") result = tree(s, *params);
      else if (m == "scene.routes") result = routes(s, *params);
      else if (m == "scene.export") result = exportText(s, *params);
      else if (m == "update.submit") result = submit(s, *params, text.size(), id, isRequest);
      else if (m == "update.structure") result = structure(s, *params, text.size(), id, isRequest);
      else if (m == "view.render") result = render(s, *params);
      else if (m == "pointer.click") result = click(s, *params, text.size(), id, isRequest);
      else if (m == "events.subscribe") result = subscribe(s, *params);
      else if (m == "events.unsubscribe") result = unsubscribe(s, *params);
      else throw rpc(code::MethodNotFound, "unknown method " + m);
      if (closeAfter) {
        cancelQueued(s, "the session closed");
        if (isRequest) send(s, response(id, result));
        audit("closed " + who(s));
        close(s, 1000, "session.close");
        return;
      }
      if (isRequest && !result.empty()) send(s, response(id, result));
    } catch (const Fail &f) {
      if (isRequest) send(s, errorResponse(id, f));
      if (f.closeCode) close(s, f.closeCode, f.message);
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::exception &e) {
      if (isRequest) send(s, errorResponse(id, rpc(code::Internal, e.what())));
    }
  }

  // --- session.* -----------------------------------------------------------------

  std::string hello(Session &s, const JsonValue &p) {
    if (s.hello) throw rpc(code::InvalidRequest, "session.hello was already completed");
    const JsonValue *protocol = member(p, "protocol");
    if (!protocol || !protocol->isObject()) throw invalidParams("protocol {min, max} is required");
    const auto lo = parseVersion(stringMember(*protocol, "min", true));
    const auto hi = parseVersion(stringMember(*protocol, "max", true));
    std::string version;
    Arr supported;
    for (const auto &ours : kVersions) {
      supported.str(versionText(ours));
      if (lo <= ours && ours <= hi) version = versionText(ours);
    }
    if (version.empty())
      throw err(code::VersionMismatch, "version_mismatch", "this server speaks X3DRC " + versionText(std::begin(kVersions)[0]) + " to " + versionText(std::end(kVersions)[-1]))
          .with("supported", supported.done());

    std::optional<Role> role = s.channel->info().preauthorized;
    bool sentToken = false;
    if (!role) {
      const JsonValue *auth = member(p, "auth");
      std::string token;
      if (auth && auth->isObject()) token = stringMember(*auth, "token", false);
      sentToken = !token.empty();
      role = options.policy.roleOf(token);
    }
    if (!role) {
      audit("auth_failed peer=" + quote(s.channel->info().peer));
      Fail f = err(code::AuthFailed, "auth_failed",
                   sentToken ? "the server's policy has no such token"
                             : "auth.token is required; the server's policy lists the tokens");
      f.closeCode = 4003;
      throw f;
    }
    if (const JsonValue *client = member(p, "client"); client && client->isObject()) {
      s.client = stringMember(*client, "name", false);
      if (const auto v = stringMember(*client, "version", false); !v.empty()) s.client += " " + v;
      // Every audit line repeats the name.
      if (s.client.size() > kClientNameBytes) s.client.resize(kClientNameBytes);
    }
    std::set<std::string> allowed{"scene.read", "events.subscribe"};
    if (*role >= Role::Operator) allowed.insert("update.submit");
    if (options.policy.structure && *role >= *options.policy.structure) allowed.insert("update.structure");
    if (options.picture && *role >= options.policy.picture) allowed.insert("view.render");
    if (*role >= std::max(Role::Operator, options.policy.pointer) && takesPointer()) allowed.insert("pointer.click");
    const JsonValue *want = member(p, "want");
    if (want && !want->isArray()) throw invalidParams("want must be an array of strings");
    std::set<std::string> granted;
    if (!want) {
      granted = allowed;
    } else {
      for (const auto &w : want->array()) {
        if (!w.isString()) throw invalidParams("want must be an array of strings");
        if (allowed.count(std::string(w.str()))) granted.insert(std::string(w.str()));
      }
    }
    s.hello = true;
    {
      std::lock_guard lock(openMutex);
      std::erase(waiting, s.channel);
    }
    s.role = *role;
    s.granted = granted;
    audit("hello " + who(s));

    const auto &doc = rt.document();
    Obj components;
    for (const auto &c : doc.head.components) components.num(c.name, c.level);
    Arr grantedJson;
    for (const auto &g : granted) grantedJson.str(g);
    const auto &l = options.limits;
    return Obj()
        .str("protocol", version)
        .raw("server", serverInfo())
        .str("role", roleName(s.role))
        .raw("granted", grantedJson.done())
        .raw("x3d", Obj()
                        .str("version", doc.version)
                        .str("profile", doc.profileName())
                        .raw("components", components.done())
                        .done())
        .raw("clock", clock())
        .raw("limits", Obj()
                           .num("maxMessageBytes", l.maxMessageBytes)
                           .num("maxQueuedSubmits", l.maxQueuedSubmits)
                           .num("maxQueuedSubmitBytes", l.maxQueuedSubmitBytes)
                           .num("maxSelectedFields", l.maxSelectedFields)
                           .num("maxOps", l.maxOps)
                           .num("queryPageMax", l.queryPageMax)
                           .num("maxPictureSide", l.maxPictureSide)
                           .num("maxEdits", l.maxEdits)
                           .num("maxEditTextBytes", l.maxEditTextBytes)
                           .num("maxEditNodes", l.maxEditNodes)
                           .done())
        .done();
  }

  std::string serverInfo() const {
    Obj o;
    o.str("name", options.serverName);
    if (!options.serverVersion.empty()) o.str("version", options.serverVersion);
    return o.done();
  }

  std::string ping() {
    Obj o;
    o.str("world", world)
        .num("tick", ctx().tickGeneration())
        .num("time", ctx().now())
        .flag("ticking", ticking());
    if (ticked)
      o.num("lastTickAgeMs", std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - lastTick)
                                 .count());
    else
      o.raw("lastTickAgeMs", "null");
    return o.done();
  }

  void need(const Session &s, const char *capability) {
    if (!s.granted.count(capability))
      throw denied(std::string(capability) + " was not granted to this session");
  }

  /// Methods about the structure of the scene show all of it.
  static void needEditor(const Session &s, const char *method) {
    if (s.role < Role::Editor) throw denied(std::string(method) + " needs the editor role");
  }

  // --- scene.* -------------------------------------------------------------------

  std::size_t pageLimit(const JsonValue &p) const {
    const std::size_t limit = indexMember(p, "limit").value_or(std::min<std::size_t>(100, options.limits.queryPageMax));
    if (limit == 0 || limit > options.limits.queryPageMax)
      throw invalidParams("limit must be 1 to " + std::to_string(options.limits.queryPageMax));
    return limit;
  }

  /// The node that `at` names, or null when absent.
  X3DNode *optionalNode(Session &s, const JsonValue &p) {
    const JsonValue *at = member(p, "at");
    if (!at) return nullptr;
    const Address a = parse(at, false);
    if (a.hasField) throw invalidParams("at must name a node, not a field");
    return resolveNode(s, a, at->str()).node;
  }

  std::string handleOf(Session &s, const X3DNode *node) { return handleFor(s, ctx().idOf(node)); }

  std::string tree(Session &s, const JsonValue &p) {
    needEditor(s, "scene.tree");
    const std::size_t limit = pageLimit(p), depth = indexMember(p, "depth").value_or(2);
    X3DNode *at = optionalNode(s, p);
    auto authored = rt.authored();
    if (const X3DNode *instance = at ? authored.bodyOf(at) : nullptr)
      throw invalidParams("the node is in the body of the PROTO instance $" + handleOf(s, instance) + "; read the instance");
    Arr rows;
    std::size_t count = 0;
    std::string next;
    try {
      next = authored.tree(at ? ctx().sceneNodeRef(at) : nullptr, depth, stringMember(p, "cursor", false),
                           [&](const runtime::SceneTreeRow &row) {
                             if (count == limit) return false;
                             Obj o;
                             o.str("h", handleOf(s, row.node.get())).str("type", row.node->nodeTypeName());
                             if (!row.node->getDEF().empty()) o.str("def", row.node->getDEF());
                             if (row.instance) o.str("proto", row.instance->name);
                             if (!row.field.empty()) o.str("field", row.field);
                             o.num("index", row.index).num("depth", row.depth);
                             if (row.more) o.flag("more", true);
                             if (row.mountsScene) o.flag("inline", true);
                             const std::string text = o.done();
                             if (rows.size() + text.size() + 1 > readBudget()) return false;
                             rows.raw(text);
                             ++count;
                             return true;
                           });
    } catch (const std::invalid_argument &) {
      throw invalidParams("unknown cursor");
    }
    if (!count && !next.empty()) throw resourceLimit("maxMessageBytes", "one row is larger than a message");
    return Obj().raw("rows", rows.done()).raw("next", next.empty() ? "null" : quote(next)).done();
  }

  /// One end of a ROUTE. Its node is kept by identity, so that the list does
  /// not keep a removed node alive.
  struct RouteEnd {
    NodeId node;
    std::string field;
  };
  struct ListedRoute {
    RouteEnd from, to;
    NodeId mount;
  };
  /// The ROUTEs in listing order, built again when the scene or a ROUTE changed.
  struct RouteList {
    std::vector<ListedRoute> routes;
    std::uint64_t scene = 0, edits = 0;
    bool built = false;
  } routeList;

  const std::vector<ListedRoute> &listedRoutes() {
    const auto scene = ctx().sceneTopologyRevision(), edits = ctx().graph().edits();
    if (!routeList.built || routeList.scene != scene || routeList.edits != edits) {
      std::vector<ListedRoute> list;
      for (const auto &r : rt.authored().routes())
        list.push_back({{ctx().idOf(r.from.get()), r.fromField},
                        {ctx().idOf(r.to.get()), r.toField},
                        r.mount ? ctx().idOf(r.mount.get()) : NodeId{}});
      routeList = {std::move(list), scene, edits, true};
    }
    return routeList.routes;
  }

  std::string routes(Session &s, const JsonValue &p) {
    needEditor(s, "scene.routes");
    const std::size_t limit = pageLimit(p);
    std::size_t i = cursorOffset(stringMember(p, "cursor", false), "r-");
    const X3DNode *at = optionalNode(s, p);
    const auto &list = listedRoutes();
    const std::uint64_t only = at ? key(ctx().idOf(at)) : 0;
    Arr out;
    std::size_t count = 0;
    const auto matches = [&](const ListedRoute &r) { return !at || key(r.from.node) == only || key(r.to.node) == only; };
    for (; i < list.size(); ++i) {
      const auto &r = list[i];
      if (!matches(r)) continue;
      if (count == limit) break;
      const auto end = [&](const RouteEnd &e) { return Obj().str("h", handleFor(s, e.node)).str("field", e.field).done(); };
      Obj o;
      o.raw("from", end(r.from)).raw("to", end(r.to));
      if (r.mount) o.str("inline", handleFor(s, r.mount));
      const std::string text = o.done();
      if (out.size() + text.size() + 1 > readBudget()) {
        if (!count) throw resourceLimit("maxMessageBytes", "one ROUTE is larger than a message");
        break;
      }
      out.raw(text);
      ++count;
    }
    return Obj()
        .raw("routes", out.done())
        .raw("next", i < list.size() ? quote("r-" + std::to_string(i)) : "null")
        .done();
  }

  struct TextCheck {
    std::optional<std::string> problem; ///< what a loader finds wrong
    bool valid = false;
    std::vector<std::string> findings; ///< what `x3d validate` would say
  };

  /// Load and validate an exported text. Fetches no file that the text names,
  /// so it says nothing about what those hold or whether they are there.
  static TextCheck checkText(const std::string &text, codec::Encoding encoding) {
    TextCheck out;
    try {
      const auto document = codec::parseDocument(
          text, encoding, "", [](const auto &...) { return std::shared_ptr<runtime::ProtoDeclaration>(); },
          [](const auto &...) { return std::shared_ptr<runtime::Scene>(); });
      if (const auto problems = codec::sceneTextProblems(document); !problems.empty())
        out.problem = (problems[0].line > 0 ? "line " + std::to_string(problems[0].line) + ": " : "") + problems[0].message;
      using Category = runtime::DiagnosticCategory;
      const bool unread = std::ranges::any_of(document.protoWarnings, [](const auto &warning) {
        return warning.kind == runtime::ProtoWarning::Kind::UnresolvedExtern;
      });
      auto report = runtime::validate(document, {.routes = !unread, .fits = false, .fileHeader = true});
      std::erase_if(report.diagnostics, [](const auto &d) {
        return (d.category == Category::Inline && d.message.find("it has no url") == std::string::npos) ||
               (d.category == Category::Proto && d.severity == runtime::DiagnosticSeverity::Warning && d.resource &&
                d.resource->reason == runtime::extract::ResourceDiagnostic::Reason::Unresolved);
      });
      out.valid = !out.problem && report.valid();
      std::stable_partition(report.diagnostics.begin(), report.diagnostics.end(),
                            [](const auto &d) { return d.category != Category::ProfileLimit; });
      for (const auto &d : report.diagnostics)
        out.findings.push_back(std::string(runtime::severityName(d.severity)) + ": " + d.message);
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::exception &e) {
      out.problem = e.what();
    }
    return out;
  }

  std::string exportText(Session &s, const JsonValue &p) {
    needEditor(s, "scene.export");
    need(s, "scene.read");
    const std::string name = stringMember(p, "encoding", false);
    auto encoding = codec::Encoding::XML;
    if (name == "ClassicVRML") encoding = codec::Encoding::ClassicVRML;
    else if (name == "JSON") encoding = codec::Encoding::JSON;
    else if (!name.empty() && name != "XML") throw invalidParams("encoding is XML, ClassicVRML or JSON");
    X3DNode *at = optionalNode(s, p);
    if (const X3DNode *instance = at ? rt.authored().bodyOf(at) : nullptr)
      throw invalidParams("the node is in the body of the PROTO instance $" + handleOf(s, instance) + "; export the instance");
    const bool check = boolMember(p, "check").value_or(false);
    std::vector<std::string> omitted;
    std::optional<std::string> text;
    TextCheck checked;
    try {
      const std::string plain = rt.writeScene(encoding, at ? ctx().sceneNodeRef(at) : nullptr, &omitted, readBudget());
      if (check) checked = checkText(plain, encoding);
      text = quote(plain);
    } catch (const std::length_error &) {
    }
    std::string result;
    if (text) {
      Obj o;
      o.str("world", world).num("tick", ctx().tickGeneration()).num("time", ctx().now());
      o.raw("text", *text);
      if (check) o.flag("loads", !checked.problem).flag("valid", checked.valid);
      if (checked.problem) o.str("problem", cut(*checked.problem, 400));
      if (!checked.findings.empty()) {
        constexpr std::size_t kMost = 10;
        Arr findings;
        for (const auto &finding : std::span(checked.findings).first(std::min(kMost, checked.findings.size())))
          findings.str(cut(finding, 400));
        if (checked.findings.size() > kMost)
          findings.str("and " + std::to_string(checked.findings.size() - kMost) + " more");
        o.raw("findings", findings.done());
      }
      Arr left;
      for (const auto &sentence : omitted) left.str(sentence);
      if (!left.empty()) o.raw("omitted", left.done());
      result = o.done();
    }
    if (!text || result.size() > readBudget())
      throw resourceLimit("maxMessageBytes", at ? "the text is larger than a message; export the nodes below this one"
                                                : "the text is larger than a message; name a part of the scene with at");
    return result;
  }

  std::string query(Session &s, const JsonValue &p) {
    const std::string name = stringMember(p, "name", false);
    const std::string type = stringMember(p, "type", false);
    const bool exported = boolMember(p, "exported").value_or(false);
    const bool exposed = boolMember(p, "exposed").value_or(false);
    const std::string cursor = stringMember(p, "cursor", false);
    const std::size_t limit = pageLimit(p), offset = cursorOffset(cursor, "q-");
    const X3DNode *named = nullptr;
    if (!name.empty()) {
      std::string why;
      auto a = parseAddress(name, why);
      if (!a || !a->handle.empty() || a->hasField) throw invalidParams("name must be a node name");
      named = rt.findByPath(a->path);
      if (!named) return Obj().raw("nodes", "[]").raw("next", "null").done();
    }
    std::unordered_set<const X3DNode *> exports;
    if (exported)
      for (const auto &e : rt.scene().exports)
        if (auto it = rt.scene().defs.find(e.localDEF); it != rt.scene().defs.end())
          exports.insert(it->second.get());

    const bool onlyExposed = exposed || s.role < Role::Editor;
    const auto isExposed = exposureTest();
    std::vector<X3DNode *> matches;
    std::unordered_set<const X3DNode *> seen;
    runtime::detail::forEachNode(rt.scene(), [&](X3DNode *n) {
      if (!n || !seen.insert(n).second) return;
      if (named && n != named) return;
      if (!type.empty() && n->nodeTypeName() != type) return;
      if (exported && !exports.count(n)) return;
      if (onlyExposed && !isExposed(n)) return;
      if (!ctx().idOf(n)) return;
      matches.push_back(n);
    });
    Arr nodes;
    const std::size_t end = std::min(matches.size(), offset + limit);
    for (std::size_t i = std::min(offset, matches.size()); i < end; ++i) {
      X3DNode *n = matches[i];
      auto path = rt.pathOf(n);
      nodes.raw(Obj()
                    .str("h", handleFor(s, ctx().idOf(n)))
                    .raw("path", path ? quote(runtime::formatNodePath(*path)) : "null")
                    .str("type", n->nodeTypeName())
                    .done());
    }
    return Obj()
        .raw("nodes", nodes.done())
        .raw("next", end < matches.size() ? quote("q-" + std::to_string(end)) : "null")
        .done();
  }

  std::string describeField(Session &s, X3DNode *node, const FieldInfo &f, RouteWalk &walk) {
    const bool readable = f.access != AccessType::InputOnly && f.isReadable();
    const bool isStatic = runtime::findField(*node, f.x3dName) != nullptr;
    const bool writable = s.role >= Role::Operator && s.granted.count("update.submit") &&
                          !f.isNode() && isStatic &&
                          (f.access == AccessType::InputOnly ||
                           (f.access == AccessType::InputOutput &&
                            (f.isEnum() ? static_cast<bool>(f.setEnumString) : f.isWritable()))) &&
                          !writeDenied(s.role, node, f.x3dName, walk, takesUrls(options.policy.urls, *node, f.x3dName));
    Obj o;
    o.str("name", f.x3dName)
        .str("type", wireTypeName(f.type))
        .str("access", accessName(f.access))
        .flag("readable", readable)
        .flag("writable", writable);
    if (f.isEnum()) o.raw("tokens", tokens(f));
    if (const auto r = policyRange(node, f.x3dName))
      o.raw("range", Arr().raw(number(r->first)).raw(number(r->second)).done());
    if (const auto *l = policyLabel(node, f.x3dName)) o.str("label", *l);
    return o.done();
  }

  std::string describe(Session &s, const JsonValue &p) {
    const Address a = parse(member(p, "at"), false);
    const auto t = resolveNode(s, a, member(p, "at")->str());
    Arr fields;
    RouteWalk walk;
    if (a.hasField) {
      auto f = resolveField(s, t.node, a.field);
      fields.raw(describeField(s, t.node, f.info, walk));
    } else {
      for (const auto &f : fieldTable(*t.node))
        if (fieldExposed(s, t.node, f.x3dName)) fields.raw(describeField(s, t.node, f, walk));
    }
    auto path = rt.pathOf(t.node);
    Obj o;
    o.str("h", handleFor(s, t.id))
        .raw("path", path ? quote(runtime::formatNodePath(*path)) : "null")
        .str("type", t.node->nodeTypeName());
    if (s.role >= Role::Editor && !a.hasField) describeStructure(s, o, t.node);
    return o.raw("fields", fields.done()).done();
  }

  /// Where a node stands and how large it is, for editors.
  void describeStructure(Session &s, Obj &o, X3DNode *node) {
    auto authored = rt.authored();
    const auto place = authored.placeOf(ctx().sceneNodeRef(node));
    if (place.instance) {
      o.str("body", handleOf(s, place.instance.get()));
    } else {
      if (const auto *instance = authored.instanceOf(*node)) o.str("proto", instance->name);
      Arr placements;
      for (std::size_t i = 0; i < std::min(place.slots.size(), kPlacements); ++i) {
        const auto &slot = place.slots[i];
        Obj one;
        if (slot.parent) one.str("into", handleOf(s, slot.parent.get()));
        if (!slot.field.empty()) one.str("field", slot.field);
        placements.raw(one.num("index", slot.index).done());
      }
      o.raw("placements", placements.done());
      if (place.slots.size() > kPlacements) o.flag("morePlacements", true);
    }
    const auto boxes = authored.worldBoxes(*node, kPlacements + 1);
    if (boxes.empty()) return;
    const auto corners = [](const runtime::Aabb &box) {
      const auto point = [](const x3d::core::SFVec3f &v) {
        return Arr().raw(number(v.x)).raw(number(v.y)).raw(number(v.z)).done();
      };
      return Obj().raw("min", point(box.min)).raw("max", point(box.max)).done();
    };
    runtime::Aabb around;
    Arr each;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
      around.unionWith(boxes[i]);
      if (i < kPlacements) each.raw(corners(boxes[i]));
    }
    if (around.empty) return;
    o.raw("bounds", corners(around));
    if (boxes.size() > 1) o.raw("boundsEach", each.done());
    if (boxes.size() > kPlacements) o.flag("moreBounds", true);
  }

  std::string read(Session &s, const JsonValue &p) {
    need(s, "scene.read");
    const JsonValue *list = member(p, "fields");
    if (!list || !list->isArray()) throw invalidParams("fields must be an array of addresses");
    if (list->array().size() > options.limits.maxSelectedFields)
      throw resourceLimit("maxSelectedFields", "too many fields in one read");
    Arr out;
    // The whole reply stays within one message: a value that would carry it
    // past the limit is reported per field instead.
    ValueTexts cache;
    EncodeBudget budget{readBudget()};
    for (const auto &entry : list->array()) {
      std::string one;
      try {
        const Address a = parse(&entry, true, "a field");
        const auto t = resolveNode(s, a, entry.str());
        const auto f = resolveField(s, t.node, a.field);
        if (f.info.access == AccessType::InputOnly || !f.info.isReadable())
          throw accessError(f.name + " is inputOnly and holds no value");
        one = readOne(s, cache, budget, t.node, f.info);
        if (!budget.take(one.size() + 1)) throw tooLargeToRead(budget);
      } catch (const Fail &f) {
        one = Obj().raw("error", f.json()).done();
        budget.used += one.size() + 1;
      }
      out.raw(std::move(one));
    }
    return Obj()
        .str("world", world)
        .num("tick", ctx().tickGeneration())
        .num("time", ctx().now())
        .raw("fields", out.done())
        .done();
  }

  /// The bytes of field results one scene.read reply may carry.
  std::size_t readBudget() const {
    return options.limits.maxMessageBytes - std::min<std::size_t>(options.limits.maxMessageBytes, 256);
  }

  // --- update.submit ---------------------------------------------------------------

  std::string submit(Session &s, const JsonValue &p, std::size_t bytes, const std::string &rpcId,
                     bool isRequest) {
    if (!isRequest) throw invalidParams("update.submit must be a request");
    if (s.role < Role::Operator) throw denied("update.submit needs the operator role");
    need(s, "update.submit");
    for (const auto &[k, v] : p.object())
      if (k != "ops") throw invalidParams("unknown member '" + std::string(k) + "' in update.submit");
    const JsonValue *ops = member(p, "ops");
    if (!ops || !ops->isArray() || ops->array().empty())
      throw invalidParams("ops must be a non-empty array");
    checkQueue(s, bytes);
    Submission sub;
    sub.session = s.id;
    sub.role = s.role;
    sub.bytes = bytes;
    admitOps(s, sub, *ops);
    accept(s, std::move(sub), rpcId);
    return {};
  }

  void checkQueue(const Session &s, std::size_t bytes) {
    if (faulted) throw err(code::Faulted, "faulted", "the world faulted; it needs a reload");
    if (s.queued + 1 > options.limits.maxQueuedSubmits)
      throw resourceLimit("maxQueuedSubmits", "too many queued submissions in this session");
    if (s.queuedBytes + bytes > options.limits.maxQueuedSubmitBytes)
      throw resourceLimit("maxQueuedSubmitBytes", "too many queued submission bytes in this session");
  }

  void admitOps(Session &s, Submission &sub, const JsonValue &ops) {
    if (ops.array().size() > options.limits.maxOps)
      throw resourceLimit("maxOps", "more than " + std::to_string(options.limits.maxOps) + " ops");
    RouteWalk walk;
    for (std::size_t i = 0; i < ops.array().size(); ++i) {
      try {
        admitOp(s, sub, ops.array()[i], i, walk);
      } catch (Fail &f) {
        if (!f.has("op")) f.with("op", number(i));
        throw;
      }
    }
    // A candidate decided at admission gets the specification's range check now.
    for (auto &t : sub.targets) {
      if (!t.whole || !t.deferred.empty()) continue;
      if (auto why = specRangeError(*t.node, t.info, t.candidate); !why.empty())
        throw invalidValue(why).with("pointer", quote("")).with("op", number(t.ops.back()));
    }
  }

  void accept(Session &s, Submission sub, const std::string &rpcId) {
    sub.id = "u-" + std::to_string(nextSubmission++);
    ++s.queued;
    s.queuedBytes += sub.bytes;
    if (options.audit) {
      std::string line = "accepted submission=" + sub.id + " " + who(s) + " ops=" + std::to_string(sub.ops.size());
      if (sub.edits)
        line += " edits=" + std::to_string(sub.edits->edits.size()) + " nodes=" + std::to_string(sub.edits->made.size());
      audit(line);
    }
    const std::string result = Obj().str("submission", sub.id).str("state", "accepted").done();
    send(s, response(rpcId, result));
    if (!s.ended) queue.push_back(std::move(sub));
  }

  void admitOp(Session &s, Submission &sub, const JsonValue &op, std::size_t i, RouteWalk &walk) {
    if (!op.isObject()) throw invalidParams("an op is an object");
    for (const auto &[k, v] : op.object())
      if (k != "op" && k != "at" && k != "value" && k != "index")
        throw invalidParams("unknown member '" + std::string(k) + "' in an op");
    const std::string kindName = stringMember(op, "op", true);
    OpPlan plan;
    if (kindName == "set") plan.kind = OpPlan::Set;
    else if (kindName == "setIndex") plan.kind = OpPlan::SetIndex;
    else if (kindName == "append") plan.kind = OpPlan::Append;
    else if (kindName == "removeIndex") plan.kind = OpPlan::RemoveIndex;
    else if (kindName == "clear") plan.kind = OpPlan::Clear;
    else if (kindName == "send") plan.kind = OpPlan::Send;
    else throw invalidParams("unknown op '" + kindName + "'");
    const bool wantsIndex = plan.kind == OpPlan::SetIndex || plan.kind == OpPlan::RemoveIndex;
    const bool sends = plan.kind == OpPlan::Send;
    const bool wantsValue = sends || plan.kind == OpPlan::Set || plan.kind == OpPlan::SetIndex ||
                            plan.kind == OpPlan::Append;
    const JsonValue *value = op.member("value");
    if (wantsValue && !value) throw invalidParams(kindName + " needs value");
    if (!wantsValue && value) throw invalidParams(kindName + " takes no value");
    const auto index = indexMember(op, "index");
    if (wantsIndex && !index) throw invalidParams(kindName + " needs index");
    if (!wantsIndex && index) throw invalidParams(kindName + " takes no index");
    plan.index = index.value_or(0);

    const JsonValue *at = op.member("at");
    const Address a = parse(at, true, "at", sub.edits != nullptr);
    const auto node = resolveNode(s, a, at->str(), sub.edits.get());
    const auto field = resolveField(s, node.node, a.field);
    const FieldInfo &info = field.info;
    const bool urls = takesUrls(options.policy.urls, *node.node, field.name);
    if (auto why = writeDenied(s.role, node.node, field.name, walk, urls)) throw *why;
    if (sends && info.access != AccessType::InputOnly)
      throw accessError(field.name + " is " + accessName(info.access) + "; send is for inputOnly fields" +
                        (info.access == AccessType::InputOutput ? ", set writes this one" : ""));
    if (!sends && info.access != AccessType::InputOutput)
      throw accessError(field.name + " is " + accessName(info.access) +
                        (info.access == AccessType::InputOnly ? "; send reaches it" : "; X3DRC writes inputOutput fields only"));
    if (info.isNode()) throw accessError(field.name + " is node-valued; update.structure edits nodes");
    if (field.author) throw accessError(field.name + " is a Script author field; X3DRC does not write those");
    if (!sends && !(info.isEnum() ? static_cast<bool>(info.setEnumString) : info.isWritable()))
      throw accessError(field.name + " has no setter");
    if (plan.kind != OpPlan::Set && !sends && !isMF(info.type))
      throw err(code::TypeMismatch, "type_mismatch", fieldTypeError(info, kindName.c_str()));

    if (wantsValue) {
      Decoded d = plan.kind == OpPlan::Set || sends ? decodeValue(info.type, *value) : decodeElement(info.type, *value);
      if (!d.value)
        throw invalidValue(field.name + " (" + wireTypeName(info.type) + "): " + d.error.message).with("pointer", quote(d.error.pointer));
      // Element pointers are relative to the op's value, which is one element.
      checkTokens(info, *d.value, "");
      checkPolicyRange(node.node, field.name, *d.value, "");
      if (const auto *given = d.value->get<x3d::core::MFString>();
          urls && s.role < Role::Admin && given &&
          !urlsAllowed(options.policy.urls, *node.node, field.name, *given, urlBase(node.node)))
        throw denied(node.node->nodeTypeName() + "." + field.name + " takes only urls that the policy allows, or needs the admin role");
      plan.value = std::move(*d.value);
    }
    if (sends) {
      sub.sends.push_back({node.node, node.id, field.name, std::move(plan.value), i});
      sub.outcomes.push_back("applied");
      sub.ops.push_back(std::move(plan));
      return;
    }

    // Canonical target: one per (node, field) whatever spelling reached it.
    std::size_t ti = 0;
    for (; ti < sub.targets.size(); ++ti)
      if (sub.targets[ti].node == node.node && sub.targets[ti].field == field.name) break;
    if (ti == sub.targets.size()) {
      TargetPlan t;
      t.node = node.node;
      t.id = node.id;
      t.field = field.name;
      t.info = info;
      t.urls = urls;
      t.candidate = FieldValue(info.type);
      sub.targets.push_back(std::move(t));
    }
    TargetPlan &t = sub.targets[ti];
    plan.target = ti;
    sub.outcomes.push_back("applied");
    auto supersedeAll = [&] {
      for (std::size_t k : t.ops) sub.outcomes[k] = "superseded";
      t.deferred.clear();
      t.lastSetIndex.clear();
    };
    auto outOfRange = [&](std::size_t n) {
      return err(code::IndexOutOfRange, "index_out_of_range",
                 "index " + std::to_string(plan.index) +
                     (n == 0 ? " of an empty candidate"
                             : " of a candidate with " + std::to_string(n) + " elements"));
    };
    switch (plan.kind) {
    case OpPlan::Set:
      supersedeAll();
      t.whole = true;
      t.candidate = plan.value;
      break;
    case OpPlan::Clear:
      supersedeAll();
      t.whole = true;
      t.candidate = FieldValue(info.type);
      break;
    case OpPlan::SetIndex:
      if (auto prev = t.lastSetIndex.find(plan.index); prev != t.lastSetIndex.end())
        sub.outcomes[prev->second] = "superseded";
      t.lastSetIndex[plan.index] = i;
      if (t.whole) {
        if (!setElement(t.candidate, plan.index, plan.value)) throw outOfRange(elementCount(t.candidate));
      } else {
        t.deferred.push_back(i);
      }
      break;
    case OpPlan::Send: break;
    case OpPlan::Append:
    case OpPlan::RemoveIndex:
      t.lastSetIndex.clear();
      if (t.whole) {
        if (plan.kind == OpPlan::Append) appendElement(t.candidate, plan.value);
        else if (!removeElement(t.candidate, plan.index)) throw outOfRange(elementCount(t.candidate));
      } else {
        t.deferred.push_back(i);
      }
      break;
    }
    t.ops.push_back(i);
    sub.ops.push_back(std::move(plan));
  }

  /// What the relative urls of a node resolve against.
  const std::string &urlBase(const X3DNode *node) const {
    return rt.scene().baseUrlOf(rt.context().sceneNodeRef(node), rt.baseUrl());
  }

  /// Execution preflight: generations, ROUTEs added since admission, deferred index bounds against the live
  /// value and range checks on the final candidates. Nothing is written.
  std::optional<Fail> preflight(Submission &sub) {
    RouteWalk walk;
    for (auto &t : sub.targets) {
      if (!stillThere(sub, t.node, t.id))
        return err(code::StaleHandle, "stale_handle", t.field + "'s node was deleted")
            .with("op", number(t.ops.front()));
      if (auto why = writeDenied(sub.role, t.node, t.field, walk, t.urls))
        return why->with("op", number(t.ops.front()));
      if (!t.deferred.empty()) {
        auto live = runtime::readFieldValue(*t.node, t.info);
        if (!live) return rpc(code::Internal, "cannot read " + t.field);
        // A whole write never precedes a deferred op: it clears the deferred list.
        t.candidate = std::move(*live);
        for (std::size_t k : t.deferred) {
          const OpPlan &op = sub.ops[k];
          bool ok = true;
          if (op.kind == OpPlan::SetIndex) ok = setElement(t.candidate, op.index, op.value);
          else if (op.kind == OpPlan::Append) appendElement(t.candidate, op.value);
          else if (op.kind == OpPlan::RemoveIndex) ok = removeElement(t.candidate, op.index);
          if (!ok)
            return err(code::IndexOutOfRange, "index_out_of_range",
                       "index " + std::to_string(op.index) + " of " + t.field + " with " +
                           std::to_string(elementCount(t.candidate)) + " elements")
                .with("op", number(k));
        }
        // Appends to the live value are the one way a field outgrows what a
        // message carries; past that it could neither be read nor bounded.
        std::optional<std::size_t> append;
        for (std::size_t k : t.deferred)
          if (sub.ops[k].kind == OpPlan::Append) append = k;
        if (append && (readBudget() < 16 || !encodeValueWithin(t.candidate, readBudget() - 16)))
          return resourceLimit("maxMessageBytes", t.field + " would be larger than a message")
              .with("op", number(*append));
        if (auto why = specRangeError(*t.node, t.info, t.candidate); !why.empty())
          return invalidValue(why).with("pointer", quote("")).with("op", number(t.ops.back()));
      }
      try {
        content.write(t.node, t.candidate);
      } catch (Fail &f) {
        return f.with("op", number(t.ops.back()));
      }
    }
    for (const auto &send : sub.sends) {
      if (!stillThere(sub, send.node, send.id))
        return err(code::StaleHandle, "stale_handle", send.field + "'s node was deleted").with("op", number(send.op));
      if (auto why = writeDenied(sub.role, send.node, send.field, walk)) return why->with("op", number(send.op));
    }
    return std::nullopt;
  }

  bool stillThere(const Submission &sub, const X3DNode *node, NodeId id) {
    return id ? ctx().nodeById(id) == node : sub.edits && sub.edits->made.count(node);
  }

  // --- view.render and pointer.click -----------------------------------------------

  /// Whether the host's session answers a pointer at all.
  bool takesPointer() const {
    return rt.context().template findSystem<runtime::PointingSensorSystem>() ||
           rt.context().template findSystem<runtime::AnchorSystem>();
  }

  static x3d::core::SFVec3f pointMember(const JsonValue &p, const char *name) {
    const JsonValue *v = member(p, name);
    const Decoded d = decodeValue(x3d::core::X3DFieldType::SFVec3f, *v);
    const auto *point = d.value ? d.value->get<x3d::core::SFVec3f>() : nullptr;
    if (!point) throw invalidParams(std::string(name) + " must be a point [x, y, z] in world coordinates");
    return *point;
  }

  /// The members that say where to look from: viewpoint, frame, whole, or from and to.
  runtime::ViewRequest viewRequest(Session &s, const JsonValue *p) {
    runtime::ViewRequest out;
    if (!p) return out;
    if (!p->isObject()) throw invalidParams("view must be an object");
    for (const auto &[k, v] : p->object())
      if (k != "viewpoint" && k != "frame" && k != "whole" && k != "from" && k != "to")
        throw invalidParams("unknown member '" + std::string(k) + "' in view; there are viewpoint, frame, whole, from and to");
    const JsonValue *viewpoint = member(*p, "viewpoint"), *frame = member(*p, "frame");
    const bool eye = member(*p, "from") != nullptr;
    if (const JsonValue *whole = member(*p, "whole")) {
      if (!whole->isBool()) throw invalidParams("whole must be true or false");
      out.whole = whole->boolean;
    }
    if ((viewpoint != nullptr) + (frame != nullptr) + out.whole + eye > 1)
      throw invalidParams("a view takes one of viewpoint, frame, whole and from");
    if (member(*p, "to") && !eye) throw invalidParams("to needs from");
    if (viewpoint) {
      const std::string name = stringMember(*p, "viewpoint", true);
      if (name.starts_with('$')) {
        out.viewpoint = resolveNode(s, parse(viewpoint, false, "viewpoint"), name).node;
      } else {
        // The list in the message holds names that a lower role may not see, and
        // one that it does not see is as good as none.
        std::string why = "no such Viewpoint that this role can see";
        try {
          out.viewpoint = runtime::findViewpoint(rt, name);
        } catch (const std::invalid_argument &e) {
          if (s.role >= Role::Editor) why = e.what();
        }
        if (!out.viewpoint || !visible(s, out.viewpoint)) throw notFound(why);
      }
    }
    if (frame) {
      const Address a = parse(frame, false, "frame");
      if (a.hasField) throw invalidParams("frame must name a node, not a field");
      out.frame = resolveNode(s, a, frame->str()).node;
    }
    if (eye)
      out.eye = runtime::ViewRequest::Eye{pointMember(*p, "from"),
                                          member(*p, "to") ? pointMember(*p, "to") : x3d::core::SFVec3f{0, 0, 0}};
    return out;
  }

  runtime::SessionView lookFrom(const runtime::ViewRequest &request) {
    try {
      return runtime::sessionView(rt, request);
    } catch (const std::invalid_argument &e) {
      throw invalidValue(e.what());
    }
  }

  std::pair<int, int> pictureSize(const JsonValue &p) const {
    const std::size_t max = options.limits.maxPictureSide;
    const auto side = [&](const char *name, std::size_t usual) {
      const std::size_t v = indexMember(p, name).value_or(std::min(usual, max));
      if (v < 1 || v > max) throw invalidParams(std::string(name) + " must be 1 to " + std::to_string(max));
      return static_cast<int>(v);
    };
    return {side("width", 640), side("height", 480)};
  }

  static void onlyMembers(const JsonValue &p, const char *method, std::initializer_list<std::string_view> known) {
    for (const auto &[k, v] : p.object())
      if (std::ranges::find(known, std::string_view(k)) == known.end())
        throw invalidParams("unknown member '" + std::string(k) + "' in " + method);
  }

  std::string render(Session &s, const JsonValue &p) {
    if (!options.picture) throw denied("this server draws no pictures");
    if (s.role < options.policy.picture)
      throw denied("view.render needs the " + std::string(roleName(options.policy.picture)) + " role");
    need(s, "view.render");
    onlyMembers(p, "view.render", {"view", "width", "height"});
    const auto [width, height] = pictureSize(p);
    const auto view = lookFrom(viewRequest(s, member(p, "view")));
    const PictureReply picture = options.picture(rt, view, width, height);
    if (picture.png.empty()) throw rpc(code::Internal, "the picture could not be encoded");
    Obj o;
    o.str("world", world).num("tick", ctx().tickGeneration()).num("time", ctx().now());
    o.num("width", width).num("height", height);
    if (view.viewpoint && visible(s, view.viewpoint)) o.str("viewpoint", handleOf(s, view.viewpoint));
    o.num("shapes", picture.shapes).num("inView", picture.inView).raw("coverage", number(picture.coverage));
    const auto list = [&](const char *name, const std::vector<std::string> &lines) {
      if (lines.empty()) return;
      constexpr std::size_t kLines = 20, kLineBytes = 300;
      Arr out;
      for (std::size_t i = 0; i < std::min(lines.size(), kLines); ++i) out.str(cut(lines[i], kLineBytes));
      o.raw(name, out.done());
    };
    list("empty", picture.empty);
    // They can name what the policy does not expose.
    if (s.role < Role::Editor && !picture.warnings.empty())
      list("warnings", {std::to_string(picture.warnings.size()) + (picture.warnings.size() == 1 ? " warning" : " warnings") +
                        ", for the editor role to read"});
    else
      list("warnings", picture.warnings);
    if (o.size() + picture.png.size() / 3 * 4 + 64 > readBudget())
      throw resourceLimit("maxMessageBytes", "the picture is larger than a message; ask for a smaller width and height");
    return o.str("png", base64(picture.png)).done();
  }

  static std::string cut(const std::string &text, std::size_t max) {
    if (text.size() <= max) return text;
    std::size_t end = max;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
    return text.substr(0, end) + "...";
  }

  static std::string base64(std::string_view bytes) {
    static constexpr char kLetters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
      const auto at = [&](std::size_t k) { return k < bytes.size() ? unsigned(static_cast<unsigned char>(bytes[k])) : 0u; };
      const unsigned v = at(i) << 16 | at(i + 1) << 8 | at(i + 2);
      out += kLetters[v >> 18];
      out += kLetters[v >> 12 & 63];
      out += i + 1 < bytes.size() ? kLetters[v >> 6 & 63] : '=';
      out += i + 2 < bytes.size() ? kLetters[v & 63] : '=';
    }
    return out;
  }

  static float shareMember(const JsonValue &v, const std::string &name) {
    if (!v.isNumber() || !(v.number >= 0 && v.number <= 1))
      throw invalidParams(name + " must be from 0 to 1, counted from the top left corner of the picture");
    return static_cast<float>(v.number);
  }

  std::string click(Session &s, const JsonValue &p, std::size_t bytes, const std::string &rpcId, bool isRequest) {
    if (!isRequest) throw invalidParams("pointer.click must be a request");
    if (!takesPointer()) throw denied("this world takes no pointer");
    if (const Role lowest = std::max(Role::Operator, options.policy.pointer); s.role < lowest)
      throw denied("pointer.click needs the " + std::string(roleName(lowest)) + " role");
    need(s, "pointer.click");
    onlyMembers(p, "pointer.click", {"at", "x", "y", "to", "view", "width", "height"});
    checkQueue(s, bytes);
    auto plan = std::make_unique<ClickPlan>();
    const JsonValue *at = member(p, "at"), *x = member(p, "x"), *y = member(p, "y");
    if ((at != nullptr) == (x != nullptr) || !x != !y) throw invalidParams("a click takes a node as at, or x and y");
    if (at) {
      const Address a = parse(at, false);
      if (a.hasField) throw invalidParams("at must name a node, not a field");
      const auto target = resolveNode(s, a, at->str());
      plan->target = target.node;
      plan->targetId = target.id;
      plan->at = at->str();
    } else {
      plan->x = shareMember(*x, "x");
      plan->y = shareMember(*y, "y");
    }
    if (const JsonValue *to = member(p, "to")) {
      if (!to->isArray() || to->array().size() != 2) throw invalidParams("to must be [x, y]");
      plan->to = {shareMember(to->array()[0], "to[0]"), shareMember(to->array()[1], "to[1]")};
    }
    std::tie(plan->width, plan->height) = pictureSize(p);
    plan->view = viewRequest(s, member(p, "view"));
    if (plan->view.viewpoint) plan->viewpoint = ctx().idOf(plan->view.viewpoint);
    if (plan->view.frame) plan->frame = ctx().idOf(plan->view.frame);
    Submission sub;
    sub.session = s.id;
    sub.role = s.role;
    sub.bytes = bytes;
    sub.click = std::move(plan);
    accept(s, std::move(sub), rpcId);
    return {};
  }

  /// The press: aims in the scene as of the last tick and puts the button down
  /// for the tick that comes.
  std::optional<Fail> press(Session &s, ClickPlan &plan) {
    const auto gone = [&](const X3DNode *node, NodeId id) { return node && ctx().nodeById(id) != node; };
    if (gone(plan.target, plan.targetId) || gone(plan.view.viewpoint, plan.viewpoint) || gone(plan.view.frame, plan.frame))
      return err(code::StaleHandle, "stale_handle", "a node of the click was deleted");
    if (const auto &host = ctx().pointerState(); host.buttonDown || !host.edges.empty())
      return err(code::NotClickable, "not_clickable", "the host's own pointer is pressed; click again when it is released");
    try {
      plan.camera = lookFrom(plan.view);
    } catch (const Fail &f) {
      return f;
    }
    const auto aim = plan.target ? runtime::aimAtNode(rt, plan.camera, plan.target, plan.width, plan.height)
                                 : runtime::aimAtPoint(rt, plan.camera, plan.x, plan.y, plan.width, plan.height);
    if (aim.problem != runtime::PointerAim::Problem::None) {
      std::string blocker;
      Fail fail = err(code::NotClickable, "not_clickable", runtime::describeProblem(aim, plan.at, [&](const X3DNode *node) {
        if (!node || !visible(s, node)) return std::string("another node");
        const NodeId id = ctx().idOf(node);
        blocker = id ? handleFor(s, id) : "";
        const std::string type = node->nodeTypeName();
        return node->getDEF().empty() ? (blocker.empty() ? type : type + " $" + blocker) : node->getDEF();
      }));
      if (aim.problem == runtime::PointerAim::Problem::OutOfView) fail.message += "; give view to look from elsewhere";
      if (!blocker.empty()) fail.with("blocker", quote(blocker));
      return fail;
    }
    plan.fromX = aim.bearing.x;
    plan.fromY = aim.bearing.y;
    plan.met = describeAim(s, aim);
    plan.pointer = ctx().pointerState();
    plan.pointer.setModifiers(0);
    point(plan, &aim.bearing, true);
    return std::nullopt;
  }

  std::string describeAim(Session &s, const runtime::PointerAim &aim) {
    const auto named = [&](const X3DNode *node) {
      Obj o;
      o.str("h", handleOf(s, node)).str("type", node->nodeTypeName());
      if (!node->getDEF().empty()) o.str("def", node->getDEF());
      return o;
    };
    const auto known = [&](const X3DNode *node) { return node && ctx().idOf(node) && visible(s, node); };
    Obj o;
    o.raw("at", Arr().raw(number(aim.bearing.x)).raw(number(aim.bearing.y)).done()).flag("hit", aim.pick.hit);
    if (!aim.pick.hit) return o.done();
    o.raw("point", Arr().raw(number(aim.pick.point.x)).raw(number(aim.pick.point.y)).raw(number(aim.pick.point.z)).done());
    if (known(aim.pick.node)) o.raw("node", named(aim.pick.node).done());
    Arr sensors;
    for (const X3DNode *sensor : aim.targets.sensors)
      if (known(sensor)) sensors.raw(named(sensor).done());
    o.raw("sensors", sensors.done());
    if (known(aim.targets.anchor)) o.raw("anchor", named(aim.targets.anchor).done());
    return o.done();
  }

  /// The click's pointer for the next tick: at `bearing`, or where it is.
  void point(ClickPlan &plan, const runtime::PointerBearing *bearing, bool down) {
    if (bearing) runtime::setPointer(plan.pointer, *bearing);
    plan.pointer.setButtonDown(down);
    ctx().borrowPointer(plan.pointer);
  }

  /// One step after the press: along the drag, then the release.
  void moveOn(ClickPlan &plan) {
    constexpr int kDragSteps = 10;
    const int steps = plan.to ? kDragSteps : 0;
    if (++plan.step > steps) {
      point(plan, nullptr, false);
      plan.released = true;
      return;
    }
    const float t = static_cast<float>(plan.step) / static_cast<float>(steps);
    const auto bearing = runtime::pointerAt(rt, plan.camera, plan.fromX + (plan.to->first - plan.fromX) * t,
                                      plan.fromY + (plan.to->second - plan.fromY) * t, plan.width, plan.height);
    point(plan, &bearing, true);
  }

  /// The world ends, or its host stopped a tick, while the button is down.
  void letGo(Session *owner, const Fail &why) {
    if (!clicking) return;
    ctx().borrowPointer({});
    if (owner && !owner->ended) sendFailed(*owner, *clicking, why, true);
    clicking.reset();
  }

  // --- update.structure ------------------------------------------------------------

  static const Session::Removed *removedBy(const Session &s, const X3DNode *node) {
    const auto it = std::ranges::find(s.removed, node, [](const auto &entry) { return entry.node.get(); });
    return it == s.removed.end() ? nullptr : &*it;
  }

  /// A node that an edit names, noted in the plan so that it is looked at again
  /// at the tick. `removed`: one that this session removed will do too.
  NodeRef editedNode(Session &s, EditPlan &plan, const JsonValue *at, const char *what, bool removed = false) {
    const Address a = parse(at, false, what, true);
    if (a.hasField) throw invalidParams(std::string(what) + " must name a node, not a field");
    if (what == std::string_view("into") && a.path.contexts.empty() && lettersApart(a.path.name, "scene") == 0 &&
        !rt.findByPath(a.path))
      throw notFound("no node at " + std::string(at->str()) + "; leave into out to add to the scene's root nodes");
    return editedNode(s, plan, a, at->str(), removed);
  }

  NodeRef editedNode(Session &s, EditPlan &plan, const Address &a, std::string_view text, bool removed) {
    if (removed && a.inner.empty())
      for (const auto &entry : s.removed)
        if (entry.handle == a.handle) {
          plan.expected.push_back({entry.node, plan.edits.size(), true});
          return entry.node;
        }
    const auto target = resolveNode(s, a, text, &plan);
    if (!target.id) return plan.find(a.handle, a.inner);
    auto node = ctx().sceneNodeRef(target.node);
    if (!node) throw notFound("no node of the scene at " + std::string(text));
    checkEditable(rt, node);
    plan.expected.push_back({node, plan.edits.size(), removed});
    return node;
  }

  /// `node#field` of a ROUTE edit.
  std::pair<NodeRef, std::string> routeEnd(Session &s, EditPlan &plan, const JsonValue &edit, const char *what) {
    const JsonValue *at = member(edit, what);
    const Address a = parse(at, true, what, true);
    return {editedNode(s, plan, a, at->str(), false), a.field};
  }

  void admitEdit(Session &s, EditPlan &plan, const JsonValue &edit, std::size_t &textBytes) {
    using Kind = runtime::SceneEdit::Kind;
    if (!edit.isObject()) throw invalidParams("an edit is an object");
    const std::string kind = stringMember(edit, "edit", true);
    static const std::map<std::string, std::set<std::string_view>> members{
        {"insert", {"edit", "text", "node", "into", "field", "before", "as"}},
        {"move", {"edit", "node", "from", "into", "field", "before"}},
        {"remove", {"edit", "node", "from", "all"}},
        {"addRoute", {"edit", "from", "to"}},
        {"removeRoute", {"edit", "from", "to"}}};
    const auto known = members.find(kind);
    if (known == members.end())
      throw invalidParams("unknown edit '" + kind + "'; there are insert, move, remove, addRoute and removeRoute");
    for (const auto &[k, v] : edit.object())
      if (!known->second.count(k)) throw invalidParams("unknown member '" + std::string(k) + "' in " + kind);

    EditPlan::Edit out{};
    runtime::SceneEdit step;
    if (kind == "addRoute" || kind == "removeRoute") {
      step.kind = kind == "addRoute" ? Kind::AddRoute : Kind::RemoveRoute;
      std::tie(step.node, step.field) = routeEnd(s, plan, edit, "from");
      std::tie(step.to, step.toField) = routeEnd(s, plan, edit, "to");
    } else {
      const JsonValue *text = member(edit, "text");
      const std::string as = stringMember(edit, "as", false);
      if (kind == "insert") {
        step.kind = Kind::Insert;
        if (!text == !member(edit, "node")) throw invalidParams("insert needs text or node, and not both");
        if (member(edit, "as")) {
          if (!text) throw invalidParams("as names the node that text makes");
          if (!isHandle(as) || serverHandle(as))
            throw invalidParams("as must be 1 to 64 letters, digits, _ or -, and not look like a handle (n-4)");
          if (plan.named.count(as)) throw invalidParams("two inserts have as: \"" + as + "\"");
        }
      } else {
        step.kind = kind == "move" ? Kind::Move : boolMember(edit, "all").value_or(false) ? Kind::RemoveAll : Kind::Remove;
      }
      if (!text) step.node = editedNode(s, plan, member(edit, "node"), "node", kind == "insert");
      if (const JsonValue *from = member(edit, "from")) {
        if (step.kind == Kind::RemoveAll) throw invalidParams("remove takes from or all, not both");
        if (!from->isObject()) throw invalidParams("from must be an object {into, field, index}");
        for (const auto &[k, v] : from->object())
          if (k != "into" && k != "field" && k != "index")
            throw invalidParams("unknown member '" + std::string(k) + "' in from");
        runtime::SceneEdit::From place;
        if (member(*from, "into")) place.parent = editedNode(s, plan, member(*from, "into"), "from.into");
        place.field = stringMember(*from, "field", false);
        place.index = indexMember(*from, "index");
        step.from = std::move(place);
      }
      if (kind != "remove") {
        if (member(edit, "into")) step.into = editedNode(s, plan, member(edit, "into"), "into");
        if (member(edit, "before")) step.before = editedNode(s, plan, member(edit, "before"), "before");
        step.field = stringMember(edit, "field", false);
      }
      if (text) {
        if (!text->isString()) throw invalidParams("text must be a string");
        textBytes += text->str().size();
        if (textBytes > options.limits.maxEditTextBytes)
          throw resourceLimit("maxEditTextBytes", "more than " + std::to_string(options.limits.maxEditTextBytes) + " bytes of text");
        out.made = createNodes(rt, std::string(text->str()), options.limits.maxEditNodes - plan.made.size(), s.role,
                               options.policy);
        if (!as.empty() && out.made.roots.size() != 1)
          throw invalidParams("as names one node; the text has " + std::to_string(out.made.roots.size()) + " root nodes");
        content.add(out.made);
        for (const auto &node : out.made.all) plan.made.insert(node.get());
        if (!as.empty()) plan.named.emplace(as, plan.edits.size());
        out.text = true;
      }
    }
    out.kind = step.kind;
    out.first = plan.steps.size();
    out.count = out.text ? out.made.roots.size() : 1;
    for (std::size_t i = 0; i < out.count; ++i) {
      if (out.text) step.node = out.made.roots[i];
      plan.steps.push_back(step);
      plan.editOf.push_back(plan.edits.size());
    }
    plan.edits.push_back(std::move(out));
  }

  std::string structure(Session &s, const JsonValue &p, std::size_t bytes, const std::string &rpcId, bool isRequest) {
    if (!isRequest) throw invalidParams("update.structure must be a request");
    if (!options.policy.structure)
      throw denied("this server does not take update.structure; its policy has no \"structure\" member");
    if (s.role < *options.policy.structure)
      throw denied("update.structure needs the " + std::string(roleName(*options.policy.structure)) + " role");
    need(s, "update.structure");
    for (const auto &[k, v] : p.object())
      if (k != "edits" && k != "ops") throw invalidParams("unknown member '" + std::string(k) + "' in update.structure");
    const JsonValue *edits = member(p, "edits"), *ops = member(p, "ops");
    if (!edits || !edits->isArray() || edits->array().empty()) throw invalidParams("edits must be a non-empty array");
    if (ops && !ops->isArray()) throw invalidParams("ops must be an array");
    if (edits->array().size() > options.limits.maxEdits)
      throw resourceLimit("maxEdits", "more than " + std::to_string(options.limits.maxEdits) + " edits");
    checkQueue(s, bytes);
    Submission sub;
    sub.session = s.id;
    sub.role = s.role;
    sub.bytes = bytes;
    sub.edits = std::make_unique<EditPlan>();
    auto &plan = *sub.edits;
    std::size_t textBytes = 0;
    for (std::size_t i = 0; i < edits->array().size(); ++i) {
      try {
        admitEdit(s, plan, edits->array()[i], textBytes);
      } catch (Fail &f) {
        throw f.with("list", quote("edits")).with("op", number(i));
      }
    }
    checkRouteEdits(rt, plan, s.role);
    // What still waits may change the scene first, so then only the tick can tell.
    if (queue.empty()) runEdits(rt, plan, s.role, options.limits, content, false, nullptr);
    if (ops && !ops->array().empty()) {
      try {
        admitOps(s, sub, *ops);
      } catch (Fail &f) {
        throw f.with("list", quote("ops"));
      }
    }
    accept(s, std::move(sub), rpcId);
    return {};
  }

  /// DEF names that belong to the policy: no node a client makes may take one.
  bool policyName(const std::string &name) const {
    return std::ranges::any_of(rules, [&](const NodeRule &r) {
      return !r.rule->at.empty() && (r.path.contexts.empty() ? r.path.name : r.path.contexts.front()) == name;
    });
  }

  /// Make the edits of `plan` as one change of the scene, just before its tick.
  /// Throws Fail when they no longer fit it; nothing has changed then. Returns
  /// the status's `edits`.
  std::string applyEdits(Session &s, const EditPlan &plan) {
    using Kind = runtime::SceneEdit::Kind;
    const auto inScene = [&](const NodeRef &node) { return ctx().sceneNodes().contains(node.get()); };
    for (const auto &[node, edit, placed] : plan.expected) {
      try {
        if (inScene(node)) checkEditable(rt, node);
        else if (!placed || !removedBy(s, node.get()))
          throw placementChanged("node_left", "the " + std::string(node->nodeTypeName()) + " has left the scene");
      } catch (Fail &f) {
        throw f.with("list", quote("edits")).with("op", number(edit));
      }
    }
    checkRouteEdits(rt, plan, s.role);
    std::map<const X3DNode *, std::string> handles; // of nodes that may be about to leave
    for (const auto &step : plan.steps)
      if ((step.kind == Kind::Remove || step.kind == Kind::RemoveAll) && inScene(step.node))
        handles.emplace(step.node.get(), handleFor(s, ctx().idOf(step.node.get())));
    std::vector<runtime::NodeSlot> slots;
    content.place(runEdits(rt, plan, s.role, options.limits, content, true, &slots));

    Arr out;
    std::size_t named = 0;
    for (const auto &edit : plan.edits) {
      const auto &step = plan.steps[edit.first];
      Obj o;
      switch (edit.kind) {
      case Kind::AddRoute: content.addRoute(step.node, step.to); break;
      case Kind::RemoveRoute: break;
      case Kind::Remove:
      case Kind::RemoveAll:
        if (const auto known = handles.find(step.node.get()); known != handles.end() && !inScene(step.node) && !removedBy(s, step.node.get())) {
          keepRemoved(s, known->second, step.node);
          o.raw("removed", Obj().str("h", known->second).str("type", step.node->nodeTypeName()).done());
        }
        break;
      case Kind::Insert:
      case Kind::Move:
        if (edit.text) {
          Arr nodes;
          for (const auto &root : edit.made.roots)
            if (inScene(root)) nodes.raw(Obj().str("h", handleFor(s, ctx().idOf(root.get()))).str("type", root->nodeTypeName()).done());
          o.raw("nodes", nodes.done());
        } else if (edit.kind == Kind::Insert) {
          putBack(s, step.node);
        }
        if (const auto &slot = slots[edit.first]; slot.parent) {
          if (inScene(slot.parent)) o.str("into", handleFor(s, ctx().idOf(slot.parent.get())));
          o.str("field", slot.field);
        }
        if (edit.text) nameNodes(s, edit.made, o, named);
        break;
      }
      out.raw(o.done());
    }
    return out.done();
  }

  /// Give the scene the DEF names of new text that are free, so that every
  /// client finds the nodes by them.
  void nameNodes(Session &s, const NewNodes &made, Obj &o, std::size_t &named) {
    Obj names;
    Arr local;
    bool more = false;
    for (const auto &[def, node] : made.names) {
      if (!ctx().sceneNodes().contains(node.get())) continue;
      const bool free = !rt.scene().defs.contains(def) && !policyName(def) &&
                        runtime::scene_names::updateNamed(rt.scene(), def, node) == runtime::scene_names::Status::Ok;
      if (++named > kNewNames) {
        more = true;
        continue;
      }
      names.str(def, handleFor(s, ctx().idOf(node.get())));
      if (!free) local.str(def);
    }
    if (!made.names.empty()) o.raw("names", names.done());
    if (!local.empty()) o.raw("local", local.done());
    if (more) o.flag("more", true);
  }

  /// `node` has left the scene: free its DEF names and those below it, and keep
  /// it for a while.
  void keepRemoved(Session &s, const std::string &handle, const NodeRef &node) {
    Session::Removed entry{handle, node, {}};
    const auto below = subtreeOf(rt, *node);
    for (const auto &[name, held] : rt.scene().defs)
      if (held && below.contains(held.get()) && !ctx().sceneNodes().contains(held.get())) entry.names.emplace_back(name, held);
    std::erase_if(entry.names, [&](const auto &name) {
      return runtime::scene_names::removeNamed(rt.scene(), name.first) != runtime::scene_names::Status::Ok;
    });
    s.removed.push_back(std::move(entry));
    if (s.removed.size() > kRemovedNodes) s.removed.pop_front();
  }

  /// `node` is in the scene again: its handle and names come back with it.
  void putBack(Session &s, const NodeRef &node) {
    const auto it = std::ranges::find(s.removed, node, &Session::Removed::node);
    if (it == s.removed.end() || !ctx().sceneNodes().contains(node.get())) return;
    const NodeId id = ctx().idOf(node.get());
    s.handles[it->handle] = id;
    s.handleOf[key(id)] = it->handle;
    for (const auto &[name, held] : it->names)
      if (!rt.scene().defs.contains(name) && ctx().sceneNodes().contains(held.get()))
        (void)runtime::scene_names::updateNamed(rt.scene(), name, held);
    s.removed.erase(it);
  }


  // --- events.* ------------------------------------------------------------------

  std::string subscribe(Session &s, const JsonValue &p) {
    need(s, "events.subscribe");
    if (faulted) throw err(code::Faulted, "faulted", "the world faulted; it needs a reload");
    if (boolMember(p, "structure").value_or(false)) return subscribeStructure(s, p);
    const JsonValue *select = member(p, "select");
    if (!select || !select->isArray() || select->array().empty())
      throw invalidParams("select must be a non-empty array");
    const std::string policy = stringMember(p, "policy", false);
    if (!policy.empty() && policy != "latest" && policy != "every")
      throw invalidParams("policy is latest or every");
    const bool initial = boolMember(p, "initial").value_or(false);
    if (s.selected + select->array().size() > options.limits.maxSelectedFields)
      throw resourceLimit("maxSelectedFields", "too many subscribed fields in this session");

    auto sub = std::make_unique<Subscription>();
    sub->id = "o-" + std::to_string(s.nextSub++);
    sub->every = policy == "every";
    for (std::size_t i = 0; i < select->array().size(); ++i) {
      try {
        const JsonValue &e = select->at(i);
        if (!e.isObject()) throw invalidParams("a selection is {\"at\": address}");
        const JsonValue *at = e.member("at");
        const Address a = parse(at, true);
        const auto t = resolveNode(s, a, at->str());
        const auto f = resolveField(s, t.node, a.field);
        if ((f.info.access != AccessType::InputOutput && f.info.access != AccessType::OutputOnly) ||
            !f.info.isReadable())
          throw accessError(f.name + " is " + accessName(f.info.access) +
                            "; subscriptions take inputOutput and outputOnly fields");
        Selection sel;
        sel.at = at->str();
        sel.node = t.node;
        sel.id = t.id;
        sel.handle = handleFor(s, t.id);
        sel.field = f.name;
        sel.info = f.info;
        sub->selections.push_back(std::move(sel));
      } catch (Fail &f) {
        f.with("select", number(i));
        throw;
      }
    }
    // Register only once every selection resolved, so a failure leaves nothing.
    const std::uint64_t sid = s.id;
    const std::string subId = sub->id;
    for (std::size_t i = 0; i < sub->selections.size(); ++i) {
      Selection &sel = sub->selections[i];
      try {
        sel.listener = ctx().observe(sel.node, sel.field,
                                     [this, sid, subId, i](const runtime::X3DExecutionContext::FieldEvent &ev) {
                                       onWrite(sid, subId, i, ev);
                                     });
      } catch (const std::exception &e) {
        for (std::size_t k = 0; k < i; ++k) ctx().removeListener(sub->selections[k].listener);
        throw accessError(e.what()).with("select", number(i));
      }
    }
    s.selected += sub->selections.size();
    Arr initialJson;
    if (initial) {
      ValueTexts cache;
      EncodeBudget budget{readBudget()}; // the reply stays within one message, as scene.read's does
      for (const auto &sel : sub->selections) {
        const std::string head = "{" + quote("at") + ":" + quote(sel.at) + "," + quote("h") + ":" +
                                 quote(sel.handle) + ",";
        std::string one = readOne(s, cache, budget, sel.node, sel.info); // {"value":...} or {"error":...}
        if (!budget.take(head.size() + one.size())) {
          one = Obj().raw("error", tooLargeToRead(budget).json()).done();
          budget.used += head.size() + one.size();
        }
        initialJson.raw(head + one.substr(1));
      }
    }
    Obj result;
    result.str("subscription", sub->id).str("world", world).num("tick", ctx().tickGeneration());
    if (initial) result.raw("initial", initialJson.done());
    s.subs.emplace(sub->id, std::move(sub));
    return result.done();
  }

  std::string subscribeStructure(Session &s, const JsonValue &p) {
    needEditor(s, "events.structure");
    for (const char *other : {"select", "policy", "initial"})
      if (member(p, other)) throw invalidParams(std::string("a structure subscription takes no ") + other);
    if (s.selected + 1 > options.limits.maxSelectedFields)
      throw resourceLimit("maxSelectedFields", "too many subscribed fields in this session");
    auto sub = std::make_unique<Subscription>();
    sub->id = "o-" + std::to_string(s.nextSub++);
    sub->structure = true;
    sub->seenScene = ctx().sceneTopologyRevision();
    sub->seenRoutes = ctx().graph().edits();
    ++s.selected;
    const std::string result =
        Obj().str("subscription", sub->id).str("world", world).num("tick", ctx().tickGeneration()).done();
    s.subs.emplace(sub->id, std::move(sub));
    return result;
  }

  std::string unsubscribe(Session &s, const JsonValue &p) {
    const std::string id = stringMember(p, "subscription", true);
    auto it = s.subs.find(id);
    if (it == s.subs.end()) throw notFound("no subscription " + id);
    for (auto &sel : it->second->selections)
      if (sel.live) {
        ctx().removeListener(sel.listener);
        --s.selected;
      }
    if (it->second->structure) --s.selected;
    s.captured.erase(std::remove_if(s.captured.begin(), s.captured.end(),
                                    [&](const auto &c) { return c.first == id; }),
                     s.captured.end());
    s.subs.erase(it);
    return "{}";
  }

  /// One entry of a frame's `changes`.
  static std::string change(const Subscription &sub, const Selection &sel, const Encoded &e) {
    Obj o;
    o.str("sub", sub.id).str("h", sel.handle).str("field", sel.field);
    switch (e.kind) {
    case Encoded::NoValue: return o.raw("value", "null").done();
    case Encoded::Hidden: return o.raw("error", hiddenValue()).done();
    case Encoded::TooLarge:
      return o.raw("error",
                   resourceLimit("softOutgoingBytes", "the value does not fit in a frame; read it").json())
          .done();
    case Encoded::Text: break;
    }
    return o.raw("value", e.text).done();
  }

  /// The bytes of changes one frame may carry: within the soft cap on its own.
  std::size_t frameBudget() const {
    return options.limits.softOutgoingBytes - std::min<std::size_t>(options.limits.softOutgoingBytes, 256);
  }

  /// Whether the peer still has not made room for the frame it was last too
  /// slow for. Until it does, building another one is wasted work.
  bool stalled(const Session &s) const {
    if (!s.waitingFrame) return false;
    const std::size_t queued = s.channel->outgoingBytes();
    return queued > 0 && queued + s.waitingFrame > options.limits.softOutgoingBytes;
  }

  void onWrite(std::uint64_t sid, const std::string &subId, std::size_t i,
               const runtime::X3DExecutionContext::FieldEvent &ev) {
    auto sit = sessions.find(sid);
    if (sit == sessions.end() || sit->second->ended) return;
    Session &s = *sit->second;
    auto it = s.subs.find(subId);
    if (it == s.subs.end() || i >= it->second->selections.size()) return;
    Subscription &sub = *it->second;
    Selection &sel = sub.selections[i];
    if (!sel.live) return;
    if (!sub.every) {
      sel.dirty = true;
      return;
    }
    // every: the stored value as delivered, in delivery order. Once one change
    // does not fit in the next frame, the rest of the tick's drop too.
    if (!s.captureFull && stalled(s)) s.captureFull = true;
    if (!s.captureFull) {
      auto v = ev.fieldValue();
      if (!v) v = runtime::readFieldValue(*sel.node, sel.info);
      const std::size_t room = frameBudget() - std::min(frameBudget(), s.capturedBytes);
      const Encoded e = v ? encodeFor(s, *v, room) : Encoded{Encoded::NoValue, {}};
      std::string c = e.kind == Encoded::TooLarge ? std::string() : change(sub, sel, e);
      if (!c.empty() && c.size() + 1 <= room) {
        s.capturedBytes += c.size() + 1;
        s.captured.emplace_back(sub.id, std::move(c));
        return;
      }
      s.captureFull = true;
    }
    s.captureLost.insert(sub.id);
  }

  static std::string lost(const Subscription &sub, const Selection &sel, const char *reason) {
    return notification("events.lost", Obj()
                                           .str("sub", sub.id)
                                           .str("at", sel.at)
                                           .str("h", sel.handle)
                                           .str("reason", reason)
                                           .done());
  }

  /// Send `messages` in order; collected first because a send that fails ends
  /// the session and clears the state being walked.
  void sendAll(Session &s, std::vector<std::string> &messages) {
    for (auto &m : messages) send(s, std::move(m));
    messages.clear();
  }

  void onDetach(const X3DNode *node) {
    std::vector<std::string> out;
    for (auto &[sid, sp] : sessions) {
      Session &s = *sp;
      if (s.ended) continue;
      for (auto &[id, sub] : s.subs)
        for (auto &sel : sub->selections) {
          if (!sel.live || sel.node != node) continue;
          sel.live = false; // detach removes the observer itself
          --s.selected;
          out.push_back(lost(*sub, sel, "deleted"));
        }
      sendAll(s, out);
    }
  }

  /// What changed since a revision, looked up once for all sessions.
  using StructureChanges = std::map<std::uint64_t, std::optional<std::vector<const X3DNode *>>>;

  /// One events.structure per structure subscription with something to say. It
  /// names parents to read again and holds no list itself, so a message that a
  /// slow peer has no room for is not lost: the next one covers both.
  void sendStructure(Session &s, StructureChanges &changes) {
    const auto scene = ctx().sceneTopologyRevision(), edits = ctx().graph().edits();
    std::vector<std::string> out;
    std::size_t queued = s.channel->outgoingBytes();
    for (auto &[id, sub] : s.subs) {
      if (!sub->structure || (sub->seenScene == scene && sub->seenRoutes == edits)) continue;
      Obj o;
      o.str("sub", id).str("world", world).num("tick", ctx().tickGeneration());
      bool relevant = sub->seenRoutes != edits;
      if (sub->seenScene != scene) {
        const auto [found, isNew] = changes.try_emplace(sub->seenScene);
        if (isNew) found->second = rt.authored().changedSince(sub->seenScene);
        const auto &nodes = found->second;
        Arr parents;
        bool roots = false;
        std::size_t named = 0;
        if (nodes)
          for (const X3DNode *node : *nodes) {
            if (!node) roots = true;
            else if (const auto known = s.handleOf.find(key(ctx().idOf(node)));
                     known != s.handleOf.end() && ++named <= kNamedParents)
              parents.str(known->second);
          }
        if (!nodes || named > kNamedParents) {
          relevant = true;
          o.flag("resync", true);
        } else {
          relevant = relevant || roots || named;
          if (named) o.raw("parents", parents.done());
          if (roots) o.flag("roots", true);
          if (sub->seenRoutes != edits) o.flag("routes", true);
        }
      } else {
        o.flag("routes", true);
      }
      if (relevant) {
        std::string message = notification("events.structure", o.done());
        if (queued && queued + message.size() > options.limits.softOutgoingBytes) continue;
        queued += message.size();
        out.push_back(std::move(message));
      }
      sub->seenScene = scene;
      sub->seenRoutes = edits;
    }
    sendAll(s, out);
  }

  /// After a tick: what changed in the structure, then one frame per session
  /// with changes, overflow notices first.
  void sendFrames() {
    StructureChanges structure;
    const auto tick = ctx().tickGeneration();
    const double time = ctx().now();
    ValueTexts cache; // shared: many sessions often watch the same fields
    for (auto &[sid, sp] : sessions) {
      Session &s = *sp;
      if (s.ended || s.subs.empty()) continue;
      const auto markDropped = [&](const std::string &subId) {
        auto it = s.subs.find(subId);
        if (it == s.subs.end()) return;
        Subscription &sub = *it->second;
        if (!sub.dropped) sub.dropFrom = tick;
        sub.dropped = true;
        sub.dropTo = tick;
      };
      for (const auto &subId : s.captureLost) markDropped(subId);
      if (stalled(s)) { // `latest` selections stay dirty
        for (const auto &captured : s.captured) markDropped(captured.first);
        s.clearCaptured();
        continue;
      }
      s.waitingFrame = 0;
      sendStructure(s, structure);
      if (s.ended) continue;
      // A frame never exceeds the soft cap on its own, so one that waits for
      // the queue to drain is always sent once it has: past the budget,
      // `every` changes drop with events.overflow (onWrite) and `latest` values
      // are replaced by a resource_limit error (the client reads them instead).
      EncodeBudget budget{frameBudget()};
      Arr changes;
      std::set<std::string> everyInFrame;
      for (auto &[subId, c] : s.captured) {
        budget.used += c.size() + 1;
        changes.raw(c);
        everyInFrame.insert(subId);
      }
      std::vector<Selection *> latest;
      for (auto &[id, sub] : s.subs) {
        if (sub->every) continue;
        for (auto &sel : sub->selections)
          if (sel.live && sel.dirty) {
            Encoded e = encodeField(s, cache, budget, sel.node, sel.info);
            std::string c = change(*sub, sel, e);
            if (e.kind == Encoded::TooLarge) {
              budget.used += c.size() + 1;
            } else if (!budget.take(c.size() + 1)) {
              c = change(*sub, sel, {Encoded::TooLarge, {}});
              budget.used += c.size() + 1;
            }
            changes.raw(c);
            sel.dirty = false;
            latest.push_back(&sel);
          }
      }
      s.clearCaptured();
      if (changes.empty()) {
        sendOverflow(s, 0);
        continue;
      }
      std::string frame = notification(
          "events.frame",
          Obj().str("world", world).num("tick", tick).num("time", time).raw("changes", changes.done()).done());
      if (s.channel->outgoingBytes() > 0 &&
          s.channel->outgoingBytes() + frame.size() > options.limits.softOutgoingBytes) {
        // Over the soft cap: latest selections coalesce into the next frame,
        // every subscriptions record the dropped range.
        for (Selection *sel : latest) sel->dirty = true;
        for (const auto &subId : everyInFrame) markDropped(subId);
        s.waitingFrame = frame.size();
        continue;
      }
      sendOverflow(s, frame.size());
      if (!s.ended) send(s, std::move(frame));
    }
  }

  void sendOverflow(Session &s, std::size_t reserve) {
    if (s.channel->outgoingBytes() + reserve > options.limits.softOutgoingBytes) return;
    std::vector<std::string> out;
    for (auto &[id, sub] : s.subs) {
      if (!sub->dropped) continue;
      out.push_back(notification("events.overflow", Obj()
                                                        .str("sub", sub->id)
                                                        .num("fromTick", sub->dropFrom)
                                                        .num("toTick", sub->dropTo)
                                                        .done()));
      sub->dropped = false;
    }
    sendAll(s, out);
  }

  /// The world faulted: every selection ends and queued work is cancelled.
  void fault() {
    faulted = true;
    std::deque<Submission> cancelled;
    cancelled.swap(queue);
    for (auto &sub : cancelled) {
      auto it = sessions.find(sub.session);
      if (it == sessions.end() || it->second->ended) continue;
      audit("cancelled submission=" + sub.id + " " + who(*it->second) + " reason=\"the world faulted\"");
      it->second->queued = 0;
      it->second->queuedBytes = 0;
      send(*it->second, cancelledStatus(sub, "the world faulted"));
    }
    std::vector<std::string> out;
    for (auto &[sid, sp] : sessions) {
      Session &s = *sp;
      if (s.ended) continue;
      for (auto &[id, sub] : s.subs) {
        if (sub->structure) out.push_back(notification("events.lost", Obj().str("sub", id).str("reason", "faulted").done()));
        for (auto &sel : sub->selections)
          if (sel.live) out.push_back(lost(*sub, sel, "faulted"));
      }
      dropSubscriptions(s);
      sendAll(s, out);
    }
  }

  // --- the tick --------------------------------------------------------------------

  void tick(double now, runtime::X3DExecutionContext::TickTimings *timings) {
    service();
    std::optional<Submission> sub;
    Session *owner = nullptr;
    if (clicking) {
      moveOn(*clicking->click);
    } else if (!faulted && !queue.empty() && !(queue.front().click && ctx().pointerReturning())) {
      sub = std::move(queue.front());
      queue.pop_front();
      auto it = sessions.find(sub->session);
      owner = it == sessions.end() ? nullptr : it->second.get();
      if (owner) {
        --owner->queued;
        owner->queuedBytes -= sub->bytes;
      }
    }
    const auto before = ctx().tickGeneration();
    std::string status;
    if (sub && owner) {
      const auto at = before + 1;
      send(*owner, notification("update.status", Obj()
                                                     .str("submission", sub->id)
                                                     .str("state", "submitted")
                                                     .num("tick", at)
                                                     .done()));
      if (options.audit)
        audit("submitted submission=" + sub->id + " " + who(*owner) + " tick=" + std::to_string(at));
    }
    std::optional<Fail> early;
    std::string edited; // the outcome of the edits, once they are made
    std::vector<runtime::X3DExecutionContext::RetainedInput> ingress;
    if (sub && sub->click && owner) {
      if (!(early = press(*owner, *sub->click))) {
        sub->click->pressTick = before + 1;
        clicking = std::exchange(sub, std::nullopt);
      }
    } else if (sub) {
      early = preflight(*sub);
      if (early && sub->edits) early->with("list", quote("ops"));
      if (!early)
        for (const auto &t : sub->targets)
          ingress.push_back({runtime::FieldAddress{t.node, t.field}, t.candidate.toAny()});
    }
    std::vector<runtime::X3DExecutionContext::IngressOutcome> outcomes;
    bool threw = false, threwBefore = false;
    std::string why;
    std::exception_ptr error;
    try {
      if (sub && sub->edits && !early && owner) {
        try {
          edited = applyEdits(*owner, *sub->edits);
        } catch (Fail &f) {
          early = std::move(f);
          ingress.clear();
        }
      }
      if (sub && !early)
        for (const auto &event : sub->sends)
          if (ctx().postEvent(event.node, event.field, event.value) != runtime::FieldWriteResult::Ok)
            sub->outcomes[event.op] = "filtered";
      rt.tick(now, timings, ingress, &outcomes);
    } catch (const OperationCancelled &) {
      // A host cancellation at runtime entry is recoverable. Do not retry
      // it as invalid ingress or fault the world.
      if (clicking) letGo(clickOwner(), err(code::Cancelled, "cancelled", "host cancelled the tick during the click"));
      if (sub && owner) {
        if (edited.empty()) send(*owner, cancelledStatus(*sub, "host cancelled the tick"));
        else sendFailed(*owner, *sub, err(code::Cancelled, "cancelled", "host cancelled the tick after the edits"), true);
      }
      throw;
    } catch (const std::exception &e) {
      threw = true;
      why = e.what();
      error = std::current_exception();
    } catch (...) {
      threw = true;
      why = "unknown exception";
      error = std::current_exception();
    }
    const bool editFailed = sub && sub->edits && !early && edited.empty();
    if (threw && ctx().tickGeneration() == before && sub && !early && !editFailed && !outOfMemory(error)) {
      // The batch failed its check before the tick advanced: nothing was
      // written. Run the tick without it so the slot is still used.
      early = err(code::InvalidValue, "invalid_value", why);
      threwBefore = true;
      threw = false;
      try {
        rt.tick(now, timings, {}, nullptr);
      } catch (const OperationCancelled &) {
        if (owner) send(*owner, cancelledStatus(*sub, "host cancelled the tick"));
        throw;
      } catch (const std::exception &e) {
        threw = true;
        why = e.what();
        error = std::current_exception();
      }
    }
    ticked = true;
    lastTick = Clock::now();
    const auto tickNo = ctx().tickGeneration();
    const double time = ctx().now();
    if (threw) {
      const std::string id = clicking ? clicking->id : sub ? sub->id : "";
      letGo(clickOwner(), err(code::Faulted, "faulted", why));
      if (sub && owner) {
        sendFailed(*owner, *sub, err(code::Faulted, "faulted", why), true);
      }
      audit("faulted tick=" + std::to_string(tickNo) + " reason=" + quote(why));
      faultReason = (id.empty() ? std::string() : "submission " + id + " ") + "at tick " +
                    std::to_string(tickNo) + ": " + why;
      fault();
      removeEnded();
      // A fault the host's own systems raised, with no submission in the
      // tick, is the host's error, and so is running out of memory: either
      // propagates after the sessions hear of it.
      if (id.empty() || outOfMemory(error)) std::rethrow_exception(error);
      return;
    }
    sendFrames();
    if (clicking && clicking->click->released) finishClick(tickNo, time);
    if (sub && owner && !owner->ended) {
      if (early) {
        sendFailed(*owner, *sub, *early, !edited.empty() || (threwBefore && !sub->sends.empty()));
      } else {
        std::vector<const char *> perOp = sub->outcomes;
        for (std::size_t ti = 0; ti < sub->targets.size() && ti < outcomes.size(); ++ti)
          if (outcomes[ti] == runtime::X3DExecutionContext::IngressOutcome::Filtered)
            for (std::size_t k : sub->targets[ti].ops)
              if (std::string_view(perOp[k]) == "applied") perOp[k] = "filtered";
        Arr ops;
        for (const char *o : perOp) ops.str(o);
        Obj status;
        status.str("submission", sub->id).str("state", "processed").str("world", world).num("tick", tickNo).num("time", time);
        if (sub->edits) status.raw("edits", edited);
        send(*owner, notification("update.status", status.raw("ops", ops.done()).done()));
        if (options.audit) {
          std::string summary;
          for (const char *o : perOp) summary += summary.empty() ? o : std::string(",") + o;
          audit("processed submission=" + sub->id + " " + who(*owner) + " tick=" + std::to_string(tickNo) +
                (sub->edits ? " edits=" + std::to_string(sub->edits->edits.size()) : "") + " ops=" + summary);
        }
      }
    }
    removeEnded();
  }

  Session *clickOwner() {
    const auto it = clicking ? sessions.find(clicking->session) : sessions.end();
    return it == sessions.end() ? nullptr : it->second.get();
  }

  void finishClick(std::uint64_t tickNo, double time) {
    Session *owner = clickOwner();
    const Submission sub = std::move(*clicking);
    clicking.reset();
    ctx().borrowPointer({});
    if (!owner || owner->ended) return;
    send(*owner, notification("update.status", Obj()
                                                   .str("submission", sub.id)
                                                   .str("state", "processed")
                                                   .str("world", world)
                                                   .num("tick", tickNo)
                                                   .num("time", time)
                                                   .num("pressTick", sub.click->pressTick)
                                                   .raw("click", sub.click->met)
                                                   .done()));
    audit("processed submission=" + sub.id + " " + who(*owner) + " tick=" + std::to_string(tickNo) + " click");
  }

  void sendFailed(Session &s, const Submission &sub, const Fail &why, bool effects) {
    const auto tick = ctx().tickGeneration();
    const char *what = effects ? "partialOrUnknown" : "none";
    send(s, notification("update.status", Obj()
                                              .str("submission", sub.id)
                                              .str("state", "failed")
                                              .str("world", world)
                                              .num("tick", tick)
                                              .num("time", ctx().now())
                                              .str("effects", what)
                                              .raw("error", why.json())
                                              .done()));
    audit("failed submission=" + sub.id + " " + who(s) + " tick=" + std::to_string(tick) + " effects=" + what +
          " kind=" + why.kind + (effects ? " reason=" + quote(why.message) : ""));
  }

  static bool outOfMemory(const std::exception_ptr &error) {
    try {
      std::rethrow_exception(error);
    } catch (const std::bad_alloc &) {
      return true;
    } catch (...) {
      return false;
    }
  }

  void waitForWork(Clock::time_point deadline) {
    for (const auto &[id, s] : sessions)
      if (!s->hello && !s->ended) deadline = std::min(deadline, s->opened + options.limits.helloTimeout);
    std::unique_lock lock(wake->mutex);
    wake->cv.wait_until(lock, deadline, [&] { return wake->pending; });
    wake->pending = false;
  }
};

// --- Server ------------------------------------------------------------------------

Server::Server(runtime::RuntimeSession &session, ServerOptions options)
    : impl_(std::make_unique<Impl>(session, std::move(options))) {}

Server::~Server() = default;

std::shared_ptr<Channel> Server::open(ChannelInfo info) {
  std::lock_guard lock(impl_->openMutex);
  if (impl_->count >= impl_->options.limits.maxSessions) {
    // Connections that never log in must not keep out those that do.
    if (impl_->waiting.empty()) return nullptr;
    const auto oldest = impl_->waiting.front();
    impl_->waiting.erase(impl_->waiting.begin());
    oldest->counted_ = false;
    --impl_->count;
    oldest->requestClose(4001, "a newer connection took the slot before session.hello");
  }
  ++impl_->count;
  auto ch = std::shared_ptr<Channel>(new Channel(impl_->nextChannel++, std::move(info), impl_->wake,
                                                 impl_->options.limits.maxInboundBytes));
  if (!ch->info().preauthorized) impl_->waiting.push_back(ch);
  impl_->opening.push_back(ch);
  impl_->wake->notify();
  return ch;
}

void Server::refusedLogin(const std::string &peer) {
  std::lock_guard lock(impl_->openMutex);
  if (impl_->refusedLogins.size() < Impl::kRefusedLogins) impl_->refusedLogins.push_back(peer);
  else ++impl_->refusedLoginsLost;
  impl_->wake->notify();
}

void Server::service() { impl_->service(); }
void Server::tick(double now, runtime::X3DExecutionContext::TickTimings *timings) {
  impl_->tick(now, timings);
}
void Server::waitForWork(std::chrono::steady_clock::time_point deadline) { impl_->waitForWork(deadline); }
bool Server::faulted() const { return impl_->faulted; }
const std::string &Server::faultReason() const { return impl_->faultReason; }
std::size_t Server::sessionCount() const { return impl_->count; }

} // namespace x3d::x3drc
