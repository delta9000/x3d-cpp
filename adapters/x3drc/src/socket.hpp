// The TCP calls the WebSocket listener makes, over POSIX sockets or Winsock.
// Every descriptor opened here stays out of the child processes a host starts.
#ifndef X3DRC_SRC_SOCKET_HPP
#define X3DRC_SRC_SOCKET_HPP

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <system_error>

namespace x3d::x3drc::net {

#ifdef _WIN32

using Socket = SOCKET;
using PollEntry = WSAPOLLFD;
inline constexpr Socket kNoSocket = INVALID_SOCKET;

/// Winsock counts its users: hold one of these for as long as a socket is open.
struct Library {
  Library() {
    WSADATA data;
    if (::WSAStartup(MAKEWORD(2, 2), &data) != 0) throw std::runtime_error("x3drc: Winsock does not start");
  }
  ~Library() { ::WSACleanup(); }
  Library(const Library &) = delete;
  Library &operator=(const Library &) = delete;
};

inline int lastError() { return ::WSAGetLastError(); }
inline bool tryAgain(int error) { return error == WSAEWOULDBLOCK || error == WSAEINTR; }
inline bool outOfResources(int error) { return error == WSAEMFILE || error == WSAENOBUFS; }
inline void close(Socket s) { ::closesocket(s); }
inline void setNonBlocking(Socket s) {
  u_long on = 1;
  ::ioctlsocket(s, FIONBIO, &on);
}
inline Socket open(int family, int type, int protocol) {
  return ::WSASocketW(family, type, protocol, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
}
inline Socket acceptNonBlocking(Socket listener, sockaddr *addr, socklen_t *len) {
  const Socket s = ::accept(listener, addr, len);
  if (s == kNoSocket) return s;
  ::SetHandleInformation(reinterpret_cast<HANDLE>(s), HANDLE_FLAG_INHERIT, 0);
  setNonBlocking(s);
  return s;
}
inline int poll(PollEntry *entries, std::size_t count, int ms) {
  return ::WSAPoll(entries, static_cast<ULONG>(count), ms);
}
/// Winsock takes a nonblocking send whole, however large, once its buffer has
/// any room. A bounded send keeps what it holds near SO_SNDBUF.
inline std::ptrdiff_t send(Socket s, const char *data, std::size_t n) {
  return ::send(s, data, static_cast<int>(std::min<std::size_t>(n, 64u << 10)), 0);
}
inline std::ptrdiff_t recv(Socket s, char *data, std::size_t n) { return ::recv(s, data, static_cast<int>(n), 0); }
inline bool endSending(Socket s) { return ::shutdown(s, SD_SEND) == 0; }

#else

using Socket = int;
using PollEntry = pollfd;
inline constexpr Socket kNoSocket = -1;

struct Library {
  Library() {} // not `= default`: an unused variable of a trivial type warns
};

inline int lastError() { return errno; }
inline bool tryAgain(int error) { return error == EAGAIN || error == EWOULDBLOCK || error == EINTR; }
inline bool outOfResources(int error) {
  return error == EMFILE || error == ENFILE || error == ENOBUFS || error == ENOMEM;
}
inline void close(Socket s) { ::close(s); }
inline void setNonBlocking(Socket s) { ::fcntl(s, F_SETFL, ::fcntl(s, F_GETFL) | O_NONBLOCK); }
// SOCK_CLOEXEC and accept4 are Linux/BSD; macOS sets the flag after the call.
[[maybe_unused]] inline void setCloseOnExec(int fd) { ::fcntl(fd, F_SETFD, ::fcntl(fd, F_GETFD) | FD_CLOEXEC); }
inline Socket open(int family, int type, int protocol) {
#ifdef SOCK_CLOEXEC
  return ::socket(family, type | SOCK_CLOEXEC, protocol);
#else
  const int fd = ::socket(family, type, protocol);
  if (fd >= 0) setCloseOnExec(fd);
  return fd;
#endif
}
inline Socket acceptNonBlocking(Socket listener, sockaddr *addr, socklen_t *len) {
#if defined(__linux__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)
  return ::accept4(listener, addr, len, SOCK_CLOEXEC | SOCK_NONBLOCK);
#else
  const int fd = ::accept(listener, addr, len);
  if (fd >= 0) {
    setCloseOnExec(fd);
    setNonBlocking(fd);
  }
  return fd;
#endif
}
inline int poll(PollEntry *entries, std::size_t count, int ms) { return ::poll(entries, count, ms); }
inline std::ptrdiff_t send(Socket s, const char *data, std::size_t n) { return ::send(s, data, n, MSG_NOSIGNAL); }
inline std::ptrdiff_t recv(Socket s, char *data, std::size_t n) { return ::recv(s, data, n, 0); }
inline bool endSending(Socket s) { return ::shutdown(s, SHUT_WR) == 0; }

#endif

inline std::string errorText(int error) { return std::system_category().message(error); }

inline void setOption(Socket s, int level, int name, int value) {
  ::setsockopt(s, level, name, reinterpret_cast<const char *>(&value), sizeof value);
}

/// Before bind: a restarted server gets its port back at once, and no other
/// program can take a port in use. On Windows SO_REUSEADDR would let one do so
/// and collect the tokens clients send; SO_EXCLUSIVEADDRUSE forbids it.
inline void claimAddress(Socket s) {
#ifdef _WIN32
  setOption(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
  setOption(s, SOL_SOCKET, SO_REUSEADDR, 1);
#endif
}

/// Wakes a thread that polls `readEnd()`.
class Waker {
public:
#ifdef _WIN32
  // Winsock polls sockets only: a UDP socket connected to itself, which takes
  // datagrams from no other address.
  Waker() : read_(open(AF_INET, SOCK_DGRAM, IPPROTO_UDP)), write_(read_) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len = sizeof addr;
    auto *any = reinterpret_cast<sockaddr *>(&addr);
    if (read_ == kNoSocket || ::bind(read_, any, len) != 0 || ::getsockname(read_, any, &len) != 0 ||
        ::connect(read_, any, len) != 0) {
      const auto why = errorText(lastError());
      if (read_ != kNoSocket) net::close(read_);
      throw std::runtime_error("x3drc: no wake socket: " + why);
    }
    setNonBlocking(read_);
  }
  ~Waker() { net::close(read_); }
  void notify() const { (void)net::send(write_, "", 1); }
  void drain() const {
    char buf[256];
    while (net::recv(read_, buf, sizeof buf) > 0) {
    }
  }
#else
  Waker() {
    int fds[2];
#if defined(__linux__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__OpenBSD__)
    if (::pipe2(fds, O_CLOEXEC | O_NONBLOCK) != 0) throw std::runtime_error("x3drc: pipe failed");
#else
    if (::pipe(fds) != 0) throw std::runtime_error("x3drc: pipe failed");
    for (const int fd : fds) {
      setCloseOnExec(fd);
      setNonBlocking(fd);
    }
#endif
    read_ = fds[0];
    write_ = fds[1];
  }
  ~Waker() {
    net::close(read_);
    net::close(write_);
  }
  void notify() const { [[maybe_unused]] auto n = ::write(write_, "", 1); }
  void drain() const {
    char buf[256];
    while (::read(read_, buf, sizeof buf) > 0) {
    }
  }
#endif
  Waker(const Waker &) = delete;
  Waker &operator=(const Waker &) = delete;
  Socket readEnd() const { return read_; }

private:
  Library library_;
  Socket read_ = kNoSocket, write_ = kNoSocket;
};

} // namespace x3d::x3drc::net

#endif // X3DRC_SRC_SOCKET_HPP
