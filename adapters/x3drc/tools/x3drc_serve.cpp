// x3drc-serve: load a scene, tick it at a fixed rate and serve X3DRC 0.2 over
// WebSocket and/or stdio. SIGUSR1 pauses and resumes the clock; SIGINT and
// SIGTERM stop the server. On Windows, Ctrl+Break pauses and resumes, and
// Ctrl+C or closing the console stops.
#include "FromChars.hpp"
#include "x3drc/server.hpp"
#include "x3drc/transport.hpp"
#include <AssetProtoResolver.hpp>

#include <x3d/sdk.hpp>

#if defined(X3DRC_HAVE_SCRIPT) || defined(X3DRC_HAVE_JAVA)
#include <ScriptSystem.hpp>
#endif
#ifdef X3DRC_HAVE_SCRIPT
#include <QuickJsBackend.hpp>
#endif
#ifdef X3DRC_HAVE_JAVA
#include "../../../tools/install_layout.hpp"
#include "x3drc/script_host.hpp"
#include <io/file/FileResolver.hpp>
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <charconv>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

/// A whole string of decimal digits (no sign, space or suffix), or nothing.
std::optional<unsigned long long> decimal(std::string_view text) {
  unsigned long long value = 0;
  const auto *end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(text.data(), end, value);
  if (text.empty() || text.front() == '-' || ec != std::errc() || ptr != end) return std::nullopt;
  return value;
}

volatile std::sig_atomic_t stopRequested = 0;
volatile std::sig_atomic_t pauseToggles = 0;

void onStop(int) { stopRequested = 1; }
void onPause(int) { pauseToggles = pauseToggles + 1; }

void handleSignals() {
#ifdef _WIN32
  // Runs on a thread of its own; the main loop polls what it sets.
  ::SetConsoleCtrlHandler(
      [](DWORD event) -> BOOL {
        if (event == CTRL_BREAK_EVENT) onPause(0);
        else onStop(0);
        // Windows ends the process as soon as the handler for a closing
        // console returns: give the main loop time to finish.
        if (event != CTRL_BREAK_EVENT && event != CTRL_C_EVENT) ::Sleep(INFINITE);
        return TRUE;
      },
      TRUE);
#else
  std::signal(SIGINT, onStop);
  std::signal(SIGTERM, onStop);
  std::signal(SIGUSR1, onPause);
  std::signal(SIGPIPE, SIG_IGN);
#endif
}

void usage(std::ostream &out) {
  out << "usage: x3drc-serve SCENE [options]\n"
         "  --policy FILE        tokens, exposed surface, origins and hosts (JSON)\n"
         "  --listen HOST:PORT   serve WebSocket at ws://HOST:PORT/x3drc (port 0: any)\n"
         "  --allow-remote       allow a non-loopback --listen host (put TLS in front)\n"
         "  --stdio              serve one session on stdin/stdout\n"
         "  --stdio-role ROLE    role of the stdio session (default: the policy's, else operator)\n"
         "  --rate HZ            ticks per second (default 60)\n"
         "  --paused             start with the clock stopped (SIGUSR1 toggles, or\n"
         "                       Ctrl+Break on Windows)\n"
         "  --audit FILE         append the audit log to FILE ('-' for stderr)\n"
         "  --console FILE       serve FILE (the browser console) at http://HOST:PORT/\n"
         "  --java               run Java Scripts (url \"X.class\" or \"java:pkg.X\") in a JVM;\n"
         "                       Script url files are then read from the scene's directory\n"
         "  --java-classpath CP  classes and jars for java: url entries (implies --java)\n"
         "  --limit NAME=VALUE   override a limit (maxMessageBytes, maxQueuedSubmits,\n"
         "                       maxQueuedSubmitBytes, maxOps, maxSelectedFields, maxSessions,\n"
         "                       softOutgoingBytes, hardOutgoingBytes, preHelloBytes,\n"
         "                       maxInboundBytes, helloTimeoutMs, queryPageMax,\n"
         "                       maxEdits, maxEditTextBytes, maxEditNodes,\n"
         "                       maxEditPlacements, maxClientNodes, maxClientBytes,\n"
         "                       maxClientRoutes, maxClientPlacements,\n"
         "                       serviceBudgetMs)\n"
         "  --help               print this and exit\n";
}

