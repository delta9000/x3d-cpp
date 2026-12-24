// X3DRC over WebSocket (RFC 6455): one poll() IO thread for the listener and
// every connection. Messages may arrive in several frames; text only.
#include "x3drc/transport.hpp"

#include "json.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <list>
#include <optional>
#include <stdexcept>
#include <thread>

namespace x3d::x3drc {

namespace {

using Clock = std::chrono::steady_clock;

// pipe2, accept4 and SOCK_CLOEXEC are Linux/BSD; macOS sets the flags after
// the call. The IO thread is the only one that opens descriptors here.
[[maybe_unused]] void setFdFlags(int fd, bool nonBlocking) {
  ::fcntl(fd, F_SETFD, ::fcntl(fd, F_GETFD) | FD_CLOEXEC);
  if (nonBlocking) ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
}

int cloexecSocket(int family, int type, int protocol) {
#ifdef SOCK_CLOEXEC
  return ::socket(family, type | SOCK_CLOEXEC, protocol);
#else
  const int fd = ::socket(family, type, protocol);
  if (fd >= 0) setFdFlags(fd, false);
  return fd;
#endif
}

int acceptNonBlocking(int listenFd, sockaddr *addr, socklen_t *len) {
#if defined(__linux__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)
  return ::accept4(listenFd, addr, len, SOCK_CLOEXEC | SOCK_NONBLOCK);
#else
  const int fd = ::accept(listenFd, addr, len);
  if (fd >= 0) setFdFlags(fd, true);
  return fd;
#endif
}

// --- SHA-1 and base64 for Sec-WebSocket-Accept ----------------------------------

std::array<std::uint8_t, 20> sha1(const std::string &message) {
  std::uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  std::string m = message;
  const std::uint64_t bits = std::uint64_t(message.size()) * 8;
  m += static_cast<char>(0x80);
  while (m.size() % 64 != 56) m += '\0';
  for (int i = 7; i >= 0; --i) m += static_cast<char>((bits >> (i * 8)) & 0xFF);
  auto rol = [](std::uint32_t v, int n) { return (v << n) | (v >> (32 - n)); };
  for (std::size_t chunk = 0; chunk < m.size(); chunk += 64) {
    std::uint32_t w[80];
    for (int i = 0; i < 16; ++i)
      w[i] = (std::uint32_t(std::uint8_t(m[chunk + 4 * i])) << 24) |
             (std::uint32_t(std::uint8_t(m[chunk + 4 * i + 1])) << 16) |
             (std::uint32_t(std::uint8_t(m[chunk + 4 * i + 2])) << 8) |
             std::uint32_t(std::uint8_t(m[chunk + 4 * i + 3]));
    for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
      std::uint32_t f, k;
      if (i < 20) f = (b & c) | (~b & d), k = 0x5A827999;
      else if (i < 40) f = b ^ c ^ d, k = 0x6ED9EBA1;
      else if (i < 60) f = (b & c) | (b & d) | (c & d), k = 0x8F1BBCDC;
      else f = b ^ c ^ d, k = 0xCA62C1D6;
      const std::uint32_t t = rol(a, 5) + f + e + k + w[i];
      e = d, d = c, c = rol(b, 30), b = a, a = t;
    }
    h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
  }
  std::array<std::uint8_t, 20> out{};
  for (int i = 0; i < 5; ++i)
    for (int k = 0; k < 4; ++k) out[i * 4 + k] = std::uint8_t(h[i] >> (24 - 8 * k));
  return out;
}

std::string base64(const std::uint8_t *data, std::size_t n) {
  static const char *a = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (std::size_t i = 0; i < n; i += 3) {
    const std::uint32_t v = (std::uint32_t(data[i]) << 16) | (i + 1 < n ? std::uint32_t(data[i + 1]) << 8 : 0) |
                            (i + 2 < n ? std::uint32_t(data[i + 2]) : 0);
    out += a[(v >> 18) & 63];
    out += a[(v >> 12) & 63];
    out += i + 1 < n ? a[(v >> 6) & 63] : '=';
    out += i + 2 < n ? a[v & 63] : '=';
  }
  return out;
}

std::string acceptKey(const std::string &key) {
  const auto digest = sha1(key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
  return base64(digest.data(), digest.size());
}

// --- HTTP upgrade ------------------------------------------------------------------

std::string lower(std::string s) {
  for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

std::string trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return std::string(s);
}

std::vector<std::string> commaList(const std::string &s) {
  std::vector<std::string> out;
  std::size_t start = 0;
  while (start <= s.size()) {
    auto comma = s.find(',', start);
    if (comma == std::string::npos) comma = s.size();
    auto item = trim(std::string_view(s).substr(start, comma - start));
    if (!item.empty()) out.push_back(item);
    start = comma + 1;
  }
  return out;
}

/// The host name of a Host header, lower-cased and without the port ("[::1]:80" -> "::1").
std::string hostName(const std::string &host) {
  if (!host.empty() && host[0] == '[') {
    auto end = host.find(']');
    return lower(end == std::string::npos ? host : host.substr(1, end - 1));
  }
  auto colon = host.find(':');
  return lower(colon == std::string::npos ? host : host.substr(0, colon));
}

bool isLoopback(const std::string &host) {
  if (host == "localhost") return true;
  in_addr v4{};
  if (inet_pton(AF_INET, host.c_str(), &v4) == 1) return (ntohl(v4.s_addr) >> 24) == 127;
  in6_addr v6{};
  if (inet_pton(AF_INET6, host.c_str(), &v6) == 1) return IN6_IS_ADDR_LOOPBACK(&v6);
  return false;
}

std::string httpError(int status, const char *reason, const std::string &body) {
  return "HTTP/1.1 " + std::to_string(status) + " " + reason +
         "\r\nContent-Type: text/plain\r\nConnection: close\r\nContent-Length: " +
         std::to_string(body.size()) + "\r\n\r\n" + body;
}

std::string frame(std::uint8_t opcode, std::string_view payload) {
  std::string out;
  out += static_cast<char>(0x80 | opcode);
  const std::size_t n = payload.size();
  if (n < 126) {
    out += static_cast<char>(n);
  } else if (n < 65536) {
    out += static_cast<char>(126);
    out += static_cast<char>((n >> 8) & 0xFF);
    out += static_cast<char>(n & 0xFF);
  } else {
    out += static_cast<char>(127);
    for (int i = 7; i >= 0; --i) out += static_cast<char>((std::uint64_t(n) >> (8 * i)) & 0xFF);
  }
  out.append(payload);
  return out;
}

std::string closeFrame(int code, const std::string &reason) {
  std::string p;
  p += static_cast<char>((code >> 8) & 0xFF);
  p += static_cast<char>(code & 0xFF);
  p += reason.substr(0, 120);
  return frame(0x8, p);
}

/// Bytes moved from a channel into a connection's write buffer at a time, so
/// the channel's own byte budget sees a slow reader.
constexpr std::size_t kWriteWindow = 256u << 10;

/// The longest HTTP upgrade request, its blank line included.
constexpr std::size_t kMaxRequestBytes = 16384;

/// How long the listener leaves new connections in the backlog after accept()
/// ran out of descriptors or memory.
constexpr auto kAcceptPause = std::chrono::milliseconds(100);

struct Conn {
  int fd = -1;
  enum class State { Handshake, Open, Closing } state = State::Handshake;
  Clock::time_point opened = Clock::now();
  /// When the connection began to close (a refusal, a protocol error or the
  /// server's request); a peer that has not drained it closeTimeout later is
  /// dropped.
  std::optional<Clock::time_point> closing;
  std::string in, out;
  std::shared_ptr<Channel> channel;
  std::string message; ///< fragments of the message being received
  std::size_t fragments = 0; ///< frames of that message so far
  bool fragmented = false;
  bool closeAfterWrite = false;
  bool lingering = false; ///< everything is sent; waiting for the peer to close
  bool drop = false; ///< gave its place to a newer connection
  std::string peer;
};

/// The pipe that wakes the IO thread. Channels hold it through their wake
/// callback, so a server that outlives the listener writes to a pipe nobody
/// reads instead of into a destroyed listener.
struct WakePipe {
  int read = -1, write = -1;
  WakePipe() {
    int fds[2];
#if defined(__linux__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)
    if (::pipe2(fds, O_CLOEXEC | O_NONBLOCK) != 0) throw std::runtime_error("x3drc: pipe failed");
#else
    if (::pipe(fds) != 0) throw std::runtime_error("x3drc: pipe failed");
    setFdFlags(fds[0], true);
    setFdFlags(fds[1], true);
#endif
    read = fds[0];
    write = fds[1];
  }
  ~WakePipe() {
    ::close(read);
    ::close(write);
  }
  WakePipe(const WakePipe &) = delete;
  WakePipe &operator=(const WakePipe &) = delete;
  void notify() const {
    const char b = 1;
    [[maybe_unused]] auto n = ::write(write, &b, 1);
  }
};

} // namespace

struct WebSocketListener::Impl {
  Server &server;
  Policy policy;
  WebSocketOptions options;
  int listenFd = -1;
  std::shared_ptr<WakePipe> wakePipe;
  std::uint16_t boundPort = 0;
  std::atomic<bool> stop{false};
  std::list<Conn> conns;
  std::thread thread;
  Clock::time_point acceptAfter{}; ///< IO thread: accept() failed; try again then

