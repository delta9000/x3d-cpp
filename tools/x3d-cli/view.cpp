// `x3d view`: a localhost HTTP server for the browser viewer (examples/web)
// and one scene, with Server-Sent Events that tell the page to reload when a
// file under the scene's folder changes. With --edit the page may also write
// the scene file back (PUT /x3d-view/scene).
#include "view.hpp"

#include "../install_layout.hpp"

#include <iostream>

#if defined(_WIN32)

int x3d::view::run(const std::vector<std::string> &, const ReportFn &) {
  std::cerr << "error: x3d view needs a POSIX system\n";
  return 1;
}

#else

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

extern char **environ;

namespace fs = std::filesystem;

namespace {

const char *const kUsage =
    "usage: x3d view <scene> [--edit] [--port N] [--site DIR] [--open]\n"
    "\n"
    "  Serve <scene> and the browser viewer at http://127.0.0.1:N/ and reload\n"
    "  the world in the page whenever a file under the scene's folder "
    "changes.\n"
    "  The page draws with WebGPU (and says so where the browser has none),\n"
    "  runs Scripts in sandboxed Workers, and shows the validate report of "
    "the\n"
    "  saved file.\n"
    "\n"
    "  --edit      let the page edit the scene and save it back to <scene>\n"
    "              (.x3d, .x3dv and .json). Saving rewrites the file in the\n"
    "              form 'x3d convert' writes; comments are not kept\n"
    "  --port N    port to listen on (default 8040; 0 picks a free one)\n"
    "  --site DIR  the staged browser viewer ('mise run web' writes\n"
    "              build-web/site). Default: $X3D_VIEW_SITE, then\n"
    "              share/x3d_cpp/web beside the installed tool, then the\n"
    "              checkout's build-web/site\n"
    "  --open      open the page in the default browser\n"
    "\n"
    "  Only 127.0.0.1 is served. The page reads files under the scene's "
    "folder\n"
    "  and the site folder and nothing else, and writes nothing but <scene>.\n"
    "  Stop with Ctrl-C.\n";

constexpr std::size_t kMaxRequestBytes = 16 * 1024; // request line + headers
constexpr std::size_t kMaxSaveBytes = 32u * 1024 * 1024;
constexpr std::size_t kMaxClients = 64;
constexpr std::size_t kMaxWatchedFiles = 5000;
constexpr int kWatchDepth = 8;
constexpr auto kWatchInterval = std::chrono::milliseconds(300);
constexpr auto kPingInterval = std::chrono::seconds(15);

volatile sig_atomic_t gStop = 0;
void onSignal(int) { gStop = 1; }

// The page entry, and the build output beside it that the page's source folder lacks.
constexpr const char *kPage = "x3d-view.html";
constexpr const char *kPageRuntime = "x3d_viewer_pagejs.wasm";

bool isSite(const fs::path &dir) {
  std::error_code ec;
  return fs::is_regular_file(dir / kPage, ec) && fs::is_regular_file(dir / kPageRuntime, ec);
}

// --site, $X3D_VIEW_SITE, the installed share/x3d_cpp/web, the checkout's
// build-web/site.
std::optional<fs::path> findSite(const std::string &option,
                                 std::vector<std::string> &tried) {
  std::vector<fs::path> candidates;
  if (!option.empty()) {
    candidates.push_back(option);
  } else {
    if (const char *env = std::getenv("X3D_VIEW_SITE"); env && *env)
      candidates.push_back(env);
    if (auto web = x3d::tools::installedData("web"))
      candidates.push_back(*web);
#ifdef X3D_VIEW_CHECKOUT_SITE
    candidates.push_back(X3D_VIEW_CHECKOUT_SITE);
#endif
  }
  for (const fs::path &c : candidates) {
    tried.push_back(c.string());
    if (isSite(c)) {
      std::error_code ec;
      fs::path canon = fs::canonical(c, ec);
      if (!ec)
        return canon;
    }
  }
  return std::nullopt;
}

std::string contentType(const fs::path &p) {
  static const std::map<std::string, std::string> kTypes = {
      {".html", "text/html; charset=utf-8"},
      {".js", "text/javascript; charset=utf-8"},
      {".mjs", "text/javascript; charset=utf-8"},
      {".wasm", "application/wasm"},
      {".json", "application/json"},
      {".css", "text/css; charset=utf-8"},
      {".png", "image/png"},
      {".jpg", "image/jpeg"},
      {".jpeg", "image/jpeg"},
      {".gif", "image/gif"},
      {".webp", "image/webp"},
      {".svg", "image/svg+xml"},
      {".x3d", "model/x3d+xml"},
      {".x3dv", "model/x3d-vrml"},
      {".wrl", "model/vrml"},
      {".glb", "model/gltf-binary"},
      {".gltf", "model/gltf+json"},
      {".bin", "application/octet-stream"},
      {".wav", "audio/wav"},
      {".mp3", "audio/mpeg"},
      {".txt", "text/plain; charset=utf-8"},
  };
  std::string ext = p.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  const auto it = kTypes.find(ext);
  return it == kTypes.end() ? "application/octet-stream" : it->second;
}

std::optional<std::string> percentDecode(std::string_view in) {
  std::string out;
  for (std::size_t i = 0; i < in.size(); ++i) {
    if (in[i] != '%') {
      out += in[i];
      continue;
    }
    if (i + 2 >= in.size() ||
        !std::isxdigit(static_cast<unsigned char>(in[i + 1])) ||
        !std::isxdigit(static_cast<unsigned char>(in[i + 2])))
      return std::nullopt;
    out += static_cast<char>(
        std::stoi(std::string(in.substr(i + 1, 2)), nullptr, 16));
    i += 2;
  }
  return out;
}

// A regular file under `root` named by `rel` (slash-separated), or nothing.
// Empty, `.` and `..` segments and segments that start with a dot are refused,
// and the resolved file must stay under root after symlinks.
std::optional<fs::path> confined(const fs::path &root, const std::string &rel) {
  if (rel.empty() || rel.find('\0') != std::string::npos ||
      rel.find('\\') != std::string::npos)
    return std::nullopt;
  fs::path p = root;
  std::size_t start = 0;
  while (start <= rel.size()) {
    const std::size_t end = std::min(rel.find('/', start), rel.size());
    const std::string seg = rel.substr(start, end - start);
    if (seg.empty() || seg[0] == '.')
      return std::nullopt;
    p /= seg;
    start = end + 1;
  }
  std::error_code ec;
  const fs::path canon = fs::canonical(p, ec);
  if (ec || !fs::is_regular_file(canon, ec))
    return std::nullopt;
  const auto rootStr = root.string() + "/";
  if (canon.string().compare(0, rootStr.size(), rootStr) != 0)
    return std::nullopt;
  return canon;
}

bool sendAll(int fd, std::string_view data) {
  while (!data.empty()) {
    const ssize_t n = ::send(fd, data.data(), data.size(), 0);
    if (n < 0 && errno == EINTR)
      continue;
    if (n <= 0)
      return false;
    data.remove_prefix(static_cast<std::size_t>(n));
  }
  return true;
}

std::string headers(int status, const char *reason, const std::string &type,
                    std::optional<std::uintmax_t> length,
                    const std::string &extra = {}) {
  std::string h = "HTTP/1.1 " + std::to_string(status) + " " + reason + "\r\n";
  h += "Content-Type: " + type + "\r\n";
  if (length)
    h += "Content-Length: " + std::to_string(*length) + "\r\n";
  // SharedArrayBuffer for the Script Workers needs a cross-origin isolated
  // page.
  h += "Cross-Origin-Opener-Policy: same-origin\r\n"
       "Cross-Origin-Embedder-Policy: require-corp\r\n"
       "Cross-Origin-Resource-Policy: same-origin\r\n"
       "X-Content-Type-Options: nosniff\r\n"
       "Cache-Control: no-store\r\n";
  h += extra;
  h += "\r\n";
  return h;
}

void sendError(int fd, int status, const char *reason) {
  const std::string body = std::to_string(status) + " " + reason + "\n";
  sendAll(fd, headers(status, reason, "text/plain; charset=utf-8", body.size(),
                      "Connection: close\r\n") +
                  body);
}

void sendFile(int fd, const fs::path &file, bool head) {
  std::ifstream in(file, std::ios::binary);
  std::error_code ec;
  const auto size = fs::file_size(file, ec);
  if (!in || ec)
    return sendError(fd, 404, "Not Found");
  std::string extra = "Connection: close\r\n";
  // The Script Worker's sandbox refuses to run without this policy (ADR-0111).
  if (file.filename() == "x3d-script-worker.js")
    extra += "Content-Security-Policy: default-src 'none'; script-src blob:; "
             "worker-src 'none'\r\n";
  if (!sendAll(fd, headers(200, "OK", contentType(file), size, extra)) || head)
    return;
  std::array<char, 64 * 1024> buf{};
  while (in) {
    in.read(buf.data(), buf.size());
    if (in.gcount() > 0 &&
        !sendAll(fd, std::string_view(buf.data(),
                                      static_cast<std::size_t>(in.gcount()))))
      return;
  }
}

// Files under the scene's folder with their modification times and sizes.
using Snapshot =
    std::map<std::string, std::pair<fs::file_time_type, std::uintmax_t>>;

Snapshot snapshot(const fs::path &root, const fs::path &scene) {
  Snapshot snap;
  std::error_code ec;
  // The scene itself first: the file limit below must not hide its saves.
  const auto st = fs::last_write_time(scene, ec);
  if (!ec) {
    const auto ss = fs::file_size(scene, ec);
    if (!ec)
      snap[scene.string()] = {st, ss};
  }
  ec.clear();
  fs::recursive_directory_iterator it(
      root, fs::directory_options::skip_permission_denied, ec),
      end;
  for (; !ec && it != end && snap.size() < kMaxWatchedFiles; it.increment(ec)) {
    const std::string name = it->path().filename().string();
    if (!name.empty() && name[0] == '.') {
      if (it->is_directory(ec))
        it.disable_recursion_pending();
      continue;
    }
    if (it.depth() >= kWatchDepth)
      it.disable_recursion_pending();
    std::error_code fe;
    if (!it->is_regular_file(fe))
      continue;
    const auto t = it->last_write_time(fe);
    const auto s = it->file_size(fe);
    if (!fe)
      snap[it->path().string()] = {t, s};
  }
  return snap;
}

// The first changed, added or removed file between two snapshots.
std::optional<std::string> changed(const Snapshot &a, const Snapshot &b) {
  for (const auto &[path, v] : b) {
    const auto it = a.find(path);
    if (it == a.end() || it->second != v)
      return path;
  }
  for (const auto &[path, v] : a)
    if (!b.count(path))
      return path;
  return std::nullopt;
}

std::string sseEvent(const std::string &name, const std::string &data) {
  std::string out = "event: " + name + "\n";
  std::istringstream lines(data);
  for (std::string line; std::getline(lines, line);)
    out += "data: " + line + "\n";
  return out + "\n";
}

std::string jsonString(const std::string &s) {
  std::string out = "\"";
  for (const unsigned char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += static_cast<char>(c);
    } else if (c < 0x20) {
      char buf[8];
      std::snprintf(buf, sizeof buf, "\\u%04x", c);
      out += buf;
    } else {
      out += static_cast<char>(c);
    }
  }
  return out + "\"";
}

