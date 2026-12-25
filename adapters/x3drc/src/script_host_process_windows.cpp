// ScriptHostLink to a child process on Windows: see x3drc/script_host.hpp.
#include "x3drc/script_host.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cwchar>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace x3d::x3drc {

namespace {

std::string windowsError(const char *what, DWORD code = ::GetLastError()) {
  return std::string(what) + ": " + std::system_category().message(static_cast<int>(code));
}

std::wstring wide(std::string_view utf8) {
  if (utf8.empty()) return {};
  const int size = static_cast<int>(utf8.size());
  std::wstring out(static_cast<std::size_t>(::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), size, nullptr, 0)), L'\0');
  ::MultiByteToWideChar(CP_UTF8, 0, utf8.data(), size, out.data(), static_cast<int>(out.size()));
  return out;
}

/// `arg` as CommandLineToArgvW and the C runtime read it back.
void appendQuoted(std::wstring &line, const std::wstring &arg) {
  if (!line.empty()) line += L' ';
  line += L'"';
  std::size_t backslashes = 0;
  for (const wchar_t c : arg) {
    if (c == L'\\') {
      ++backslashes;
      continue;
    }
    // Backslashes are literal except before a quote.
    line.append(c == L'"' ? 2 * backslashes + 1 : backslashes, L'\\');
    backslashes = 0;
    line += c;
  }
  line.append(2 * backslashes, L'\\');
  line += L'"';
}

/// The program file `name` stands for: a path as given, a bare name from PATH.
/// CreateProcess would also look in the current directory, where a world's
/// author may have put a java.exe. Empty when there is none.
std::wstring programFile(const std::wstring &name) {
  std::wstring path;
  if (name.find_first_of(L"\\/:") == std::wstring::npos) {
    const wchar_t *directories = ::_wgetenv(L"PATH");
    if (!directories || !*directories) return {};
    path = directories;
  }
  std::wstring file(32768, L'\0');
  const DWORD n = ::SearchPathW(path.empty() ? nullptr : path.c_str(), name.c_str(), L".exe",
                                static_cast<DWORD>(file.size()), file.data(), nullptr);
  file.resize(n < file.size() ? n : 0);
  return file;
}

/// cmd.exe runs these and reads the arguments by rules of its own.
bool isBatchFile(const std::wstring &file) {
  const auto dot = file.rfind(L'.');
  if (dot == std::wstring::npos) return false;
  const wchar_t *extension = file.c_str() + dot;
  return ::_wcsicmp(extension, L".bat") == 0 || ::_wcsicmp(extension, L".cmd") == 0;
}

class Handle {
public:
  Handle() = default;
  explicit Handle(HANDLE h) : handle_(h == INVALID_HANDLE_VALUE ? nullptr : h) {}
  Handle(Handle &&other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}
  Handle &operator=(Handle &&other) noexcept {
    std::swap(handle_, other.handle_);
    return *this;
  }
  ~Handle() {
    if (handle_) ::CloseHandle(handle_);
  }
  HANDLE get() const { return handle_; }
  explicit operator bool() const { return handle_ != nullptr; }

private:
  HANDLE handle_ = nullptr;
};

/// One direction between this process (overlapped, so calls can time out) and
/// the child (an ordinary inheritable pipe).
struct Pipe {
  Handle ours, childs;

  bool open(bool toChild, std::string &error) {
    // The name is unpredictable, must be new, admits one local client, and
    // that client is the CreateFile below.
    static std::atomic<unsigned> count{0};
    std::random_device random;
    wchar_t name[96];
    std::swprintf(name, std::size(name), L"\\\\.\\pipe\\x3drc-%lu-%u-%08x%08x", ::GetCurrentProcessId(), ++count,
                  unsigned(random()), unsigned(random()));
    constexpr DWORD kBuffer = 256u << 10;
    ours = Handle(::CreateNamedPipeW(
        name, (toChild ? PIPE_ACCESS_OUTBOUND : PIPE_ACCESS_INBOUND) | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, kBuffer, kBuffer, 0, nullptr));
    if (!ours) {
      error = windowsError("CreateNamedPipe");
      return false;
    }
    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    childs = Handle(::CreateFileW(name, toChild ? GENERIC_READ : GENERIC_WRITE, 0, &inherit, OPEN_EXISTING, 0, nullptr));
    if (!childs) error = windowsError("CreateFile");
    return bool(childs);
  }
};

class ProcessLink final : public ScriptHostLink {
public:
  explicit ProcessLink(std::vector<std::string> argv) : argv_(std::move(argv)) {}
  ~ProcessLink() override { close(true); }