  Impl(Server &s, Policy p, WebSocketOptions o) : server(s), policy(std::move(p)), options(std::move(o)) {
    if (!options.allowRemote && !isLoopback(options.host))
      throw std::runtime_error("x3drc: binding " + options.host +
                               " needs allowRemote (--allow-remote) and a TLS proxy in front");
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE | AI_NUMERICSERV;
    addrinfo *res = nullptr;
    const std::string port = std::to_string(options.port);
    if (getaddrinfo(options.host.c_str(), port.c_str(), &hints, &res) != 0 || !res)
      throw std::runtime_error("x3drc: cannot resolve " + options.host);
    std::string error = "no address";
    for (addrinfo *a = res; a; a = a->ai_next) {
      int fd = cloexecSocket(a->ai_family, a->ai_socktype, a->ai_protocol);
      if (fd < 0) continue;
      int one = 1;
      ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
      if (::bind(fd, a->ai_addr, a->ai_addrlen) == 0 && ::listen(fd, 16) == 0) {
        listenFd = fd;
        break;
      }
      error = std::strerror(errno);
      ::close(fd);
    }
    freeaddrinfo(res);
    if (listenFd < 0) throw std::runtime_error("x3drc: cannot listen on " + options.host + ":" + port + ": " + error);
    sockaddr_storage addr{};
    socklen_t len = sizeof addr;
    ::getsockname(listenFd, reinterpret_cast<sockaddr *>(&addr), &len);
    boundPort = addr.ss_family == AF_INET6 ? ntohs(reinterpret_cast<sockaddr_in6 *>(&addr)->sin6_port)
                                           : ntohs(reinterpret_cast<sockaddr_in *>(&addr)->sin_port);
    nonBlocking(listenFd);
    try {
      wakePipe = std::make_shared<WakePipe>();
      thread = std::thread([this] { run(); });
    } catch (...) {
      ::close(listenFd);
      throw;
    }
  }

