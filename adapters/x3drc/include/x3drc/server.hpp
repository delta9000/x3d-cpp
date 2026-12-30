// X3DRC 0.2 server: a component the host ticks on its owner thread.
//
// The host keeps its clock and calls service() between ticks and tick(now)
// in place of RuntimeSession::tick. Transports (WebSocket, stdio, or a test
// loopback) open a Channel per connection, push received messages into it from
// any thread and drain its outgoing messages. The wire contract is
// docs/wiki/reference/x3drc.md.
#ifndef X3DRC_SERVER_HPP
#define X3DRC_SERVER_HPP

#include "SessionView.hpp"
#include "X3DExecutionContext.hpp"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime {
class RuntimeSession;
}

namespace x3d::x3drc {

enum class Role { Observer, Operator, Editor, Admin };
const char *roleName(Role role);
std::optional<Role> roleFromName(std::string_view name);

/// Fields of the nodes one rule selects, exposed to observers and operators.
struct ExposeRule {
  std::string at;                  ///< a node address (DEF path), or empty
  std::string type;                ///< every node of this type, or empty
  std::vector<std::string> fields; ///< canonical field names; "*" for all
  std::map<std::string, std::pair<double, double>> ranges; ///< per field, each component
  std::map<std::string, std::string> labels;               ///< per field
};

/// Server-side policy: tokens, the exposed surface and the browser checks.
struct Policy {
  std::map<std::string, Role> tokens; ///< token -> role
  Role stdioRole = Role::Operator;    ///< the role of the stdio transport
  std::vector<ExposeRule> expose;
  std::vector<std::string> origins; ///< allowed WebSocket Origin values
  std::vector<std::string> hosts;   ///< allowed Host names (without port; any letter case)
  /// Who may add, move and remove nodes and ROUTEs with update.structure:
  /// Editor (and Admin) or Admin. Empty: nobody.
  std::optional<Role> structure;
  /// The lowest role that gets pictures of the scene, hidden nodes included,
  /// with view.render.
  Role picture = Role::Editor;
  /// The lowest role that presses what a picture shows with pointer.click:
  /// Operator or higher. A press does what the scene's author made it do.
  Role pointer = Role::Editor;
  /// Beginnings of the urls that an editor may have images, movies and sounds
  /// load: "data:", or a url that ends with "/". Admin is not limited.
  std::vector<std::string> urls;

  /// The role of `token`, or nothing for an empty or unknown token. Every
  /// token is compared in full, so the time taken does not reveal how much
  /// of a token a guess got right.
  std::optional<Role> roleOf(std::string_view token) const;