  bool open(std::string &error) override {
    if (argv_.empty()) {
      error = "no command";
      return false;
    }
    const std::wstring program = programFile(wide(argv_[0]));
    if (program.empty()) {
      error = "no program " + argv_[0] + " (for Java, set JAVA_HOME or put java on PATH)";
      return false;
    }
    if (isBatchFile(program)) {
      error = argv_[0] + " is a batch file; name the program it runs";
      return false;
    }
    std::wstring line;
    for (const auto &arg : argv_) appendQuoted(line, wide(arg));
    ready_ = Handle(::CreateEventW(nullptr, TRUE, FALSE, nullptr));
    Pipe in, out;
    if (!ready_ || !in.open(true, error) || !out.open(false, error)) {
      if (error.empty()) error = windowsError("CreateEvent");
      return false;
    }

    // Nothing of the embedder's leaks into the host but stderr: the list
    // below is all that the child inherits.
    HANDLE inherited[3] = {in.childs.get(), out.childs.get(), nullptr};
    std::size_t count = 2;
    Handle errors;
    if (HANDLE own = ::GetStdHandle(STD_ERROR_HANDLE); own && own != INVALID_HANDLE_VALUE) {
      HANDLE copy = nullptr;
      if (::DuplicateHandle(::GetCurrentProcess(), own, ::GetCurrentProcess(), &copy, 0, TRUE, DUPLICATE_SAME_ACCESS)) {
        errors = Handle(copy);
        inherited[count++] = copy;
      }
    }
    SIZE_T size = 0;
    ::InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<std::max_align_t> storage(size / sizeof(std::max_align_t) + 1);
    auto *attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!::InitializeProcThreadAttributeList(attributes, 1, 0, &size)) {
      error = windowsError("InitializeProcThreadAttributeList");
      return false;
    }
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof startup;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = in.childs.get();
    startup.StartupInfo.hStdOutput = out.childs.get();
    startup.StartupInfo.hStdError = errors.get();
    startup.lpAttributeList = attributes;
    // A program with a window has no console: do not let the host open one.
    const DWORD window = ::GetConsoleCP() == 0 ? CREATE_NO_WINDOW : 0;
    PROCESS_INFORMATION child{};
    const bool started =
        ::UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited,
                                    count * sizeof(HANDLE), nullptr, nullptr) &&
        ::CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT | window,
                         nullptr, nullptr, &startup.StartupInfo, &child);
    if (!started) error = windowsError(("cannot start " + argv_[0]).c_str());
    ::DeleteProcThreadAttributeList(attributes);
    if (!started) return false;
    ::CloseHandle(child.hThread);
    process_ = Handle(child.hProcess);
    toHost_ = std::move(in.ours);
    fromHost_ = std::move(out.ours);
    return true;
  }

  // Windows does not tell how much of a cancelled write the host has read, so
  // a write that runs out of time is Broken, never Timeout.
  Io write(std::string_view out, Clock::time_point deadline) override {
    while (!out.empty()) {
      const auto size = static_cast<DWORD>(std::min<std::size_t>(out.size(), 64u << 10));
      DWORD n = 0;
      const Io done = transfer(toHost_, deadline, n, [&](OVERLAPPED *o) {
        return ::WriteFile(toHost_.get(), out.data(), size, nullptr, o);
      });
      if (done != Io::Ok) return done == Io::Timeout ? Io::Broken : done;
      out.remove_prefix(n);
    }
    return Io::Ok;
  }

  Io read(std::string &into, Clock::time_point deadline) override {
    char buf[65536];
    while (true) {
      DWORD n = 0;
      const Io done = transfer(fromHost_, deadline, n, [&](OVERLAPPED *o) {
        return ::ReadFile(fromHost_.get(), buf, sizeof buf, nullptr, o);
      });
      if (done != Io::Ok) return done;
      into.append(buf, n);
      if (n > 0) return Io::Ok; // else the host wrote nothing
    }
  }

  std::string close(bool kill) override {
    toHost_ = Handle();
    fromHost_ = Handle();
    if (!process_) return {};
    if (kill) ::TerminateProcess(process_.get(), 1);
    // Closing the pipes ends the host's input; give it a moment, then kill.
    std::string how;
    if (::WaitForSingleObject(process_.get(), 500) != WAIT_OBJECT_0) {
      ::TerminateProcess(process_.get(), 1);
      ::WaitForSingleObject(process_.get(), INFINITE);
      how = "was killed";
    } else if (DWORD status = 0; ::GetExitCodeProcess(process_.get(), &status)) {
      char text[48];
      // A crash ends with its exception code, which people know in hexadecimal.
      std::snprintf(text, sizeof text, status >> 31 ? "exited with status 0x%08lX" : "exited with status %lu", status);
      how = text;
    }
    process_ = Handle();
    return kill ? std::string() : how;
  }

private:
  /// Start one overlapped call and wait for it until `deadline`.
  template <class F> Io transfer(const Handle &pipe, Clock::time_point deadline, DWORD &n, F start) {
    if (!pipe) return Io::Closed;
    OVERLAPPED o{};
    o.hEvent = ready_.get();
    if (!start(&o) && ::GetLastError() != ERROR_IO_PENDING) return Io::Closed;
    if (::WaitForSingleObject(ready_.get(), waitMs(deadline)) != WAIT_OBJECT_0) ::CancelIoEx(pipe.get(), &o);
    // Waits for the cancellation too: until then the call owns `o` and its
    // buffer. A call that finished in the meantime counts.
    if (::GetOverlappedResult(pipe.get(), &o, &n, TRUE)) return Io::Ok;
    return ::GetLastError() == ERROR_OPERATION_ABORTED ? Io::Timeout : Io::Closed;
  }

  static DWORD waitMs(Clock::time_point deadline) {
    if (deadline == Clock::time_point::max()) return INFINITE;
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    return left <= 0 ? 0 : static_cast<DWORD>(std::min<long long>(left, 1 << 30));
  }

  std::vector<std::string> argv_;
  Handle ready_, toHost_, fromHost_, process_;
};

} // namespace

std::unique_ptr<ScriptHostLink> makeProcessLink(std::vector<std::string> argv) {
  return std::make_unique<ProcessLink>(std::move(argv));
}

} // namespace x3d::x3drc