/// A command line that cannot be run: one line that says why.
int misuse(const std::string &why) {
  std::cerr << "x3drc-serve: " << why << "\nSee x3drc-serve --help.\n";
  return 2;
}

} // namespace

int main(int argc, char **argv) {
  namespace rc = x3d::x3drc;
  std::string scenePath, policyPath, listen, auditPath, consolePath;
  std::vector<std::pair<std::string, std::string>> limits;
  bool stdio = false, allowRemote = false, paused = false, java = false;
  std::string javaClasspath;
  std::optional<rc::Role> stdioRole;
  double rate = 60;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 >= argc) throw std::runtime_error(a + " needs a value");
      return argv[++i];
    };
    try {
      if (a == "--policy") policyPath = next();
      else if (a == "--listen") listen = next();
      else if (a == "--allow-remote") allowRemote = true;
      else if (a == "--stdio") stdio = true;
      else if (a == "--stdio-role") {
        const auto r = next();
        stdioRole = rc::roleFromName(r);
        if (!stdioRole)
          throw std::runtime_error("unknown role " + r + "; the roles are observer, operator, editor and admin");
      } else if (a == "--rate") {
        // The whole argument is the number; the bounds keep the tick period
        // within what the clock's duration type holds.
        const auto text = next();
        const auto r = x3d::codec::fromChars(text.data(), text.data() + text.size(), rate);
        if (r.ec != std::errc{} || r.ptr != text.data() + text.size() || !(rate >= 0.001 && rate <= 1000))
          throw std::runtime_error("--rate takes ticks per second from 0.001 to 1000");
      }
      else if (a == "--paused") paused = true;
      else if (a == "--audit") auditPath = next();
      else if (a == "--console") consolePath = next();
      else if (a == "--java") java = true;
      else if (a == "--java-classpath") {
        javaClasspath = next();
        java = true;
      }
      else if (a == "--limit") {
        const auto kv = next();
        const auto eq = kv.find('=');
        if (eq == std::string::npos) throw std::runtime_error("--limit is NAME=VALUE");
        limits.emplace_back(kv.substr(0, eq), kv.substr(eq + 1));
      }
      else if (a == "--help" || a == "-h") {
        usage(std::cout);
        return 0;
      }
      else if (!a.empty() && a[0] == '-') throw std::runtime_error("unknown option " + a);
      else if (scenePath.empty()) scenePath = a;
      else throw std::runtime_error("one scene only");
    } catch (const std::exception &e) {
      return misuse(e.what());
    }
  }
  if (argc == 1) {
    usage(std::cerr);
    return 2;
  }
  if (scenePath.empty()) return misuse("no SCENE given");
  if (!stdio && listen.empty()) return misuse("give --listen HOST:PORT, --stdio or both");
  std::string listenHost;
  std::uint16_t listenPort = 0;
  if (!listen.empty()) {
    const auto colon = listen.rfind(':');
    if (colon == std::string::npos) return misuse("--listen is HOST:PORT");
    const auto port = decimal(std::string_view(listen).substr(colon + 1));
    if (!port || *port > 65535) return misuse("--listen port must be a number from 0 to 65535");
    listenHost = listen.substr(0, colon);
    listenPort = static_cast<std::uint16_t>(*port);
  }
#ifndef X3DRC_HAVE_JAVA
  if (java) {
    std::cerr << "x3drc-serve: built without the Java Script host (needs a JDK 17+ at configure time)\n";
    return 2;
  }
