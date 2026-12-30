// x3drc-serve: load a scene, tick it at a fixed rate and serve X3DRC 0.2 over
// WebSocket and/or stdio. SIGUSR1 pauses and resumes the clock; SIGINT and
// SIGTERM stop the server. On Windows, Ctrl+Break pauses and resumes, and
// Ctrl+C or closing the console stops.
#include "../../../tools/cli_args.hpp"
#include "../../../tools/cli_report.hpp"
#include "FromChars.hpp"
#include "Picture.hpp"
#include "x3drc/server.hpp"
#include "x3drc/transport.hpp"
#include <AssetProtoResolver.hpp>
#include <io/file/FileResolver.hpp>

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
         "  --policy FILE        who may connect, see, write, edit, look and click (JSON)\n"
         "  --listen HOST:PORT   serve WebSocket at ws://HOST:PORT/x3drc (port 0: any)\n"
         "  --allow-remote       allow a non-loopback --listen host (put TLS in front)\n"
         "  --stdio              serve one session on stdin/stdout\n"
         "  --stdio-role ROLE    role of the stdio session (default: the policy's, else operator)\n"
         "  --rate HZ            ticks per second, 0.001 to 1000 (default 60)\n"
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
         "                       maxPictureSide,\n"
         "                       maxEdits, maxEditTextBytes, maxEditNodes,\n"
         "                       maxEditPlacements, maxClientNodes, maxClientBytes,\n"
         "                       maxClientRoutes, maxClientPlacements,\n"
         "                       serviceBudgetMs)\n"
         "  --help               print this and exit\n"
         "\n"
         "Exit codes: 0 stopped by a signal or by the end of stdin, 1 usage error, 2 a scene,\n"
         "policy or other file that cannot be used, or an address it cannot listen on.\n";
}