  ~Impl() {
    stop = true;
    wake();
    if (thread.joinable()) thread.join();
    for (auto &c : conns) {
      // Send what is already queued, such as the notice of a fault the host
      // is reacting to, without waiting: one nonblocking write per peer.
      pump(c);
      if (c.state == Conn::State::Open && c.channel && c.channel->outgoingBytes() == 0)
        c.out += closeFrame(4010, "the world ended");
      (void)writeTo(c);
      if (c.channel) c.channel->closedByPeer();
      ::close(c.fd);
    }
    ::close(listenFd);
  }

  static void nonBlocking(int fd) { ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK); }

  void wake() { wakePipe->notify(); }

  void run() {
    std::vector<pollfd> fds;
    while (!stop) {
      fds.clear();
      fds.push_back({listenFd, short(Clock::now() < acceptAfter ? 0 : POLLIN), 0});
      fds.push_back({wakePipe->read, POLLIN, 0});
      for (auto &c : conns) {
        pump(c);
        fds.push_back({c.fd, short(POLLIN | (c.out.empty() ? 0 : POLLOUT)), 0});
      }
      ::poll(fds.data(), fds.size(), 100);
      if (fds[1].revents & POLLIN) {
        char buf[256];
        while (::read(wakePipe->read, buf, sizeof buf) > 0) {
        }
      }
      if (fds[0].revents & POLLIN) acceptAll();
      std::size_t i = 2;
      for (auto it = conns.begin(); it != conns.end(); ++i) {
        Conn &c = *it;
        bool drop = c.drop;
        if (!drop && i < fds.size() && fds[i].fd == c.fd) {
          if (fds[i].revents & (POLLERR | POLLNVAL)) drop = true;
          if (!drop && (fds[i].revents & (POLLIN | POLLHUP))) drop = !readFrom(c);
          if (!drop && (fds[i].revents & POLLOUT)) drop = !writeTo(c);
        }
        if (!drop && c.state == Conn::State::Handshake && Clock::now() - c.opened > options.handshakeTimeout)
          drop = true;
        if (!drop && c.closeAfterWrite && !c.lingering && c.out.empty()) drop = !linger(c);
        if (!drop && c.closing && Clock::now() - *c.closing > options.closeTimeout) drop = true;
        if (drop) {
          if (c.channel) c.channel->closedByPeer();
          ::close(c.fd);
          it = conns.erase(it);
        } else {
          ++it;
        }
      }
    }
  }

