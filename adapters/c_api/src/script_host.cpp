#include "c_api_internal.hpp"

#include "ImportInlineResolver.hpp"
#include "io/file/FileResolver.hpp"

#if defined(X3D_C_SCRIPT_HOST)
#include "x3drc/script_host.hpp"
#endif
#if defined(X3D_C_SCRIPT_QUICKJS)
#include "QuickJsBackend.hpp"
#elif defined(X3D_C_SCRIPT_DUKTAPE)
#include "EcmaScriptBackend.hpp"
#endif

#include <chrono>
#include <cstring>

using namespace x3d::c_api;

// One replaceWorld request, valid during the browser handler.
struct x3d_world {
  const runtime::BrowserRequest *request;
  const x3d_session *session;
};

namespace {

void notifyBrowserRequest(x3d_session &session, const runtime::BrowserRequest &request) {
  std::vector<x3d_string> urls, parameters;
  for (const auto &url : request.url) urls.push_back({url.data(), url.size()});
  for (const auto &p : request.parameter) parameters.push_back({p.data(), p.size()});
  const x3d_node *script = nullptr;
  if (request.script && !request.script->getDEF().empty())
    if (auto node = session.runtime->scene().resolve(request.script->getDEF());
        node.get() == request.script)
      script = handleFor(session, node);
  const bool replace = request.kind == runtime::BrowserRequest::Kind::ReplaceWorld;
  const x3d_world world{&request, &session};
  const x3d_browser_request view{
      static_cast<x3d_browser_request_kind>(replace ? X3D_BROWSER_REPLACE_WORLD : X3D_BROWSER_LOAD_URL),
      script, urls.data(), urls.size(), parameters.data(), parameters.size(),
      request.baseUrl.c_str(), replace ? &world : nullptr};
  session.browserHandler(session.browserUser, &view);
}

#if defined(X3D_C_SCRIPT_HOST)
// x3d_script_host as the byte link of one external Script host. The session
// counts as inside a hook while a callback runs, so it cannot call back in.
class CallbackScriptLink final : public x3d::x3drc::ScriptHostLink {
public:
  CallbackScriptLink(const x3d_script_host &host, x3d_session *state) : host_(host), state_(state) {}
  ~CallbackScriptLink() override { close(true); }

  bool open(std::string &error) override {
    const bool ok = hook([&] { return host_.open(host_.user, &link_) == 0; });
    if (!ok) error = "the host did not start";
    open_ = ok;
    return ok;
  }
  Io write(std::string_view bytes, Clock::time_point deadline) override {
    if (!open_) return Io::Closed;
    return io(hook([&] { return host_.write(host_.user, link_, reinterpret_cast<const uint8_t *>(bytes.data()), bytes.size(),
                                       ms(deadline)); }));
  }
  Io read(std::string &into, Clock::time_point deadline) override {
    if (!open_) return Io::Closed;
    uint8_t buffer[65536];
    std::size_t size = 0;
    const auto status =
        hook([&] { return host_.read(host_.user, link_, buffer, sizeof buffer, &size, ms(deadline)); });
    if (status != X3D_SCRIPT_IO_OK) return io(status);
    if (size == 0) return Io::Timeout;
    into.append(reinterpret_cast<const char *>(buffer), std::min(size, sizeof buffer));
    return Io::Ok;
  }
  std::string close(bool kill) override {
    if (open_) {
      open_ = false;
      hook([&] {
        host_.close(host_.user, link_, kill ? 1 : 0);
        return 0;
      });
    }
    return {};
  }

private:
  static double ms(Clock::time_point deadline) {
    if (deadline == Clock::time_point::max()) return -1;
    const auto left = std::chrono::duration<double, std::milli>(deadline - Clock::now()).count();
    return left > 0 ? left : 0;
  }
  static Io io(x3d_script_io status) {
    switch (status) {
    case X3D_SCRIPT_IO_OK: return Io::Ok;
    case X3D_SCRIPT_IO_TIMEOUT: return Io::Timeout;
    case X3D_SCRIPT_IO_BROKEN: return Io::Broken;
    default: return Io::Closed;
    }
  }
  template <class F> auto hook(F &&f) -> decltype(f()) {
    const bool outer = std::exchange(state_->inHook, true);
    struct Restore {
      bool &flag;
      bool value;
      ~Restore() { flag = value; }
    } restore{state_->inHook, outer};
    return f();
  }

  x3d_script_host host_;
  x3d_session *state_;
  std::uint64_t link_ = 0;
  bool open_ = false;
};
#endif

} // namespace