/// A command line that cannot be run: one line that says why.
int misuse(const std::string &why) {
  std::cerr << "x3drc-serve: " << why << "\nSee x3drc-serve --help.\n";
  return 1;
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
  const std::vector<std::string> args(argv + 1, argv + argc);
  if (args.empty()) {
    usage(std::cerr);
    return 1;
  }
  x3d::cli::Args a(args);
  if (a.wantsHelp()) {
    usage(std::cout);
    return 0;
  }
  std::string host;
  std::uint16_t port = 0;
  try {
    for (std::string v; a.next();) {
      if (a.value("--policy", policyPath) || a.value("--listen", listen) || a.value("--audit", auditPath) ||
          a.value("--console", consolePath))
        continue;
      if (a.flag("--allow-remote")) allowRemote = true;
      else if (a.flag("--stdio")) stdio = true;
      else if (a.value("--stdio-role", v)) {
        stdioRole = rc::roleFromName(v);
        if (!stdioRole)
          throw x3d::cli::UsageError("unknown role " + v + "; the roles are observer, operator, editor and admin");
      } else if (a.value("--rate", v)) {
        // The bounds keep the tick period within what the clock's duration
        // type holds.
        const auto r = x3d::codec::fromChars(v.data(), v.data() + v.size(), rate);
        if (r.ec != std::errc{} || r.ptr != v.data() + v.size() || !(rate >= 0.001 && rate <= 1000))
          throw x3d::cli::UsageError("--rate takes ticks per second from 0.001 to 1000, not '" + v + "'");
      } else if (a.flag("--paused")) paused = true;
      else if (a.flag("--java") || a.value("--java-classpath", javaClasspath)) java = true;
      else if (a.value("--limit", v)) {
        const auto eq = v.find('=');
        if (eq == std::string::npos) throw x3d::cli::UsageError("--limit takes NAME=VALUE, not '" + v + "'");
        limits.emplace_back(v.substr(0, eq), v.substr(eq + 1));
      } else a.input(scenePath);
    }
    if (!listen.empty()) {
      const auto colon = listen.rfind(':');
      const auto number =
          colon == std::string::npos ? std::nullopt : decimal(std::string_view(listen).substr(colon + 1));
      if (!number || *number > 65535 || colon == 0)
        throw x3d::cli::UsageError("--listen takes HOST:PORT with a port from 0 to 65535, not '" + listen + "'");
      host = listen.substr(0, colon);
      port = static_cast<std::uint16_t>(*number);
    }
  } catch (const x3d::cli::UsageError &e) {
    return misuse(e.what());
  }
  if (scenePath.empty()) return misuse("no SCENE given");
  if (!stdio && listen.empty()) return misuse("give --listen HOST:PORT, --stdio or both");
#ifndef X3DRC_HAVE_JAVA
  if (java) {
    std::cerr << "x3drc-serve: built without the Java Script host (needs a JDK 17+ at configure time)\n";
    return 1;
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
      return misuse("--limit " + name + " takes a whole number, not '" + text + "'");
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
    else if (name == "maxPictureSide") {
      if (value < 1 || value > 8192) return misuse("--limit maxPictureSide takes 1 to 8192, not '" + text + "'");
      l.maxPictureSide = value;
    }
    else if (name == "maxEdits") l.maxEdits = value;
    else if (name == "maxEditTextBytes") l.maxEditTextBytes = value;
    else if (name == "maxEditNodes") l.maxEditNodes = value;
    else if (name == "maxEditPlacements") l.maxEditPlacements = value;
    else if (name == "maxClientNodes") l.maxClientNodes = value;
    else if (name == "maxClientBytes") l.maxClientBytes = value;
    else if (name == "maxClientRoutes") l.maxClientRoutes = value;
    else if (name == "maxClientPlacements") l.maxClientPlacements = value;
    else if (name == "serviceBudgetMs") l.serviceBudget = std::chrono::milliseconds(value);
    else return misuse("unknown limit " + name);
  }
  std::string consolePage;
  if (!consolePath.empty()) {
    std::error_code ec;
    std::ifstream in(consolePath, std::ios::binary);
    if (!in || std::filesystem::is_directory(consolePath, ec)) {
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

  try {
    x3d::cli::requireFile(scenePath);
  } catch (const std::exception &e) {
    std::cerr << "x3drc-serve: " << e.what() << "\n";
    return 2;
  }
  // Read as `x3d run` and `x3d render` do, so that a model an Inline names is there too.
  x3d::sdk::X3DDocument document;
  try {
    document = x3d::sdk::parseFile(scenePath, "", {}, x3d::sdk::localFileProtoResolver, x3d::sdk::meshInlineResolver());
    x3d::cli::printWarnings(document, std::cerr);
    x3d::cli::printRouteWarnings(document.scene, std::cerr);
  } catch (const std::exception &e) {
    std::cerr << "x3drc-serve: failed to parse '" << scenePath << "': " << x3d::cli::printable(e.what()) << "\n";
    return 2;
  }
  x3d::sdk::SessionOptions sessionOptions;
  sessionOptions.baseUrl = std::filesystem::absolute(scenePath).parent_path().string() + "/";
  // What a picture shows can be pressed, and both read the files beside the scene.
  x3d::cpuraster::PictureMaker pictures;
  sessionOptions.interaction.pointingSensors = true;
  sessionOptions.interaction.anchors = true;
  sessionOptions.anchorActivationHandler = [](const x3d::runtime::AnchorActivation &link) {
    std::cerr << "x3drc-serve: an Anchor was pressed; its link is not followed: "
              << x3d::cli::printable(link.url.empty() ? std::string() : link.url.front()) << std::endl;
  };
  sessionOptions.assetResolver = x3d::runtime::io::file::makeFileResolver(sessionOptions.baseUrl);
  pictures.configure(sessionOptions, sessionOptions.baseUrl);
  options.picture = [&pictures](x3d::runtime::RuntimeSession &world, const x3d::runtime::SessionView &view,
                                int width, int height) {
    x3d::cpuraster::PictureOptions size;
    size.width = width;
    size.height = height;
    const auto picture = pictures.draw(world, view, size);
    rc::PictureReply reply{picture.png(), picture.shapes, picture.inView, picture.coverage, picture.reasons, {}};
    for (const auto &url : pictures.takeMissingTextures()) reply.warnings.push_back("texture not loaded: " + url);
    if (picture.truncated) reply.warnings.push_back("the scene is too large to draw whole; the picture lacks a part");
    return reply;
  };
  std::unique_ptr<x3d::sdk::RuntimeSession> session;
  try {
    session = x3d::sdk::RuntimeSession::create(std::move(document), sessionOptions);
  } catch (const std::exception &e) {
    std::cerr << "x3drc-serve: cannot run '" << scenePath << "': " << x3d::cli::printable(e.what()) << "\n";
    return 2;
  }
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
      wo.host = host;
      if (wo.host.size() > 2 && wo.host.front() == '[' && wo.host.back() == ']')
        wo.host = wo.host.substr(1, wo.host.size() - 2);
      wo.port = port;
      wo.allowRemote = allowRemote;
      wo.maxMessageBytes = options.limits.maxMessageBytes;
      wo.consolePage = consolePage;
      ws = std::make_unique<rc::WebSocketListener>(server, options.policy, wo);
      std::cerr << "x3drc-serve: listening on ws://" << host << ":" << ws->port() << "/x3drc" << std::endl;
      if (options.policy.tokens.empty())
        std::cerr << "x3drc-serve: the policy has no tokens, so no WebSocket client can log in (see --policy)"
                  << std::endl;
      if (!consolePage.empty())
        std::cerr << "x3drc-serve: console at http://" << host << ":" << ws->port() << "/"
                  << std::endl;
    }
    if (stdio)
      io = std::make_unique<rc::StdioTransport>(server, stdioRole.value_or(options.policy.stdioRole), 0, 1,
                                                options.limits.maxMessageBytes);
  } catch (const std::exception &e) {
    std::cerr << "x3drc-serve: " << e.what() << "\n";
    return 2;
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