  /// Parse a policy file (JSON); throws std::runtime_error with the reason.
  static Policy parse(const std::string &json);
  static Policy load(const std::string &path);
};

struct Limits {
  std::size_t maxMessageBytes = 1u << 20;
  std::size_t maxQueuedSubmits = 16;
  std::size_t maxQueuedSubmitBytes = 4u << 20;
  std::size_t maxOps = 1024;
  std::size_t maxSelectedFields = 512;
  std::size_t maxSessions = 16;
  std::size_t softOutgoingBytes = 4u << 20;
  std::size_t hardOutgoingBytes = 16u << 20;
  std::size_t preHelloBytes = 64u << 10;
  /// Received messages not yet serviced, per connection; over it the
  /// connection closes with 4008.
  std::size_t maxInboundBytes = 8u << 20;
  std::chrono::milliseconds helloTimeout{5000};
  std::size_t queryPageMax = 500;
  std::size_t maxPictureSide = 1024; ///< pixels; view.render and pointer.click
  // update.structure, per request. A placement is one way to a node from what
  // the request adds, so nodes that are shared count at each place.
  std::size_t maxEdits = 64;
  std::size_t maxEditTextBytes = 256u << 10;
  std::size_t maxEditNodes = 2000; ///< after PROTO expansion
  std::size_t maxEditPlacements = 20000;
  // What all clients together may have added to the scene at a time.
  std::size_t maxClientNodes = 50000;
  std::size_t maxClientBytes = 64u << 20;
  std::size_t maxClientRoutes = 4096;
  std::size_t maxClientPlacements = 100000;
  /// How long one service() goes on handling messages. Each session gets at
  /// least one message handled per call and they take turns after that; what is
  /// left waits for the next call, so a flood from one peer holds up neither
  /// the tick nor the other sessions.
  std::chrono::milliseconds serviceBudget{4};
};

/// What the host drew for view.render.
struct PictureReply {
  std::string png;                   ///< the file; empty when it cannot be encoded
  std::size_t shapes = 0, inView = 0; ///< shapes the scene draws, and those within the view
  double coverage = 0;               ///< share of the pixels that differ from the background
  std::vector<std::string> empty;    ///< why there is nothing but background
  std::vector<std::string> warnings; ///< such as a texture that did not load
};

struct ServerOptions {
  Policy policy;
  Limits limits;
  /// Draws the session as of its last tick, on the owner thread between ticks.
  /// Without it the server offers no view.render.
  std::function<PictureReply(runtime::RuntimeSession &, const runtime::SessionView &, int width, int height)>
      picture;
  std::string serverName = "x3d-cpp";
  std::string serverVersion; ///< the host's version; omitted when empty
  /// One line per admitted submission and outcome; empty to skip.
  std::function<void(const std::string &)> audit;
};

/// How a connection arrived, set by its transport.
struct ChannelInfo {
  enum class Kind { WebSocket, Stdio, Loopback } kind = Kind::Loopback;
  /// A role the transport established before hello: stdio's launch role, or
  /// the token from a WebSocket `Authorization: Bearer` header.
  std::optional<Role> preauthorized;
  std::string peer; ///< for the audit log
};

class Server;

/// Wakes the owner thread blocked in Server::waitForWork.
struct Wakeup {
  std::mutex mutex;
  std::condition_variable cv;
  bool pending = false;
  void notify();
};

/// One connection. Transports call receive()/closedByPeer() and drain with
/// popOutgoing(); all members are thread-safe.
class Channel {
public:
  /// A complete JSON-RPC message from the peer.
  void receive(std::string message);
  /// The peer went away; the session ends at the next service().
  void closedByPeer();
  /// The next outgoing message, if any.
  bool popOutgoing(std::string &message);
  /// Set when the server ends the connection: the transport sends what is
  /// queued, then closes with `code` (WebSocket close codes; 4008 = an
  /// unqueueable control message or a full inbound queue, 4001 = hello
  /// timeout or pre-hello limit).
  bool closeRequested(int &code, std::string &reason) const;
  std::size_t outgoingBytes() const;
  /// Called (on any thread) when outgoing messages or a close are queued.
  void setWake(std::function<void()> wake);
  const ChannelInfo &info() const { return info_; }
  std::uint64_t id() const { return id_; }

private:
  friend class Server;
  Channel(std::uint64_t id, ChannelInfo info, std::shared_ptr<Wakeup> serverWake, std::size_t maxInboundBytes)
      : id_(id), info_(std::move(info)), serverWake_(std::move(serverWake)), maxInBytes_(maxInboundBytes) {}
  enum class Push { Queued, OverSoft, Rejected };
  Push push(std::string message, bool lossy, const Limits &limits);
  void requestClose(int code, std::string reason);
  struct State {
    bool closed = false, overflowed = false, closing = false;
  };
  State state() const;
  bool takeInbound(std::string &message);
  bool hasInbound() const;

  const std::uint64_t id_;
  const ChannelInfo info_;
  std::shared_ptr<Wakeup> serverWake_;
  mutable std::mutex mutex_;
  std::deque<std::string> inbound_, outbound_;
  std::size_t outBytes_ = 0;
  const std::size_t maxInBytes_;
  std::size_t inBytes_ = 0;
  bool inOverflow_ = false; ///< inbound_ went over maxInBytes_; the rest is dropped
  bool peerClosed_ = false;
  bool closing_ = false;
  int closeCode_ = 1000;
  std::string closeReason_;
  std::function<void()> wake_;
  /// Holds one of the server's session slots; guarded by the server's openMutex.
  bool counted_ = true;
};

class Server {
public:
  /// The session must outlive the server; both live on the owner thread.
  /// Throws std::invalid_argument when an expose rule names a node type that
  /// does not exist, a node the scene does not hold (outside an Inline), or a
  /// field (or alias) the selected nodes do not have.
  Server(runtime::RuntimeSession &session, ServerOptions options);
  ~Server();
  Server(const Server &) = delete;
  Server &operator=(const Server &) = delete;

  /// Open a connection. Thread-safe. With maxSessions open, the oldest one that
  /// has neither said hello nor arrived with a role gives up its slot (it closes
  /// with 4001); refused (null) when there is none.
  std::shared_ptr<Channel> open(ChannelInfo info);

  /// Record a login the transport refused before opening a connection, for the
  /// audit log. Thread-safe; written at the next service().
  void refusedLogin(const std::string &peer);

  /// Owner thread: handle ended connections and, for up to
  /// Limits::serviceBudget, received messages.
  void service();
  /// Owner thread: service(), then one tick of the runtime at `now` carrying
  /// the next queued submission, then frames and statuses.
  void tick(double now, runtime::X3DExecutionContext::TickTimings *timings = nullptr);
  /// Owner thread: block until a message arrives or `deadline` passes. Returns
  /// at once while messages from an earlier service() still wait.
  void waitForWork(std::chrono::steady_clock::time_point deadline);

  /// True once a submission failed after it started writing.
  bool faulted() const;
  /// Once faulted: the submission, if one was in the tick, the tick and exception text. Empty before.
  const std::string &faultReason() const;
  std::size_t sessionCount() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace x3d::x3drc

#endif // X3DRC_SERVER_HPP