#endif

  rc::ServerOptions options;
  options.serverVersion = X3DRC_SERVER_VERSION;
  try {
    if (!policyPath.empty()) options.policy = rc::Policy::load(policyPath);
  } catch (const std::exception &e) {
    std::cerr << "x3drc-serve: " << e.what() << "\n";
    return 2;
  }
  for (const auto &[name, text] : limits) {
    const auto parsed = decimal(text);
    if (!parsed || *parsed > std::numeric_limits<std::size_t>::max()) {
      std::cerr << "x3drc-serve: --limit " << name << " needs a non-negative number\n";
      return 2;
    }
    const auto value = static_cast<std::size_t>(*parsed);
    auto &l = options.limits;
    if (name == "maxMessageBytes") l.maxMessageBytes = value;
    else if (name == "maxQueuedSubmits") l.maxQueuedSubmits = value;
    else if (name == "maxQueuedSubmitBytes") l.maxQueuedSubmitBytes = value;
    else if (name == "maxOps") l.maxOps = value;
    else if (name == "maxSelectedFields") l.maxSelectedFields = value;
    else if (name == "maxSessions") l.maxSessions = value;
    else if (name == "softOutgoingBytes") l.softOutgoingBytes = value;
    else if (name == "hardOutgoingBytes") l.hardOutgoingBytes = value;
    else if (name == "preHelloBytes") l.preHelloBytes = value;
    else if (name == "maxInboundBytes") l.maxInboundBytes = value;
    else if (name == "helloTimeoutMs") l.helloTimeout = std::chrono::milliseconds(value);
    else if (name == "queryPageMax") l.queryPageMax = value;
    else if (name == "maxEdits") l.maxEdits = value;
    else if (name == "maxEditTextBytes") l.maxEditTextBytes = value;
    else if (name == "maxEditNodes") l.maxEditNodes = value;
    else if (name == "maxEditPlacements") l.maxEditPlacements = value;
    else if (name == "maxClientNodes") l.maxClientNodes = value;
    else if (name == "maxClientBytes") l.maxClientBytes = value;
    else if (name == "maxClientRoutes") l.maxClientRoutes = value;
    else if (name == "maxClientPlacements") l.maxClientPlacements = value;
    else if (name == "serviceBudgetMs") l.serviceBudget = std::chrono::milliseconds(value);
    else {
      return misuse("unknown limit " + name);
    }
  }
  std::string consolePage;
  if (!consolePath.empty()) {
    std::ifstream in(consolePath, std::ios::binary);
    if (!in) {
      std::cerr << "x3drc-serve: cannot open " << consolePath << "\n";
      return 2;
    }
    consolePage.assign(std::istreambuf_iterator<char>(in), {});
  }
  std::unique_ptr<std::ofstream> auditFile;
  if (auditPath == "-") {
    options.audit = [](const std::string &line) { std::cerr << "x3drc " << line << "\n"; };
  } else if (!auditPath.empty()) {
    auditFile = std::make_unique<std::ofstream>(auditPath, std::ios::app);
    if (!*auditFile) {
      std::cerr << "x3drc-serve: cannot open " << auditPath << "\n";
      return 2;
    }
    options.audit = [f = auditFile.get()](const std::string &line) { *f << line << std::endl; };
  }

  auto loaded = x3d::sdk::loadFile(scenePath);
  if (!loaded.ok()) {
    std::cerr << "x3drc-serve: " << x3d::sdk::loadStatusName(loaded.status) << ": " << loaded.message << "\n";
    return 1;
  }
  x3d::sdk::SessionOptions sessionOptions;
  sessionOptions.baseUrl = std::filesystem::absolute(scenePath).parent_path().string() + "/";
  auto session = x3d::sdk::RuntimeSession::create(std::move(loaded.document), sessionOptions);
#if defined(X3DRC_HAVE_SCRIPT) || defined(X3DRC_HAVE_JAVA)
  {
    // Each Script runs on the engine that loads the first usable entry of its url.
    std::vector<std::shared_ptr<x3d::runtime::ScriptEngine>> engines;
    x3d::runtime::extract::AssetResolver resolver;
#ifdef X3DRC_HAVE_SCRIPT
    engines.push_back(std::make_shared<x3d::runtime::QuickJsBackend>());
#endif
#ifdef X3DRC_HAVE_JAVA
    if (java) {
      resolver = x3d::runtime::io::file::makeFileResolver(sessionOptions.baseUrl);
      rc::ScriptHostOptions host;
      host.command = rc::javaHostCommand({x3d::tools::javaHostJar(X3DRC_JAVA_HOST_JAR), javaClasspath});
      host.scene = &session->scene();
      host.document = &session->document();
      host.resolver = resolver;
      host.log = [](const std::string &line) { std::cerr << "x3drc-serve: " << line << "\n"; };
      engines.push_back(std::make_shared<rc::ProxyScriptEngine>(std::move(host)));
    }
#endif
    if (!engines.empty()) {
      auto scripts = std::make_shared<x3d::runtime::ScriptSystem>(engines.front(), "x3drc-serve", "4.0", resolver);
      for (std::size_t i = 1; i < engines.size(); ++i) scripts->addEngine(engines[i]);
      scripts->setScene(&session->scene());
      scripts->setDocument(&session->document());
      if (resolver) scripts->setProtoResolver(x3d::codec::protoResolverFrom(resolver));
      scripts->setSceneFactory(x3d::codec::makeStringSceneFactory());
      x3d::runtime::ScriptSystem::attachTo(scripts, session->scene(), session->context());
    }
  }