struct Client {
  int fd;
  std::string request;
  bool events = false; // an open Server-Sent Events stream
};

// A request line and its headers (keys lower-cased, values trimmed).
struct Head {
  std::string method, target;
  std::map<std::string, std::string> fields;
  std::string field(const std::string &key) const {
    const auto it = fields.find(key);
    return it == fields.end() ? std::string() : it->second;
  }
};

Head parseHead(std::string_view text) {
  Head h;
  std::istringstream req{std::string(text)};
  std::string versionTok;
  req >> h.method >> h.target >> versionTok;
  for (std::string line; std::getline(req, line);) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    const auto colon = line.find(':');
    if (colon == std::string::npos)
      continue;
    std::string key = line.substr(0, colon);
    std::transform(key.begin(), key.end(), key.begin(),
                   [](unsigned char ch) { return std::tolower(ch); });
    std::string value = line.substr(colon + 1);
    value.erase(0, value.find_first_not_of(" \t"));
    value.erase(value.find_last_not_of(" \t") + 1);
    h.fields[key] = value;
  }
  return h;
}

// The Content-Length of a request head: 0 when absent, nothing when malformed.
std::optional<std::size_t> contentLength(const Head &h) {
  const std::string v = h.field("content-length");
  if (v.empty())
    return h.fields.count("content-length") ? std::nullopt
                                            : std::optional<std::size_t>(0);
  if (v.size() > 12 || !std::all_of(v.begin(), v.end(), [](unsigned char ch) {
        return std::isdigit(ch);
      }))
    return std::nullopt;
  return static_cast<std::size_t>(std::stoull(v));
}

