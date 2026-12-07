// X3DRC transports: WebSocket (RFC 6455, subprotocol x3drc.0, path /x3drc)
// and stdio (one JSON-RPC message per line). Each runs its own IO thread and
// talks to the Server only through Channels, so the host keeps ticking the
// server on its owner thread. POSIX only.
#ifndef X3DRC_TRANSPORT_HPP
#define X3DRC_TRANSPORT_HPP

#include "x3drc/server.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

namespace x3d::x3drc {

struct WebSocketOptions {
  /// Interface to bind. Anything but a loopback address needs allowRemote.
  std::string host = "127.0.0.1";
  std::uint16_t port = 8765; ///< 0 picks a free port; see WebSocketListener::port()
  std::string path = "/x3drc";
  /// Bind a non-loopback interface. Put a TLS-terminating proxy in front:
  /// the listener speaks plain ws:// only.
  bool allowRemote = false;
  std::size_t maxMessageBytes = 1u << 20;
  /// Frames one message may span; past it the connection closes with 1009.
  std::size_t maxMessageFragments = 1024;
  /// Connections still in the HTTP upgrade; a connection accepted past it is
  /// closed at once. Server Limits::maxSessions bounds upgraded ones.
  std::size_t maxPendingHandshakes = 16;
  std::chrono::milliseconds handshakeTimeout{5000};
  /// Once a connection starts closing (a refused upgrade, a protocol error or
  /// the server ending the session), the peer has this long to read what is
  /// queued; then the socket is dropped. The server's session slot is free
  /// as soon as the session ends, so this bounds how long a peer that stops
  /// reading holds a socket and its queued bytes.
  std::chrono::milliseconds closeTimeout{5000};
  /// When set, a plain GET of "/" returns this HTML page (the browser
  /// console), and its own origin (http:// plus an allowed Host) may upgrade.
  std::string consolePage;
};

/// Accepts WebSocket connections and opens a Channel for each. The upgrade is
/// refused unless the path matches, the subprotocol list holds x3drc.0, the
/// Host header names an allowed host (policy.hosts, else the loopback names and
/// the bound host) and any Origin header is in policy.origins (or is the
/// listener's own origin while it serves the console page). An
/// `Authorization: Bearer` token from policy.tokens preauthorizes its role.
class WebSocketListener {
public:
  /// Bind and start the IO thread. Throws std::runtime_error on failure.
  WebSocketListener(Server &server, Policy policy, WebSocketOptions options);
  ~WebSocketListener();
  WebSocketListener(const WebSocketListener &) = delete;
  WebSocketListener &operator=(const WebSocketListener &) = delete;

  std::uint16_t port() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

/// One session over a pair of file descriptors (stdin and stdout by default),
/// with a role fixed at launch.
class StdioTransport {
public:
  StdioTransport(Server &server, Role role, int in = 0, int out = 1,
                 std::size_t maxMessageBytes = 1u << 20);
  ~StdioTransport();
  StdioTransport(const StdioTransport &) = delete;
  StdioTransport &operator=(const StdioTransport &) = delete;

  /// True once the input ended or the server closed the session and every
  /// queued message was written.
  bool finished() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace x3d::x3drc

#endif // X3DRC_TRANSPORT_HPP