#endif

  // The server checks the policy's expose rules against the loaded scene.
  std::unique_ptr<rc::Server> checked;
  try {
    checked = std::make_unique<rc::Server>(*session, options);
  } catch (const std::exception &e) {
    std::cerr << "x3drc-serve: " << e.what() << "\n";
    return 2;
  }
  rc::Server &server = *checked;
  {
    // Observers and operators see only what the policy exposes: say so when
    // that is nothing, since such a session finds an empty scene.
    const auto limited = [](rc::Role role) { return role < rc::Role::Editor; };
    bool any = stdio && limited(stdioRole.value_or(options.policy.stdioRole));
    if (!listen.empty())
      for (const auto &[token, role] : options.policy.tokens) any = any || limited(role);
    if (any && options.policy.expose.empty())
      std::cerr << "x3drc-serve: the policy exposes nothing, so an observer or operator session sees no nodes "
                   "(see --policy)"
                << std::endl;
  }
  std::unique_ptr<rc::WebSocketListener> ws;
  std::unique_ptr<rc::StdioTransport> io;
  try {
    if (!listen.empty()) {
      rc::WebSocketOptions wo;
      wo.host = listenHost;
      if (wo.host.size() > 2 && wo.host.front() == '[' && wo.host.back() == ']')
        wo.host = wo.host.substr(1, wo.host.size() - 2);
      wo.port = listenPort;
      wo.allowRemote = allowRemote;
      wo.maxMessageBytes = options.limits.maxMessageBytes;
      wo.consolePage = consolePage;
      ws = std::make_unique<rc::WebSocketListener>(server, options.policy, wo);
      std::cerr << "x3drc-serve: listening on ws://" << listenHost << ":" << ws->port()
                << "/x3drc" << std::endl;
      if (options.policy.tokens.empty())
        std::cerr << "x3drc-serve: the policy has no tokens, so no WebSocket client can log in (see --policy)"
                  << std::endl;
      if (!consolePage.empty())
        std::cerr << "x3drc-serve: console at http://" << listenHost << ":" << ws->port() << "/"
                  << std::endl;
    }
    if (stdio)
      io = std::make_unique<rc::StdioTransport>(server, stdioRole.value_or(options.policy.stdioRole), 0, 1,
                                                options.limits.maxMessageBytes);
  } catch (const std::exception &e) {
    std::cerr << "x3drc-serve: " << e.what() << "\n";
    return 1;
  }

  handleSignals();

  using Clock = std::chrono::steady_clock;
  const auto period = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / rate));
  const auto start = Clock::now();
  auto next = start;
  int seenToggles = 0;
  double sceneTime = 0;
  auto lastAdvance = start;
  while (!stopRequested) {
    if (pauseToggles != seenToggles) {
      paused = (pauseToggles - seenToggles) % 2 ? !paused : paused;
      seenToggles = pauseToggles;
      lastAdvance = Clock::now();
      next = lastAdvance;
    }
    if (io && io->finished()) break;
    const auto now = Clock::now();
    if (!paused && now >= next) {
      // Scene time runs only while the clock does, so a pause holds it.
      sceneTime += std::chrono::duration<double>(now - lastAdvance).count();
      lastAdvance = now;
      try {
        server.tick(sceneTime);
      } catch (const std::exception &e) {
        std::cerr << "x3drc-serve: the world faulted: " << e.what() << "\n";
      }
      next += period;
      if (next < now) next = now + period;
    } else {
      server.waitForWork(paused ? now + std::chrono::milliseconds(100) : next);
      server.service();
    }
  }
  return 0;
}