  void acceptAll() {
    while (true) {
      sockaddr_storage addr{};
      socklen_t len = sizeof addr;
      int fd = acceptNonBlocking(listenFd, reinterpret_cast<sockaddr *>(&addr), &len);
      if (fd < 0) {
        // Out of descriptors or memory, the connection stays in the backlog and
        // the listening socket stays readable: polling it now would spin.
        if (errno == EMFILE || errno == ENFILE || errno == ENOBUFS || errno == ENOMEM)
          acceptAfter = Clock::now() + kAcceptPause;
        return;
      }
      // Past a cap the oldest gives way, so connections that sit in the upgrade,
      // or never finish closing, do not keep new ones out.
      makeRoom(Conn::State::Handshake, options.maxPendingHandshakes);
      makeRoom(Conn::State::Closing, 2 * options.maxPendingHandshakes);
      int one = 1;
      ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
      keepAlive(fd);
      // Bound what the kernel holds for a slow reader, so the channel's
      // outgoing budget (not an autotuned socket buffer) absorbs it.
      int sndbuf = static_cast<int>(kWriteWindow);
      ::setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof sndbuf);
      Conn c;
      c.fd = fd;
      char host[INET6_ADDRSTRLEN] = "?";
      if (addr.ss_family == AF_INET)
        inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(&addr)->sin_addr, host, sizeof host);
      else if (addr.ss_family == AF_INET6)
        inet_ntop(AF_INET6, &reinterpret_cast<sockaddr_in6 *>(&addr)->sin6_addr, host, sizeof host);
      c.peer = std::string("ws:") + host;
      conns.push_back(std::move(c));
    }
  }

  /// Drop the oldest connections in `state` until fewer than `cap` remain. The
  /// IO loop closes them: it pairs `conns` with the polled descriptors by position.
  void makeRoom(Conn::State state, std::size_t cap) {
    std::size_t held = 0;
    for (const auto &c : conns) held += c.state == state && !c.drop;
    for (auto &c : conns) {
      if (held < std::max<std::size_t>(cap, 1)) return;
      if (c.state != state || c.drop) continue;
      c.drop = true;
      --held;
    }
  }

  /// Have the kernel probe a quiet peer, so one that vanished without closing
  /// gives its session slot back after about two minutes.
  static void keepAlive(int fd) {
    const int on = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof on);
    [[maybe_unused]] const int idle = 60, interval = 15, probes = 4;
#if defined(TCP_KEEPIDLE)
    ::setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof idle);
#elif defined(TCP_KEEPALIVE)
    ::setsockopt(fd, IPPROTO_TCP, TCP_KEEPALIVE, &idle, sizeof idle);
#endif
#ifdef TCP_KEEPINTVL
    ::setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &interval, sizeof interval);
#endif
#ifdef TCP_KEEPCNT
    ::setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &probes, sizeof probes);