// The encodings the page writes back, by scene file extension.
bool editableScene(const fs::path &scene) {
  std::string ext = scene.extension().string();
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return ext == ".x3d" || ext == ".x3dv" || ext == ".json";
}

// Replace `target` with `body`: write a hidden file beside it, keep the
// target's permissions, then rename over it, so the watcher and other readers
// never see a half-written scene.
bool writeAtomically(const fs::path &target, std::string_view body,
                     std::string &error) {
  const fs::path tmp =
      target.parent_path() / (".x3d-view-save-" + std::to_string(::getpid()));
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out.write(body.data(), static_cast<std::streamsize>(body.size()));
    out.close();
    if (!out) {
      std::error_code ec;
      fs::remove(tmp, ec);
      error = "cannot write " + tmp.string();
      return false;
    }
  }
  std::error_code ec;
  const auto perms = fs::status(target, ec).permissions();
  if (!ec)
    fs::permissions(tmp, perms, ec);
  fs::rename(tmp, target, ec);
  if (ec) {
    error = "cannot replace " + target.string() + ": " + ec.message();
    fs::remove(tmp, ec);
    return false;
  }
  return true;
}

void openBrowser(const std::string &url) {
#ifdef __APPLE__
  const char *opener = "open";
#else
  const char *opener = "xdg-open";
#endif
  std::string a0 = opener, a1 = url;
  char *argv[] = {a0.data(), a1.data(), nullptr};
  pid_t pid = 0;
  if (posix_spawnp(&pid, opener, nullptr, nullptr, argv, environ) != 0)
    std::cerr << "note: could not start " << opener << "; open " << url
              << " yourself\n";
}

} // namespace

