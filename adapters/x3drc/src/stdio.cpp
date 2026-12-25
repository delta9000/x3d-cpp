// X3DRC over stdio: one JSON-RPC message per line in each direction, the
// framing MCP's stdio transport uses. A reader and a writer thread.
#include "x3drc/transport.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <io.h>
#else
#include <poll.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstddef>
#include <thread>

namespace x3d::x3drc {

namespace {

/// The host's two descriptors. One thread reads and one writes; stop() ends
/// both calls, blocked ones included, and every later one.
class Pipes {
public:
#ifdef _WIN32
  // Windows cannot wait for a pipe or a console to be ready, so the calls block
  // and stop() cancels them. The handles belong to the host: they are neither
  // closed nor changed here.
  Pipes(int in, int out) : in_(handleOf(in)), out_(handleOf(out)) {}
  ~Pipes() {
    for (Call *call : {&reading_, &writing_})
      if (call->thread) ::CloseHandle(call->thread);
  }

  /// At least one byte, or 0 once the input ended or stop() was called.
  std::size_t read(char *into, std::size_t size) {
    while (true) {
      DWORD n = 0;
      if (!run(reading_, [&] { return ::ReadFile(in_, into, static_cast<DWORD>(size), &n, nullptr); })) return 0;
      // A peer's empty write to a pipe arrives as a read of nothing.
      if (n > 0 || ::GetFileType(in_) != FILE_TYPE_PIPE) return n;
    }
  }

  /// False once the peer stopped taking output or stop() was called.
  bool write(std::string_view bytes) {
    while (!bytes.empty()) {
      DWORD n = 0;
      const auto size = static_cast<DWORD>(std::min<std::size_t>(bytes.size(), 1u << 16));
      if (!run(writing_, [&] { return ::WriteFile(out_, bytes.data(), size, &n, nullptr); })) return false;
      bytes.remove_prefix(n);
    }
    return true;
  }

  void stop() {
    stopped_ = true;
    // A cancel that comes before its thread has entered the system call does
    // nothing, so repeat it until both threads are out.
    for (Call *call : {&reading_, &writing_})
      while (call->active) {
        ::CancelSynchronousIo(call->thread);
        ::Sleep(1);
      }
  }

private:
  struct Call {
    HANDLE thread = nullptr; ///< set by the calling thread before `active`
    std::atomic<bool> active{false};
  };

  static HANDLE handleOf(int fd) { return reinterpret_cast<HANDLE>(::_get_osfhandle(fd)); }

  template <class F> bool run(Call &call, F io) {
    if (!call.thread && !::DuplicateHandle(::GetCurrentProcess(), ::GetCurrentThread(), ::GetCurrentProcess(),
                                           &call.thread, THREAD_TERMINATE, FALSE, 0))
      return false;
    call.active = true;
    const bool ok = !stopped_ && io();
    call.active = false;
    return ok && !stopped_;
  }

  HANDLE in_, out_;
  Call reading_, writing_;
  std::atomic<bool> stopped_{false};
#else
  Pipes(int in, int out) : in_(in), out_(out) {
    int fds[2];
    if (::pipe(fds) != 0) throw std::runtime_error("x3drc: pipe failed");
    stopRead_ = fds[0];
    stopWrite_ = fds[1];
  }
  ~Pipes() {
    ::close(stopRead_);
    ::close(stopWrite_);
  }

  /// At least one byte, or 0 once the input ended or stop() was called.
  std::size_t read(char *into, std::size_t size) {
    while (true) {
      pollfd fds[2] = {{in_, POLLIN, 0}, {stopRead_, POLLIN, 0}};
      if (::poll(fds, 2, -1) < 0) {
        if (errno == EINTR) continue;
        return 0;
      }
      if (fds[1].revents) return 0;
      const ssize_t n = ::read(in_, into, size);
      if (n < 0 && (errno == EINTR || errno == EAGAIN)) continue;
      return n > 0 ? static_cast<std::size_t>(n) : 0;
    }
  }

  // The output may be a blocking pipe (setting O_NONBLOCK on it would also
  // change a stderr sharing the same open file). Wait for POLLOUT or the stop
  // pipe before each write, and write at most PIPE_BUF bytes: a pipe that
  // polls writable has that much room, so the write returns without blocking
  // and a peer that stops reading cannot hang shutdown.
  /// False once the peer stopped taking output or stop() was called.
  bool write(std::string_view bytes) {
    while (!bytes.empty()) {
      pollfd fds[2] = {{out_, POLLOUT, 0}, {stopRead_, POLLIN, 0}};
      if (::poll(fds, 2, -1) < 0) {
        if (errno == EINTR) continue;
        return false;
      }
      if (fds[1].revents) return false;
      if (fds[0].revents & (POLLERR | POLLNVAL)) return false;
      if (!(fds[0].revents & (POLLOUT | POLLHUP))) continue;
      const ssize_t n = ::write(out_, bytes.data(), std::min<std::size_t>(bytes.size(), PIPE_BUF));
      if (n < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue;
        return false;
      }
      bytes.remove_prefix(static_cast<std::size_t>(n));
    }
    return true;
  }

  void stop() {
    [[maybe_unused]] auto n = ::write(stopWrite_, "", 1);
  }

private:
  int in_, out_;
  int stopRead_ = -1, stopWrite_ = -1;
#endif
public:
  Pipes(const Pipes &) = delete;
  Pipes &operator=(const Pipes &) = delete;
};

} // namespace

struct StdioTransport::Impl {
  std::shared_ptr<Channel> channel;
  Pipes pipes;
  std::size_t maxMessageBytes;
  std::shared_ptr<Wakeup> writerWake = std::make_shared<Wakeup>();
  std::atomic<bool> stop{false};
  std::atomic<bool> inputEnded{false};
  std::atomic<bool> done{false};
  std::thread reader, writer;

  Impl(Server &server, Role role, int inFd, int outFd, std::size_t maxBytes)
      : pipes(inFd, outFd), maxMessageBytes(maxBytes) {
    ChannelInfo info;
    info.kind = ChannelInfo::Kind::Stdio;
    info.preauthorized = role;
    info.peer = "stdio";
    channel = server.open(std::move(info));
    if (!channel) throw std::runtime_error("x3drc: no session slot for stdio");
    channel->setWake([w = writerWake] { w->notify(); });
    reader = std::thread([this] { read(); });
    writer = std::thread([this] { write(); });
  }

  ~Impl() {
    stop = true;
    pipes.stop();
    writerWake->notify();
    if (reader.joinable()) reader.join();
    if (writer.joinable()) writer.join();
    channel->closedByPeer();
  }

  void read() {
    std::string pending;
    bool discarding = false; // the current line is over the limit
    char buf[65536];
    while (!stop) {
      const std::size_t n = pipes.read(buf, sizeof buf);
      if (n == 0) break;
      for (std::size_t i = 0; i < n; ++i) {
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

  void write() {
    std::string m;
    while (true) {
      while (channel->popOutgoing(m))
        if (!pipes.write(m + "\n")) {
          done = true;
          return;
        }
      int code = 0;
      std::string reason;
      if (channel->closeRequested(code, reason) || stop) {
        while (channel->popOutgoing(m))
          if (!pipes.write(m + "\n")) break;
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
