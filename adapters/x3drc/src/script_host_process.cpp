// ScriptHostLink to a child process: see x3drc/script_host.hpp. The Windows
// link is in script_host_process_windows.cpp.
#include "x3drc/script_host.hpp"

#ifdef _WIN32
#include <FilePath.hpp>
#endif

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>

#ifndef _WIN32
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace x3d::x3drc {

#ifndef _WIN32
namespace {

class ProcessLink final : public ScriptHostLink {
public:
  explicit ProcessLink(std::vector<std::string> argv) : argv_(std::move(argv)) {}
  ~ProcessLink() override { close(true); }

  bool open(std::string &error) override {
    if (argv_.empty()) {
      error = "no command";
      return false;
    }
    // argv is built before fork: the child may only make async-signal-safe calls.
    std::vector<char *> argv;
    argv.reserve(argv_.size() + 1);
    for (auto &a : argv_) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
    int sv[2];
#ifdef SOCK_CLOEXEC
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) {
      error = std::string("socketpair: ") + std::strerror(errno);
      return false;
    }
#else
    // macOS has no SOCK_CLOEXEC: mark both ends close-on-exec right after.
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) {
      error = std::string("socketpair: ") + std::strerror(errno);
      return false;
    }
    ::fcntl(sv[0], F_SETFD, FD_CLOEXEC);
    ::fcntl(sv[1], F_SETFD, FD_CLOEXEC);
#endif
    pid_ = ::fork();
    if (pid_ < 0) {
      ::close(sv[0]);
      ::close(sv[1]);
      error = std::string("fork: ") + std::strerror(errno);
      return false;
    }
    if (pid_ == 0) {
      ::dup2(sv[1], 0);
      ::dup2(sv[1], 1);
      // Nothing of the embedder's leaks into the host but stderr.
      bool closed = false;
#ifdef SYS_close_range
      closed = ::syscall(SYS_close_range, 3u, ~0u, 0u) == 0;
#endif
      if (!closed) {
        const long max = ::sysconf(_SC_OPEN_MAX);
        for (long f = 3; f < (max > 0 && max < 65536 ? max : 65536); ++f) ::close(static_cast<int>(f));
      }
      ::execvp(argv[0], argv.data());
      ::_exit(127);
    }
    ::close(sv[1]);
    fd_ = sv[0];
    ::fcntl(fd_, F_SETFL, ::fcntl(fd_, F_GETFL) | O_NONBLOCK);
    return true;
  }

  Io write(std::string_view out, Clock::time_point deadline) override {
    if (fd_ < 0) return Io::Closed;
    std::size_t off = 0;
    while (off < out.size()) {
      const ssize_t n = ::send(fd_, out.data() + off, out.size() - off, MSG_NOSIGNAL);
      if (n > 0) {
        off += static_cast<std::size_t>(n);
        continue;
      }
      if (n < 0 && errno == EINTR) continue;
      if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        const int wait = waitMs(deadline);
        if (wait == 0) return off > 0 ? Io::Broken : Io::Timeout;
        pollfd p{fd_, POLLOUT, 0};
        ::poll(&p, 1, wait);
        continue;
      }
      return Io::Closed;
    }
    return Io::Ok;
  }

  Io read(std::string &into, Clock::time_point deadline) override {
    while (true) {
      if (fd_ < 0) return Io::Closed;
      char buf[65536];
      const ssize_t n = ::recv(fd_, buf, sizeof buf, 0);
      if (n > 0) {
        into.append(buf, static_cast<std::size_t>(n));
        return Io::Ok;
      }
      if (n == 0) return Io::Closed;
      if (errno == EINTR) continue;
      if (errno != EAGAIN && errno != EWOULDBLOCK) return Io::Closed;
      const int wait = waitMs(deadline);
      if (wait == 0) return Io::Timeout;
      pollfd p{fd_, POLLIN, 0};
      ::poll(&p, 1, wait);
    }
  }

  std::string close(bool kill) override {
    if (fd_ >= 0) {
      ::close(fd_);
      fd_ = -1;
    }
    std::string how;
    if (pid_ > 0) {
      if (kill) ::kill(pid_, SIGKILL);
      int status = 0;
      // Closing the socket ends the host's input; give it a moment, then kill.
      pid_t reaped = 0;
      for (int i = 0; i < 50 && (reaped = ::waitpid(pid_, &status, WNOHANG)) == 0; ++i) ::usleep(10000);
      if (reaped == 0) {
        ::kill(pid_, SIGKILL);
        ::waitpid(pid_, &status, 0);
      }
      if (!kill)
        how = WIFEXITED(status)     ? "exited with status " + std::to_string(WEXITSTATUS(status))
              : WIFSIGNALED(status) ? "was killed by signal " + std::to_string(WTERMSIG(status))
                                    : std::string();
      if (!kill && WIFEXITED(status) && WEXITSTATUS(status) == 127)
        how += " (command not found; for Java, set JAVA_HOME or put java on PATH)";
      pid_ = -1;
    }
    return how;
  }

private:
  static int waitMs(Clock::time_point deadline) {
    if (deadline == Clock::time_point::max()) return -1;
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    return left <= 0 ? 0 : static_cast<int>(std::min<long long>(left, 1 << 30));
  }

  std::vector<std::string> argv_;
  int fd_ = -1;
  pid_t pid_ = -1;
};

} // namespace

std::unique_ptr<ScriptHostLink> makeProcessLink(std::vector<std::string> argv) {
  return std::make_unique<ProcessLink>(std::move(argv));
}

#endif // !_WIN32

std::vector<std::string> javaHostCommand(const std::vector<std::string> &classpath) {
  std::string java = "java";
#ifdef _WIN32
  constexpr char separator = ';';
  if (const wchar_t *home = ::_wgetenv(L"JAVA_HOME"); home && *home) {
    const auto candidate = std::filesystem::path(home) / "bin" / "java.exe";
    std::error_code ignored;
    if (std::filesystem::is_regular_file(candidate, ignored)) java = x3d::runtime::pathText(candidate);
  }
#else
  constexpr char separator = ':';
  if (const char *home = std::getenv("JAVA_HOME"); home && *home) {
    const std::string candidate = std::string(home) + "/bin/java";
    if (::access(candidate.c_str(), X_OK) == 0) java = candidate;
  }
#endif
  std::string joined;
  for (const auto &entry : classpath) {
    if (entry.empty()) continue;
    if (!joined.empty()) joined += separator;
    joined += entry;
  }
  return {java, "-cp", joined, "x3drc.script.ScriptHost"};
}

} // namespace x3d::x3drc