namespace x3d::c_api {

const char *scriptEngineName() noexcept {
#if defined(X3D_C_SCRIPT_QUICKJS)
  return "quickjs";
#elif defined(X3D_C_SCRIPT_DUKTAPE)
  return "duktape";
#else
  return nullptr;
#endif
}

std::shared_ptr<runtime::ScriptEngine> makeScriptEngine() {
#if defined(X3D_C_SCRIPT_QUICKJS)
  return std::make_shared<runtime::QuickJsBackend>();
#elif defined(X3D_C_SCRIPT_DUKTAPE)
  return std::make_shared<runtime::EcmaScriptBackend>();
#else
  return nullptr;
#endif
}

void configureScripts(x3d_session &session, sdk::SessionOptions &options, const x3d_session_options &opts) {
  if (opts.world_url) options.scripts.worldUrl = opts.world_url;
  if (opts.browser_name) options.scripts.browserName = opts.browser_name;
  if (opts.browser_version) options.scripts.browserVersion = opts.browser_version;
  options.scripts.tickBudget = std::chrono::milliseconds(opts.script_tick_budget_ms);
  if (opts.scripts) {
    std::shared_ptr<runtime::ScriptEngine> engine;
    if (opts.script_host) {
#if defined(X3D_C_SCRIPT_HOST)
      const auto host = given(opts.script_host);
      require(host.open && host.write && host.read && host.close, X3D_ERR_ARGUMENT,
              "x3d_script_host needs open, write, read and close");
      x3d::x3drc::ScriptHostOptions hostOptions;
      hostOptions.language = "ecmascript";
      hostOptions.hostPerScript = true;
      hostOptions.hangLimit = std::chrono::milliseconds(0);
      hostOptions.link = [host, state = &session] {
        return std::make_unique<CallbackScriptLink>(host, state);
      };
      auto proxy = std::make_shared<x3d::x3drc::ProxyScriptEngine>(std::move(hostOptions));
      proxy->setCallBudget(std::chrono::milliseconds(host.call_budget_ms ? host.call_budget_ms : 2000));
      engine = std::move(proxy);
#else
      throw Error{X3D_ERR_UNSUPPORTED, "this library was built without external Script hosts"};
#endif
    } else {
      engine = makeScriptEngine();
      if (engine) {
        // The engine's 0 means no limit, which a C host asks for with the largest value.
        if (const uint32_t ms = opts.script_call_budget_ms)
          engine->setCallBudget(std::chrono::milliseconds(ms == UINT32_MAX ? 0 : ms));
        const auto bytes = [](uint64_t value) {
          return value >= SIZE_MAX ? std::size_t{0} : static_cast<std::size_t>(value);
        };
        if (opts.script_memory_bytes) engine->setMemoryLimit(bytes(opts.script_memory_bytes));
        if (opts.script_total_memory_bytes)
          engine->setTotalMemoryLimit(bytes(opts.script_total_memory_bytes));
      }
    }
    require(engine != nullptr, X3D_ERR_UNSUPPORTED, "this library was built without a Script engine");
    options.scripts.engines.push_back(std::move(engine));
    options.scripts.sceneFactory = x3d::codec::makeStringSceneFactory();
    if (!options.assetResolverWithBase)
      options.scripts.resolver = runtime::io::file::makeFileResolver(options.baseUrl);
    if (opts.browser_handler) {
      session.browserHandler = opts.browser_handler;
      session.browserUser = opts.browser_user;
      session.worldAssets = options.assetResolver;
      options.scripts.browserHandler = [state = &session](const runtime::BrowserRequest &r) {
        notifyBrowserRequest(*state, r);
      };
    }
  }
}

} // namespace x3d::c_api

extern "C" {

x3d_status x3d_session_script_log(x3d_session *pointer, x3d_buffer *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    std::string text;
    if (const auto &scripts = session.runtime->scripts())
      scripts->forEachScript([&](const x3d::nodes::Script &script, const runtime::SaiContext &sai) {
        const std::string &log = sai.log();
        auto &read = session.scriptLogRead[&script];
        if (read > log.size()) read = 0;   // another Script now lives at this address
        std::string_view rest(log);
        rest.remove_prefix(read);
        read = log.size();
        const std::string name = script.getDEF().empty() ? std::string("Script") : script.getDEF();
        while (!rest.empty()) {
          const auto nl = rest.find('\n');
          text.append(name).append(": ").append(rest.substr(0, nl)).push_back('\n');
          if (nl == std::string_view::npos) break;
          rest.remove_prefix(nl + 1);
        }
      });
    if (text.empty()) return;
    result = ownedBuffer(text);
  });
}

x3d_status x3d_world_document(const x3d_world *world, x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &request = *required(world).request;
    const auto &session = *world->session;
    enterSession(session);
    const auto &base = request.baseUrl;
    const bool extensions = bool(session.room);
    auto document = [&] {
      if (session.worldAssets) {
        const auto loaders = runtime::importer::assetResolversWithGltf(
            session.worldAssets, sdk::Encoding::Unknown, extensionDecorator(extensions));
        return x3d::codec::documentFromNodes(request.nodes, request.authorFields, base,
                                             loaders.proto, loaders.inlineScene, session.loadLimits);
      }
      if (extensions) {
        const auto loaders = documentLoaders(nullptr, nullptr, base, true,
                                             x3d::codec::InlineExternProtos::Wait);
        return x3d::codec::documentFromNodes(request.nodes, request.authorFields, base,
                                             loaders.proto, loaders.inlineScene, session.loadLimits);
      }
      return x3d::codec::documentFromNodes(request.nodes, request.authorFields, base,
                                           x3d::codec::localFileProtoResolver,
                                           x3d::codec::makeLocalFileInlineResolver(base),
                                           session.loadLimits);
    }();
    result = new x3d_doc{std::move(document), base};
    result->extensions = extensions;
    result->limits = session.loadLimits;
  });
}

} // extern "C"