#endif
  }

  /// Move queued channel messages into the write buffer; start the close
  /// handshake once the server asked for it and everything queued is out.
  void pump(Conn &c) {
    if (c.state != Conn::State::Open || !c.channel) return;
    std::string m;
    while (c.out.size() < kWriteWindow && c.channel->popOutgoing(m)) c.out += frame(0x1, m);
    int code = 0;
    std::string reason;
    if (!c.channel->closeRequested(code, reason)) return;
    if (!c.closing) c.closing = Clock::now();
    if (c.channel->outgoingBytes() == 0) {
      c.out += closeFrame(code, reason);
      c.state = Conn::State::Closing;
      c.closeAfterWrite = true;
    }
  }

  bool writeTo(Conn &c) {
    while (!c.out.empty()) {
      const ssize_t n = ::send(c.fd, c.out.data(), c.out.size(), MSG_NOSIGNAL);
      if (n < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
      c.out.erase(0, static_cast<std::size_t>(n));
    }
    return true;
  }

  /// Everything is sent. Closing a socket while the peer still sends resets
  /// the connection, and the peer then loses what it has not read, the close
  /// code included. So end only our side, and read until the peer closes too
  /// (closeTimeout bounds the wait). False: drop the connection now.
  bool linger(Conn &c) {
    if (c.channel) c.channel->closedByPeer();
    const auto waiting = std::count_if(conns.begin(), conns.end(), [](const Conn &k) { return k.lingering; });
    if (static_cast<std::size_t>(waiting) >= options.maxPendingHandshakes) return false;
    c.lingering = true;
    if (!c.closing) c.closing = Clock::now();
    return ::shutdown(c.fd, SHUT_WR) == 0;
  }

  bool readFrom(Conn &c) {
    char buf[16384];
    while (true) {
      const ssize_t n = ::recv(c.fd, buf, sizeof buf, 0);
      if (n == 0) return false;
      if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) break;
        return false;
      }
      c.in.append(buf, static_cast<std::size_t>(n));
      if (c.in.size() > options.maxMessageBytes + (64u << 10)) break;
    }
    if (c.state == Conn::State::Handshake) return handshake(c);
    if (c.state == Conn::State::Open) return frames(c);
    c.in.clear(); // closing: ignore anything after our close frame
    return true;
  }

  void refuse(Conn &c, int status, const char *reason, const std::string &why) {
    c.out = httpError(status, reason, why + "\n");
    c.closeAfterWrite = true;
    c.state = Conn::State::Closing;
    c.closing = Clock::now();
  }

  bool handshake(Conn &c) {
    const auto end = c.in.find("\r\n\r\n");
    if (std::min(end, c.in.size()) > kMaxRequestBytes) {
      refuse(c, 431, "Request Header Fields Too Large", "headers too large");
      return true;
    }
    if (end == std::string::npos) return true;
    const std::string head = c.in.substr(0, end);
    c.in.erase(0, end + 4);
    std::vector<std::string> lines;
    for (std::size_t s = 0; s <= head.size();) {
      auto e = head.find("\r\n", s);
      if (e == std::string::npos) e = head.size();
      lines.push_back(head.substr(s, e - s));
      s = e + 2;
    }
    const std::string &request = lines.front();
    const auto sp1 = request.find(' '), sp2 = request.rfind(' ');
    if (sp1 == std::string::npos || sp2 == sp1 || request.substr(0, sp1) != "GET") {
      refuse(c, 405, "Method Not Allowed", "GET only");
      return true;
    }
    std::string target = request.substr(sp1 + 1, sp2 - sp1 - 1);
    if (auto q = target.find('?'); q != std::string::npos) target.resize(q);
    std::map<std::string, std::string> h;
    for (std::size_t i = 1; i < lines.size(); ++i) {
      auto colon = lines[i].find(':');
      if (colon == std::string::npos) continue;
      auto name = lower(trim(lines[i].substr(0, colon)));
      auto value = trim(std::string_view(lines[i]).substr(colon + 1));
      h[name] = h.count(name) ? h[name] + ", " + value : value;
    }
    // Host names compare case-insensitively (RFC 9110 §4.2.3).
    std::vector<std::string> hosts = policy.hosts;
    if (hosts.empty()) hosts = {"localhost", "127.0.0.1", "::1", options.host};
    for (auto &name : hosts) name = lower(name);
    const std::string host = hostName(h["host"]);
    if (std::find(hosts.begin(), hosts.end(), host) == hosts.end()) {
      refuse(c, 403, "Forbidden", "this Host name is not allowed; the policy's hosts lists the names");
      return true;
    }
    if (target == "/" && !options.consolePage.empty() && !h.count("upgrade")) {
      c.out = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
              "Content-Security-Policy: default-src 'none'; script-src 'unsafe-inline'; "
              "style-src 'unsafe-inline'; connect-src 'self'\r\n"
              "X-Content-Type-Options: nosniff\r\nCache-Control: no-store\r\nConnection: close\r\n"
              "Content-Length: " +
              std::to_string(options.consolePage.size()) + "\r\n\r\n" + options.consolePage;
      c.closeAfterWrite = true;
      c.state = Conn::State::Closing;
      c.closing = Clock::now();
      return true;
    }
    if (target != options.path) {
      refuse(c, 404, "Not Found", "X3DRC lives at " + options.path);
      return true;
    }
    auto has = [&](const char *name, const char *token) {
      for (const auto &t : commaList(h[name]))
        if (lower(t) == token) return true;
      return false;
    };
    if (!has("upgrade", "websocket") || !has("connection", "upgrade") ||
        h["sec-websocket-version"] != "13" || h["sec-websocket-key"].empty()) {
      refuse(c, 400, "Bad Request", "X3DRC needs a WebSocket upgrade (version 13); connect with ws://");
      return true;
    }
    // No Origin header means a non-browser client; look it up without inserting it.
    const auto origin = h.find("origin");
    const bool ownOrigin = !options.consolePage.empty() && origin != h.end() &&
                           origin->second == "http://" + h["host"];
    if (origin != h.end() && !ownOrigin &&
        std::find(policy.origins.begin(), policy.origins.end(), origin->second) == policy.origins.end()) {
      refuse(c, 403, "Forbidden", "this Origin is not allowed; the policy's origins lists the origins");
      return true;
    }
    const auto protocols = commaList(h["sec-websocket-protocol"]);
    if (std::find(protocols.begin(), protocols.end(), "x3drc.0") == protocols.end()) {
      refuse(c, 400, "Bad Request", "the WebSocket subprotocol x3drc.0 is required");
      return true;
    }
    ChannelInfo info;
    info.kind = ChannelInfo::Kind::WebSocket;
    info.peer = c.peer;
    if (h.count("authorization")) {
      const std::string &auth = h["authorization"];
      const auto role = lower(auth.substr(0, 7)) == "bearer " ? policy.roleOf(trim(auth.substr(7)))
                                                              : std::nullopt;
      if (!role) {
        server.refusedLogin(c.peer);
        refuse(c, 401, "Unauthorized", "the server's policy has no such bearer token");
        return true;
      }
      info.preauthorized = role;
    }
    c.channel = server.open(std::move(info));
    if (!c.channel) {
      refuse(c, 503, "Service Unavailable", "too many sessions");
      return true;
    }
    c.channel->setWake([pipe = wakePipe] { pipe->notify(); });
    c.out = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Accept: " +
            acceptKey(h["sec-websocket-key"]) + "\r\nSec-WebSocket-Protocol: x3drc.0\r\n\r\n";
    c.state = Conn::State::Open;
    return frames(c);
  }

  void protocolClose(Conn &c, int code, const std::string &reason) {
    c.out += closeFrame(code, reason);
    c.state = Conn::State::Closing;
    c.closeAfterWrite = true;
    c.closing = Clock::now();
    c.in.clear();
    if (c.channel) c.channel->closedByPeer();
  }

  /// Parse complete frames from the input buffer.
  bool frames(Conn &c) {
    // Dropping the parsed bytes once, not frame by frame, keeps a buffer full
    // of tiny frames linear.
    std::size_t parsed = 0;
    const bool keep = parseFrames(c, parsed);
    c.in.erase(0, std::min(parsed, c.in.size())); // a protocol close emptied it
    return keep;
  }

  bool parseFrames(Conn &c, std::size_t &parsed) {
    while (c.state == Conn::State::Open) {
      const std::string_view in = std::string_view(c.in).substr(parsed);
      if (in.size() < 2) return true;
      const auto b0 = std::uint8_t(in[0]), b1 = std::uint8_t(in[1]);
      const bool fin = b0 & 0x80;
      const std::uint8_t opcode = b0 & 0x0F;
      if (b0 & 0x70) {
        protocolClose(c, 1002, "reserved bits set");
        return true;
      }
      if (!(b1 & 0x80)) {
        protocolClose(c, 1002, "client frames must be masked");
        return true;
      }
      std::uint64_t len = b1 & 0x7F;
      std::size_t pos = 2;
      if (len == 126) {
        if (in.size() < 4) return true;
        len = (std::uint64_t(std::uint8_t(in[2])) << 8) | std::uint8_t(in[3]);
        pos = 4;
      } else if (len == 127) {
        if (in.size() < 10) return true;
        len = 0;
        for (int i = 0; i < 8; ++i) len = (len << 8) | std::uint8_t(in[2 + i]);
        pos = 10;
        if (len >> 63) { // RFC 6455 §5.2: the most significant bit must be 0
          protocolClose(c, 1002, "frame length out of range");
          return true;
        }
      }
      const bool control = opcode & 0x8;
      if (control && (len > 125 || !fin)) {
        protocolClose(c, 1002, "bad control frame");
        return true;
      }
      // Compare without adding: a 63-bit length would wrap message.size() + len,
      // and pos + 4 + len below. message.size() never exceeds the limit here.
      if (!control && len > options.maxMessageBytes - c.message.size()) {
        protocolClose(c, 1009, "message too big");
        return true;
      }
      if (in.size() < pos + 4 + len) return true;
      const std::uint8_t *mask = reinterpret_cast<const std::uint8_t *>(in.data() + pos);
      std::string payload(in.substr(pos + 4, len));
      for (std::size_t i = 0; i < payload.size(); ++i) payload[i] = static_cast<char>(payload[i] ^ mask[i % 4]);
      parsed += pos + 4 + len;
      switch (opcode) {
      case 0x0: // continuation
        if (!c.fragmented) {
          protocolClose(c, 1002, "continuation without a message");
          return true;
        }
        if (++c.fragments > options.maxMessageFragments) {
          protocolClose(c, 1009, "message has too many fragments");
          return true;
        }
        c.message += payload;
        break;
      case 0x1:
        if (c.fragmented) {
          protocolClose(c, 1002, "new message inside a fragmented one");
          return true;
        }
        c.message = std::move(payload);
        c.fragments = 1;
        c.fragmented = true;
        break;
      case 0x2:
        protocolClose(c, 1003, "text messages only");
        return true;
      case 0x8: {
        int code = 1000;
        if (payload.size() >= 2) code = (std::uint8_t(payload[0]) << 8) | std::uint8_t(payload[1]);
        // Echo only codes a peer may send (RFC 6455 §7.4); anything else is a protocol error.
        const bool sendable = (code >= 1000 && code <= 1003) || (code >= 1007 && code <= 1014) ||
                              (code >= 3000 && code <= 4999);
        protocolClose(c, payload.size() < 2 ? 1000 : sendable ? code : 1002, "");
        return true;
      }
      case 0x9: // a peer that pings without reading gets no more pongs once its output is backed up
        if (c.out.size() < kWriteWindow) c.out += frame(0xA, payload);
        continue;
      case 0xA:
        continue;
      default:
        protocolClose(c, 1002, "unknown opcode");
        return true;
      }
      if (fin && opcode <= 0x1) {
        if (!validUtf8(c.message)) { // RFC 6455 §8.1: text must be UTF-8
          protocolClose(c, 1007, "invalid UTF-8");
          return true;
        }
        c.fragmented = false;
        c.channel->receive(std::move(c.message));
        c.message.clear();
      }
    }
    return true;
  }
};

WebSocketListener::WebSocketListener(Server &server, Policy policy, WebSocketOptions options)
    : impl_(std::make_unique<Impl>(server, std::move(policy), std::move(options))) {}
WebSocketListener::~WebSocketListener() = default;
std::uint16_t WebSocketListener::port() const { return impl_->boundPort; }

} // namespace x3d::x3drc