int x3d::view::run(const std::vector<std::string> &args,
                   const ReportFn &report) {
  std::string scenePath, siteOption;
  int port = 8040;
  bool open = false, edit = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string &a = args[i];
    if (a == "--help" || a == "-h") {
      std::cout << kUsage;
      return 0;
    }
  }
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string &a = args[i];
    if (a == "--port" && i + 1 < args.size()) {
      try {
        std::size_t used = 0;
        port = std::stoi(args[++i], &used);
        if (used != args[i].size() || port < 0 || port > 65535)
          throw std::out_of_range("port");
      } catch (const std::exception &) {
        std::cerr << "error: --port must be an integer in 0..65535\n";
        return 1;
      }
    } else if (a == "--site" && i + 1 < args.size()) {
      siteOption = args[++i];
    } else if (a == "--open") {
      open = true;
    } else if (a == "--edit") {
      edit = true;
    } else if (!a.empty() && a[0] == '-') {
      std::cerr << "error: unknown or incomplete option: " << a << "\n"
                << kUsage;
      return 1;
    } else if (scenePath.empty()) {
      scenePath = a;
    } else {
      std::cerr << "error: unexpected argument: " << a << "\n" << kUsage;
      return 1;
    }
  }
  if (scenePath.empty()) {
    std::cerr << "error: missing scene file\n" << kUsage;
    return 1;
  }

  std::error_code ec;
  const fs::path scene = fs::canonical(scenePath, ec);
  if (ec || !fs::is_regular_file(scene, ec)) {
    std::cerr << "error: cannot read '" << scenePath << "'\n";
    return 2;
  }
  const fs::path sceneDir = scene.parent_path();
  const std::string sceneName = scene.filename().string();
  if (edit && !editableScene(scene)) {
    std::cerr << "error: --edit saves .x3d, .x3dv and .json scenes only\n";
    return 1;
  }

  std::vector<std::string> tried;
  const auto site = findSite(siteOption, tried);
  if (!site) {
    std::cerr << "error: no browser viewer found (a folder holding " << kPage << " and " << kPageRuntime
              << "). Looked in:\n";
    for (const auto &t : tried)
      std::cerr << "  " << t << "\n";
    std::cerr << "Build it in the x3d-cpp checkout with 'mise run web' (needs "
                 "emsdk). Then run\n"
                 "'cmake --install' again to add it to an install, or pass "
                 "--site build-web/site.\n";
    return 1;
  }

  const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
  if (listener < 0) {
    std::cerr << "error: socket: " << std::strerror(errno) << "\n";
    return 2;
  }
  const int one = 1;
  ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons(static_cast<uint16_t>(port));
  if (::bind(listener, reinterpret_cast<sockaddr *>(&addr), sizeof addr) != 0 ||
      ::listen(listener, 16) != 0) {
    std::cerr << "error: cannot listen on 127.0.0.1:" << port << ": "
              << std::strerror(errno)
              << (errno == EADDRINUSE ? " (pass --port 0 for a free port)" : "")
              << "\n";
    ::close(listener);
    return 2;
  }
  socklen_t len = sizeof addr;
  ::getsockname(listener, reinterpret_cast<sockaddr *>(&addr), &len);
  port = ntohs(addr.sin_port);
  const std::string origin = "127.0.0.1:" + std::to_string(port);
  const std::string url = "http://" + origin + "/";

  ::signal(SIGPIPE, SIG_IGN);
  ::signal(SIGINT, onSignal);
  ::signal(SIGTERM, onSignal);

  std::cout << "x3d view: " << url << "  (" << sceneName
            << (edit ? ", editable" : "") << "; site " << site->string()
            << "; Ctrl-C stops)" << std::endl;
  if (open) {
    ::signal(SIGCHLD, SIG_IGN); // reap the opener
    openBrowser(url);
  }

  unsigned version = 1;
  std::string state; // the last "world" event's data
  auto makeState = [&] {
    state = "{\"version\": " + std::to_string(version) +
            ", \"scene\": " + jsonString("/scene/" + sceneName) +
            ", \"name\": " + jsonString(sceneName) +
            ", \"editable\": " + (edit ? "true" : "false") +
            ", \"report\": " + report(scene.string()) + "}";
  };
  makeState();
  Snapshot watched = snapshot(sceneDir, scene);
  if (watched.size() >= kMaxWatchedFiles)
    std::cout << "note: " << sceneDir.string() << " holds more than "
              << kMaxWatchedFiles << " files; changes to some of them will not "
              << "reload the page. Keep the scene in a folder of its own."
              << std::endl;
  Snapshot pending = watched;
  auto nextWatch = std::chrono::steady_clock::now() + kWatchInterval;
  auto nextPing = std::chrono::steady_clock::now() + kPingInterval;

  std::vector<Client> clients;
  auto drop = [&](std::size_t i) {
    ::close(clients[i].fd);
    clients.erase(clients.begin() + static_cast<std::ptrdiff_t>(i));
  };

  // Answer one complete request (head plus body); true keeps the connection
  // (an event stream).
  auto respond = [&](Client &c, const Head &head,
                     std::string_view body) -> bool {
    const std::string &method = head.method;
    std::string target = head.target;
    const std::string host = head.field("host");
    const std::string localhost = "localhost:" + std::to_string(port);
    // A page on another origin that resolves to 127.0.0.1 sends its own Host.
    if (host != origin && host != localhost) {
      sendError(c.fd, 403, "Forbidden");
      return false;
    }
    if (method == "PUT" &&
        target.substr(0, target.find_first_of("?#")) == "/x3d-view/scene") {
      // Only this server's own page may save: browsers send Origin on every
      // PUT, and a page elsewhere cannot add the custom header without a
      // preflight this server refuses.
      const std::string from = head.field("origin");
      if (!edit ||
          (from != "http://" + origin && from != "http://" + localhost) ||
          head.field("x3d-view-save") != "1") {
        sendError(c.fd, 403, "Forbidden");
        return false;
      }
      std::string error;
      if (!writeAtomically(scene, body, error)) {
        std::cerr << "error: " << error << std::endl;
        sendError(c.fd, 500, "Internal Server Error");
        return false;
      }
      std::cout << "saved: " << sceneName << " (" << body.size() << " bytes)"
                << std::endl;
      const std::string reply =
          "{\"bytes\": " + std::to_string(body.size()) + "}\n";
      sendAll(c.fd, headers(200, "OK", "application/json", reply.size(),
                            "Connection: close\r\n") +
                        reply);
      return false;
    }
    if (method != "GET" && method != "HEAD") {
      sendError(c.fd, 405, "Method Not Allowed");
      return false;
    }
    target = target.substr(0, target.find_first_of("?#"));
    const auto path = percentDecode(target);
    if (!path || path->empty() || (*path)[0] != '/') {
      sendError(c.fd, 400, "Bad Request");
      return false;
    }
    if (*path == "/x3d-view/events") {
      const std::string h =
          headers(200, "OK", "text/event-stream", std::nullopt);
      if (!sendAll(c.fd, h + sseEvent("world", state)))
        return false;
      c.events = true;
      return true;
    }
    std::optional<fs::path> file;
    if (*path == "/")
      file = confined(*site, kPage);
    else if (path->rfind("/scene/", 0) == 0)
      file = confined(sceneDir, path->substr(7));
    else
      file = confined(*site, path->substr(1));
    if (!file) {
      sendError(c.fd, 404, "Not Found");
      return false;
    }
    sendFile(c.fd, *file, method == "HEAD");
    return false;
  };

  while (!gStop) {
    std::vector<pollfd> fds;
    fds.push_back({listener, POLLIN, 0});
    for (const Client &c : clients)
      fds.push_back({c.fd, POLLIN, 0});
    const int ready = ::poll(fds.data(), fds.size(),
                             static_cast<int>(kWatchInterval.count()));
    if (ready < 0 && errno != EINTR) {
      std::cerr << "error: poll: " << std::strerror(errno) << "\n";
      break;
    }
    // Existing clients first, newest last, so indexes stay valid while
    // dropping.
    for (std::size_t k = fds.size(); k-- > 1;) {
      if (!fds[k].revents)
        continue;
      const std::size_t i = k - 1;
      Client &c = clients[i];
      char buf[64 * 1024];
      const ssize_t n = ::recv(c.fd, buf, sizeof buf, 0);
      if (n <= 0 ||
          c.events) { // an event stream sends nothing; data or EOF ends it
        drop(i);
        continue;
      }
      c.request.append(buf, static_cast<std::size_t>(n));
      const std::size_t end = c.request.find("\r\n\r\n");
      if (end == std::string::npos ? c.request.size() > kMaxRequestBytes
                                   : end + 4 > kMaxRequestBytes) {
        sendError(c.fd, 431, "Request Header Fields Too Large");
        drop(i);
        continue;
      }
      if (end == std::string::npos)
        continue;
      const Head head = parseHead(std::string_view(c.request).substr(0, end));
      const auto length = contentLength(head);
      if (!length) {
        sendError(c.fd, 400, "Bad Request");
        drop(i);
      } else if (*length > kMaxSaveBytes) {
        sendError(c.fd, 413, "Content Too Large");
        drop(i);
      } else if (c.request.size() >= end + 4 + *length) {
        if (!respond(c, head,
                     std::string_view(c.request).substr(end + 4, *length)))
          drop(i);
      }
    }
    if (fds[0].revents & POLLIN) {
      const int fd = ::accept(listener, nullptr, nullptr);
      if (fd >= 0) {
        if (clients.size() >= kMaxClients) {
          sendError(fd, 503, "Service Unavailable");
          ::close(fd);
        } else {
          clients.push_back({fd, {}, false});
        }
      }
    }
    const auto now = std::chrono::steady_clock::now();
    if (now >= nextWatch) {
      nextWatch = now + kWatchInterval;
      // Reload once a change has held still for one interval, so a save
      // written in several steps (or a file that keeps growing) does not
      // reload the page on every poll.
      Snapshot fresh = snapshot(sceneDir, scene);
      const bool settled = !changed(pending, fresh);
      pending = fresh;
      if (auto what = settled ? changed(watched, fresh) : std::nullopt) {
        watched = std::move(fresh);
        ++version;
        makeState();
        std::cout << "changed: "
                  << fs::path(*what).lexically_relative(sceneDir).string()
                  << " (reload " << version << ")" << std::endl;
        const std::string ev = sseEvent("world", state);
        for (std::size_t i = clients.size(); i-- > 0;)
          if (clients[i].events && !sendAll(clients[i].fd, ev))
            drop(i);
      }
    }
    if (now >= nextPing) {
      nextPing = now + kPingInterval;
      for (std::size_t i = clients.size(); i-- > 0;)
        if (clients[i].events && !sendAll(clients[i].fd, ": ping\n\n"))
          drop(i);
    }
  }
  for (const Client &c : clients)
    ::close(c.fd);
  ::close(listener);
  return 0;
}

#endif
