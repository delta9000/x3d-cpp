// X3DRC over stdio: one JSON-RPC message per line in each direction, the
// framing MCP's stdio transport uses. A reader and a writer thread.
#include "x3drc/transport.hpp"

#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <thread>

namespace x3d::x3drc {

struct StdioTransport::Impl {
  std::shared_ptr<Channel> channel;
  int in, out;
  std::size_t maxMessageBytes;
  std::shared_ptr<Wakeup> writerWake = std::make_shared<Wakeup>();
  std::atomic<bool> stop{false};
  std::atomic<bool> inputEnded{false};
  std::atomic<bool> done{false};
  int stopRead = -1, stopWrite = -1;
  std::thread reader, writer;

  Impl(Server &server, Role role, int inFd, int outFd, std::size_t maxBytes)
      : in(inFd), out(outFd), maxMessageBytes(maxBytes) {
    ChannelInfo info;
    info.kind = ChannelInfo::Kind::Stdio;
    info.preauthorized = role;
    info.peer = "stdio";
    channel = server.open(std::move(info));
    if (!channel) throw std::runtime_error("x3drc: no session slot for stdio");
    channel->setWake([w = writerWake] { w->notify(); });
    int fds[2];
    if (::pipe(fds) != 0) throw std::runtime_error("x3drc: pipe failed");
    stopRead = fds[0];
    stopWrite = fds[1];
    reader = std::thread([this] { read(); });
    writer = std::thread([this] { write(); });
  }

  ~Impl() {
    stop = true;
    const char b = 1;
    [[maybe_unused]] auto n = ::write(stopWrite, &b, 1);
    writerWake->notify();
    if (reader.joinable()) reader.join();
    if (writer.joinable()) writer.join();
    channel->closedByPeer();
    ::close(stopRead);
    ::close(stopWrite);
  }

  void read() {
    std::string pending;
    bool discarding = false; // the current line is over the limit
    char buf[65536];
    while (!stop) {
      pollfd fds[2] = {{in, POLLIN, 0}, {stopRead, POLLIN, 0}};
      if (::poll(fds, 2, -1) < 0) {
        if (errno == EINTR) continue;
        break;
      }
      if (fds[1].revents) break;
      const ssize_t n = ::read(in, buf, sizeof buf);
      if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
      if (n <= 0) break;
      for (ssize_t i = 0; i < n; ++i) {
        const char c = buf[i];
        if (c == '\n') {
          if (discarding) {
            // Stand-in for the oversized line: the server answers with
            // resource_limit without parsing it.
            channel->receive(std::string(maxMessageBytes + 1, ' '));
          } else {
            if (!pending.empty() && pending.back() == '\r') pending.pop_back();
            if (!pending.empty()) channel->receive(std::move(pending));
          }
          pending.clear();
          discarding = false;
        } else if (!discarding) {
          pending += c;
          if (pending.size() > maxMessageBytes) {
            discarding = true;
            pending.clear();
          }
        }
      }
    }
    inputEnded = true;
    channel->closedByPeer();
    writerWake->notify();
  }

  // `out` belongs to the host and may be a blocking pipe (setting O_NONBLOCK
  // on it would also change a stderr sharing the same open file). Wait for
  // POLLOUT or the stop pipe before each write, and write at most PIPE_BUF
  // bytes: a pipe that polls writable has that much room, so the write
  // returns without blocking and a peer that stops reading cannot hang
  // shutdown.
  bool writeAll(const std::string &s) {
    std::size_t off = 0;
    while (off < s.size()) {
      pollfd fds[2] = {{out, POLLOUT, 0}, {stopRead, POLLIN, 0}};
      if (::poll(fds, 2, -1) < 0) {
        if (errno == EINTR) continue;
        return false;
      }
      if (fds[1].revents) return false;
      if (fds[0].revents & (POLLERR | POLLNVAL)) return false;
      if (!(fds[0].revents & (POLLOUT | POLLHUP))) continue;
      const std::size_t chunk = std::min<std::size_t>(s.size() - off, PIPE_BUF);
      const ssize_t n = ::write(out, s.data() + off, chunk);
      if (n < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
        return false;
      }
      off += static_cast<std::size_t>(n);
    }
    return true;
  }

  void write() {
    std::string m;
    while (true) {
      while (channel->popOutgoing(m))
        if (!writeAll(m + "\n")) {
          done = true;
          return;
        }
      int code = 0;
      std::string reason;
      if (channel->closeRequested(code, reason) || stop) {
        while (channel->popOutgoing(m))
          if (!writeAll(m + "\n")) break;
        done = true;
        return;
      }
      std::unique_lock lock(writerWake->mutex);
      writerWake->cv.wait_for(lock, std::chrono::milliseconds(200), [&] { return writerWake->pending; });
      writerWake->pending = false;
    }
  }
};

StdioTransport::StdioTransport(Server &server, Role role, int in, int out, std::size_t maxMessageBytes)
    : impl_(std::make_unique<Impl>(server, role, in, out, maxMessageBytes)) {}
StdioTransport::~StdioTransport() = default;
bool StdioTransport::finished() const { return impl_->done; }

} // namespace x3d::x3drc
