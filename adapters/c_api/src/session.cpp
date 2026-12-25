#include "c_api_internal.hpp"

#include "AssetDocumentResolvers.hpp"
#include "ImportInlineResolver.hpp"
#include "ViewDependentSystem.hpp"
#include "io/file/FileResolver.hpp"

#if defined(X3D_C_X3DRC)
#include "x3drc/transport.hpp"
#endif

#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <iterator>
#include <span>

using namespace x3d::c_api;

#if defined(X3D_C_X3DRC)
namespace rc = x3d::x3drc;

struct x3d_session::Remote {
  rc::Server server;
  rc::WebSocketListener listener; // joins the IO thread before destroying server

  Remote(sdk::RuntimeSession &runtime, rc::ServerOptions options, rc::WebSocketOptions socket)
      : server(runtime, options), listener(server, std::move(options.policy), std::move(socket)) {}
};
#endif

namespace x3d::c_api {

thread_local char lastError[1024]{};
thread_local uint32_t lastErrorLine = 0;

x3d_status fail(x3d_status status, const char *message, uint32_t line) noexcept {
  lastErrorLine = line;
  std::snprintf(lastError, sizeof lastError, "%s", message);
  return status;
}

std::vector<CallGate *> &enteredGates() noexcept {
  thread_local std::vector<CallGate *> gates;
  return gates;
}

bool enterGate(CallGate &gate, const char *what) {
  const auto self = std::this_thread::get_id();
  if (gate.owner.load(std::memory_order_acquire) == self) return false;
  auto &gates = enteredGates();
  gates.push_back(&gate); // may throw before the gate is taken
  std::thread::id none{};
  if (!gate.owner.compare_exchange_strong(none, self, std::memory_order_acq_rel)) {
    gates.pop_back();
    throw Error{X3D_ERR_BUSY, what};
  }
  return true;
}

void leaveGate(CallGate &gate) noexcept {
  auto &gates = enteredGates();
  const auto it = std::find(gates.rbegin(), gates.rend(), &gate);
  if (it == gates.rend()) return;
  gates.erase(std::next(it).base());
  gate.owner.store(std::thread::id{}, std::memory_order_release);
}

runtime::ViewVolume viewVolumeOf(const x3d_view &view) {
  require(view.clip_depth <= X3D_CLIP_ZERO_TO_ONE, X3D_ERR_ARGUMENT, "invalid clip depth");
  require(view.width <= INT_MAX && view.height <= INT_MAX, X3D_ERR_ARGUMENT,
          "view size is too large");
  runtime::ViewVolume out;
  std::copy_n(view.world_to_clip, 16, out.worldToClip.m.begin());
  out.depth = view.clip_depth == X3D_CLIP_ZERO_TO_ONE ? runtime::ClipDepth::ZeroToOne
                                                      : runtime::ClipDepth::MinusOneToOne;
  if (view.has_eye) {
    const auto &p = view.eye.position, &up = view.eye.up;
    out.eye = sdk::ViewEye{{p[0], p[1], p[2]}, {up[0], up[1], up[2]}};
  }
  out.pixels = {static_cast<int>(view.width), static_cast<int>(view.height)};
  return out;
}

std::optional<std::size_t> drawView(const x3d_session &session, uint32_t view) {
  if (view == X3D_VIEW_NONE) return std::nullopt;
  require(session.runtime->context().viewEye(view), X3D_ERR_ARGUMENT,
          "no registered view with this index has an eye (x3d_session_set_views); "
          "X3D_VIEW_NONE is the scene's own viewer");
  return view;
}

} // namespace x3d::c_api

namespace {

template<class Callback>
auto withAnchorActivation(x3d_session &session, const sdk::AnchorActivation &activation,
                          Callback callback) {
  std::vector<x3d_string> urls, parameters;
  for (const auto &url : activation.url) urls.push_back({url.data(), url.size()});
  for (const auto &p : activation.parameter) parameters.push_back({p.data(), p.size()});
  const x3d_node *anchor = nullptr;
  if (activation.anchor && !activation.anchor->getDEF().empty())
    if (auto node = session.runtime->scene().resolve(activation.anchor->getDEF());
        node.get() == activation.anchor)
      anchor = handleFor(session, node);
  const x3d_anchor_activation view{anchor, urls.data(), urls.size(), parameters.data(),
                                   parameters.size(), activation.baseUrl.c_str(),
                                   activation.description.c_str()};
  struct RestoreCandidate {
    x3d_session &session;
    const sdk::AnchorActivation *previous;
    ~RestoreCandidate() { session.anchorCandidate = previous; }
  } restore{session, std::exchange(session.anchorCandidate,
                                  activation.checkWorld ? &activation : nullptr)};
  return callback(&view);
}

// The host's x3d_texture_decoder as the SDK's TextureResolverWithBase. A
// malformed answer (no pixels, a zero or overflowing size, a layer count other
// than 1 or 6) counts as FAILED.
runtime::extract::TextureResolverWithBase textureDecoderFor(x3d_texture_decoder decoder, void *user,
                                                            x3d_session *state) {
  return [decoder, user, state](const std::string &url, const std::string &base) {
    using runtime::extract::TexturePixelResult;
    x3d_texture_pixels out{};
    out.struct_size = sizeof out;
    out.refresh = runtime::extract::RefreshScope::current();
    const bool outer = std::exchange(state->inHook, true);
    const x3d_resource_status status = decoder(user, url.c_str(), base.c_str(), &out);
    state->inHook = outer;
    if (status == X3D_RESOURCE_STATUS_PENDING) return TexturePixelResult::makePending();
    if (status != X3D_RESOURCE_STATUS_READY) return TexturePixelResult::makeFailed();
    const uint64_t layers = out.layers ? out.layers : 1, depth = out.depth ? out.depth : 1;
    if (!out.rgba || !out.width || !out.height || (layers != 1 && layers != 6) ||
        (layers == 6 && depth != 1) || out.components > 4)
      return TexturePixelResult::makeFailed();
    // Each factor is below 2^32, so check the running product against the
    // largest buffer a vector may hold before every multiplication.
    std::vector<std::uint8_t> probe;
    uint64_t bytes = 4;
    for (const uint64_t factor : {uint64_t{out.width}, uint64_t{out.height}, layers, depth}) {
      if (bytes > probe.max_size() / factor) return TexturePixelResult::makeFailed();
      bytes *= factor;
    }
    runtime::extract::TexturePixels pixels;
    pixels.width = out.width;
    pixels.height = out.height;
    pixels.layers = static_cast<uint32_t>(layers);
    pixels.depth = static_cast<uint32_t>(depth);
    pixels.components = out.components;
    pixels.rgba.assign(out.rgba, out.rgba + bytes);
    return TexturePixelResult::makeReady(std::move(pixels));
  };
}

// The host's x3d_glyph_handler as the SDK's FontMetrics. A non-finite or
// out-of-range answer counts as a missing glyph.
runtime::extract::FontMetrics glyphMetricsFor(x3d_glyph_handler handler, void *user,
                                              x3d_session *state) {
  return [handler, user, state](const runtime::extract::FontKey &key) {
    using runtime::extract::GlyphResult;
    const runtime::extract::GlyphMetrics defaults;
    x3d_glyph_metrics m{};
    m.struct_size = sizeof m;
    m.advance_em = defaults.advanceEm;
    m.has_glyph_box = defaults.hasGlyphBox;
    m.bearing_x = defaults.bearingX;
    m.size_x = defaults.sizeX;
    m.size_y = defaults.sizeY;
    m.top = defaults.top;
    m.ascent = defaults.ascent;
    m.descent = defaults.descent;
    const x3d_glyph_request request{key.family.c_str(), key.style.c_str(), key.codepoint,
                                    key.language.c_str(), key.scope};
    const bool outer = std::exchange(state->inHook, true);
    const x3d_glyph_status status = handler(user, &request, &m);
    state->inHook = outer;
    switch (status) {
    case X3D_GLYPH_READY: break;
    case X3D_GLYPH_PENDING: return GlyphResult::makePending();
    default: return GlyphResult::makeFailed();
    }
    const float values[] = {m.advance_em, m.bearing_x, m.size_x, m.size_y, m.top,
                            m.ascent,     m.descent,   m.u0,     m.v0,     m.u1, m.v1};
    if (!std::all_of(std::begin(values), std::end(values), [](float v) { return std::isfinite(v); }) ||
        m.ascent < 0 || m.descent > 0 || m.size_x < 0 || m.size_y < 0)
      return GlyphResult::makeFailed();
    runtime::extract::GlyphMetrics out;
    out.advanceEm = m.advance_em;
    out.hasGlyphBox = m.has_glyph_box != 0;
    out.bearingX = m.bearing_x;
    out.sizeX = m.size_x;
    out.sizeY = m.size_y;
    out.top = m.top;
    out.ascent = m.ascent;
    out.descent = m.descent;
    out.hasAtlasUv = m.has_atlas_uv != 0;
    out.u0 = m.u0;
    out.v0 = m.v0;
    out.u1 = m.u1;
    out.v1 = m.v1;
    out.atlas = m.atlas;
    return GlyphResult::makeReady(out);
  };
}

// The host's x3d_text_handler as the SDK's FontShaper, which checks the line.
runtime::extract::FontShaper fontShaperFor(x3d_text_handler handler, void *user, x3d_session *state) {
  return [handler, user, state](const runtime::extract::TextShapingRequest &line)
             -> std::optional<runtime::extract::ShapedTextLine> {
    using namespace runtime::extract;
    ShapedTextLine shaped;
    x3d_text_line out{};
    out.struct_size = sizeof out;
    out.ascent = shaped.ascentEm;
    out.descent = shaped.descentEm;
    const std::string family(line.family), style(line.style), language(line.language);
    const x3d_text_request request{viewOf(line.text), family.c_str(), style.c_str(), language.c_str(),
                                   line.horizontal, line.leftToRight, line.topToBottom, line.scope};
    const bool outer = std::exchange(state->inHook, true);
    const bool handled = handler(user, &request, &out) != 0;
    state->inHook = outer;
    if (!handled) return std::nullopt;
    shaped.advanceEm = out.advance_em;
    shaped.ascentEm = out.ascent;
    shaped.descentEm = out.descent;
    shaped.pending = out.pending != 0;
    if (out.quads) {
      shaped.glyphs.reserve(out.quad_count);
      for (const x3d_text_quad &quad : std::span(out.quads, out.quad_count)) {
        GlyphMetrics glyph;
        glyph.hasGlyphBox = glyph.hasAtlasUv = true;
        glyph.sizeX = quad.width;
        glyph.sizeY = quad.height;
        glyph.top = 0;
        glyph.u0 = quad.u0;
        glyph.v0 = quad.v0;
        glyph.u1 = quad.u1;
        glyph.v1 = quad.v1;
        glyph.atlas = out.atlas;
        shaped.glyphs.push_back({quad.left, quad.top, GlyphResult::makeReady(glyph)});
      }
    }
    return shaped;
  };
}

} // namespace

extern "C" {

uint32_t x3d_abi_version(void) { return X3D_C_API_VERSION; }

uint32_t x3d_abi_minor(void) { return X3D_C_API_MINOR; }

x3d_status x3d_get_build_info(x3d_build_info *out, size_t size) {
  return fill(out, size, [&](auto &info) {
    info.abi_major = X3D_C_API_VERSION;
    info.abi_minor = X3D_C_API_MINOR;
    info.sdk_version = X3D_C_SDK_VERSION;
    info.script_engine = scriptEngineName();
    info.physics_backend = physicsBackendName();
    if (info.script_engine) info.features |= X3D_FEATURE_SCRIPT_ENGINE;
#if defined(X3D_C_SCRIPT_HOST)
    info.features |= X3D_FEATURE_SCRIPT_HOST;
#endif
    if (info.physics_backend) info.features |= X3D_FEATURE_PHYSICS;
#if defined(X3D_HAVE_EXT)
    info.features |= X3D_FEATURE_EXTENSIONS;
#endif
#if defined(X3D_C_HAVE_DRACO)
    info.features |= X3D_FEATURE_DRACO;
#endif
#if defined(X3D_C_X3DRC)
    info.features |= X3D_FEATURE_X3DRC;
#endif
#if defined(X3D_HAVE_PLMPEG)
    info.features |= X3D_FEATURE_MOVIES;
#endif
#if defined(X3D_HAVE_DIS_UDP)
    info.features |= X3D_FEATURE_DIS;
#endif
  });
}

const char *x3d_last_error(void) { return lastError; }
uint32_t x3d_last_error_line(void) { return lastErrorLine; }

x3d_status x3d_cancel_create(x3d_cancel **out) {
  return boundary([&] {
    auto &result = output(out);
    result = new x3d_cancel;
  });
}

void x3d_cancel_request(x3d_cancel *cancel) {
  if (cancel) cancel->requested.store(true, std::memory_order_relaxed);
}

void x3d_cancel_reset(x3d_cancel *cancel) {
  if (cancel) cancel->requested.store(false, std::memory_order_relaxed);
}

void x3d_cancel_free(x3d_cancel *cancel) { delete cancel; }

x3d_status x3d_session_create(x3d_doc **doc, const x3d_session_options *options_in,
                              x3d_session **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &source = required(doc);
    // The document stays the caller's until every argument is accepted.
    const auto &world = required(source);
    const auto opts = given(options_in);
    require(opts.interaction <= X3D_INTERACTION_ALL, X3D_ERR_ARGUMENT, "unknown interaction bits");
    auto session = std::make_unique<x3d_session>();
    session->interaction = opts.interaction;
    sdk::SessionOptions options;
#if defined(X3D_HAVE_PHYSICS)
    configurePhysics(options, opts);
#endif
    options.baseUrl = world.baseDir;
    options.protoResolver = world.pendingProtoResolver;
    const bool deferInlineExterns = bool(world.deferredInlineResolver);
    const bool extensions = world.extensions;
    options.inlineResolver = deferInlineExterns ? world.deferredInlineResolver
        : extensions ? documentLoaders(nullptr, nullptr, options.baseUrl, true,
                                       x3d::codec::InlineExternProtos::Wait).inlineScene
                     : x3d::codec::makeLocalFileInlineResolver(options.baseUrl);
    options.interaction = {(opts.interaction & X3D_INTERACTION_SENSORS) != 0,
                           (opts.interaction & X3D_INTERACTION_ANCHORS) != 0,
                           (opts.interaction & X3D_INTERACTION_NAVIGATION) != 0};
    if (opts.anchor_handler)
      options.anchorCandidateHandler =
          [state = session.get(), handler = opts.anchor_handler,
           user = opts.anchor_user](const sdk::AnchorActivation &activation, const auto &request) {
            const auto status = withAnchorActivation(*state, activation, [&](const auto *view) {
              return handler(user, view, request.candidate);
            });
            switch (status) {
            case X3D_RESOURCE_STATUS_READY: return sdk::AssetStatus::Ready;
            case X3D_RESOURCE_STATUS_PENDING: return sdk::AssetStatus::Pending;
            default: return sdk::AssetStatus::Failed;
            }
          };
    if (opts.cancel) {
      session->cancel = opts.cancel;
      options.budget.cancel = &opts.cancel->requested;
    }
    options.parseLimits = world.limits;
    options.parseLimits.budget = {};
    session->loadLimits = options.parseLimits;
    require(std::isfinite(opts.start_time), X3D_ERR_ARGUMENT, "start_time must be finite");
    options.startTime = opts.start_time;
    options.meshOptions.emitCollisionProxies = opts.emit_collision_proxies != 0;
    limit(options.meshOptions.maxWalkVisits, opts.max_walk_visits);
    limit(options.meshOptions.maxMeshVertices, opts.max_mesh_vertices);
    limit(options.meshOptions.maxSceneVertices, opts.max_scene_vertices);
    if (opts.rendering_properties)
      options.browser.setRenderingProperties(renderingPropertiesOf(*opts.rendering_properties));
    require(opts.browser_options || !opts.browser_option_count, X3D_ERR_ARGUMENT, "browser options are null");
    for (size_t i = 0; i < opts.browser_option_count; ++i)
      offerOption(options.browser, opts.browser_options[i].name, opts.browser_options[i].value);
    require(std::max({opts.sphere_rings, opts.sphere_segments, opts.radial_slices}) <= 4096,
            X3D_ERR_ARGUMENT, "tessellation counts must be at most 4096");
    limit(options.meshOptions.sphereRings, opts.sphere_rings);
    limit(options.meshOptions.sphereSegments, opts.sphere_segments);
    limit(options.meshOptions.radialSlices, opts.radial_slices);
    if (opts.resource_handler) {
      options.assetResolver = assetResolverFor(opts.resource_handler, opts.resource_user);
      const auto mode = deferInlineExterns ? x3d::codec::InlineExternProtos::Defer
                                          : x3d::codec::InlineExternProtos::Wait;
      options.inlineResolver = runtime::importer::assetResolversWithGltf(
          options.assetResolver, sdk::Encoding::Unknown, extensionDecorator(extensions),
          mode).inlineScene;
      // The handler gets urls resolved against the requesting document's base.
      options.assetResolverWithBase = [resolver = options.assetResolver](
                                          const std::string &url, runtime::extract::AssetKind kind,
                                          const std::string &base) {
        return resolver(x3d::codec::asset_document_detail::resolveUrl(url, base), kind);
      };
    }
    // Shader and audio URLs use a session resolver anchored at the document's directory.
    runtime::extract::AssetResolver resolveAsset;
    if (options.assetResolverWithBase)
      resolveAsset = [resolver = options.assetResolverWithBase, base = options.baseUrl](
                         const std::string &url, runtime::extract::AssetKind kind) {
        return resolver(url, kind, base);
      };
    else
      resolveAsset = runtime::io::file::makeFileResolver(options.baseUrl);
    options.meshOptions.shaders.resolver = resolveAsset;
    if (opts.enable_audio) {
      enableAudio(*session, options, std::move(resolveAsset), opts);
    }
    configureDis(options, opts);
    if (opts.shader_validator)
      options.meshOptions.shaders.validator =
          [validator = opts.shader_validator, user = opts.shader_user,
           state = session.get()](const runtime::extract::ShaderProgramDesc &program) {
            const auto shader = copyShader(program);
            const char *error = nullptr;
            const bool outer = std::exchange(state->inHook, true);
            const uint8_t verdict = validator(user, shader.get(), &error);
            state->inHook = outer;
            return shaderVerdict(verdict, error);
          };
    if (opts.glyph_handler)
      options.meshOptions.fontMetrics = glyphMetricsFor(opts.glyph_handler, opts.glyph_user, session.get());
    if (opts.text_handler)
      options.meshOptions.fontShaper = fontShaperFor(opts.text_handler, opts.text_user, session.get());
    if (opts.shader_stage_compiler) {
      options.meshOptions.shaders.compiler =
          [compiler = opts.shader_stage_compiler, user = opts.shader_stage_user,
           state = session.get()](const runtime::extract::ShaderStageDesc &stage) {
            const auto view = shaderStageView(stage);
            const char *error = nullptr;
            const bool outer = std::exchange(state->inHook, true);
            const uint8_t verdict = compiler(user, &view, &error);
            state->inHook = outer;
            return shaderVerdict(verdict, error);
          };
    }
    if (opts.texture_decoder)
      options.textureResolverWithBase =
          textureDecoderFor(opts.texture_decoder, opts.texture_decoder_user, session.get());
    configureScripts(*session, options, opts);
    configureExternalGeometry(*session, options, opts);
    const std::unique_ptr<x3d_doc> consumed(std::exchange(source, nullptr));
    session->runtime = sdk::RuntimeSession::create(consumed->take(), std::move(options));
    if (extensions) installRoomInput(*session);
    if (opts.start_time != 0.0) session->lastTick = opts.start_time;
    result = session.release();
  });
}

x3d_status x3d_session_invalidate_glyphs(x3d_session *pointer, uint64_t atlas) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    session.runtime->extractor().invalidateGlyphs(atlas);
  });
}

x3d_status x3d_session_invalidate_text(x3d_session *pointer) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    session.runtime->extractor().invalidateText();
  });
}

x3d_status x3d_session_font_library_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    auto &libraries = session.fontLibraries;
    libraries.clear();
    for (auto &desc : session.runtime->extractor().fontLibraries()) {
      auto &library = libraries.emplace_back();
      library.desc = std::move(desc);
      for (const auto &url : library.desc.urls) library.urls.push_back(viewOf(url));
    }
    result = libraries.size();
  });
}

x3d_status x3d_session_font_library_at(const x3d_session *pointer, size_t index,
                                       x3d_font_library_data *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    auto &session = checkedSession(pointer);
    require(index < session.fontLibraries.size(), X3D_ERR_NOT_FOUND,
            "font library index is out of range");
    const auto &[desc, urls] = session.fontLibraries[index];
    const auto node = session.runtime->context().sceneNodeRef(desc.node);
    require(node != nullptr, X3D_ERR_INTERNAL, "font library is not in the scene");
    result = {handleFor(session, node), viewOf(desc.family), urls.empty() ? nullptr : urls.data(),
              urls.size(), viewOf(desc.baseUrl), desc.refreshGeneration, desc.scopes.data(),
              desc.scopes.size()};
  });
}

x3d_status x3d_session_check_anchor_world(const x3d_session *pointer, const x3d_doc *world) {
  return boundary([&] {
    const auto &session = checkedSession(pointer);
    require(session.anchorCandidate, X3D_ERR_ARGUMENT,
            "Anchor world checks require an active candidate callback");
    require(session.anchorCandidate->checkWorld(required(world).doc().scene),
            X3D_ERR_UNSUPPORTED, "Anchor world exceeds its source document's component capabilities");
  });
}

x3d_status x3d_session_set_views(x3d_session *pointer, const x3d_view *views, uint32_t count) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    std::array<runtime::ViewVolume, runtime::ViewDependentSystem::kMaxViewVolumes> volumes;
    require(count <= volumes.size(), X3D_ERR_ARGUMENT, "view count must be at most 16");
    require(!count || views, X3D_ERR_ARGUMENT, "views are null");
    for (uint32_t i = 0; i < count; ++i) volumes[i] = viewVolumeOf(givenAt(views, i));
    require(session.runtime->setViews(std::span{volumes}.first(count)), X3D_ERR_ARGUMENT,
            "a view needs a finite eye, a nonzero up and a size without a zero side");
  });
}

/// `policy` is JSON when `isText`, else the name of a file that holds it.
static x3d_status listenForX3drc(x3d_session *pointer, const char *policy, [[maybe_unused]] bool isText,
                                 uint16_t *port) {
  if (port) *port = 0;
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    require(port && policy && *policy, X3D_ERR_ARGUMENT, "expected a policy and port output");
#if defined(X3D_C_X3DRC)
    rc::ServerOptions options;
    options.serverVersion = X3D_C_SDK_VERSION;
    try {
      options.policy = isText ? rc::Policy::parse(policy) : rc::Policy::load(policy);
    } catch (const std::runtime_error &e) {
      throw OwnedError{X3D_ERR_ARGUMENT, e.what()};
    }
    require(!options.policy.tokens.empty(), X3D_ERR_ARGUMENT, "X3DRC requires a token");
    rc::WebSocketOptions socket;
    socket.port = 0;
    try {
      session.remote = std::make_unique<x3d_session::Remote>(
          *session.runtime, std::move(options), std::move(socket));
    } catch (const std::invalid_argument &e) {
      throw OwnedError{X3D_ERR_ARGUMENT, e.what()};
    }
    *port = session.remote->listener.port();
#else
    throw Error{X3D_ERR_UNSUPPORTED, "this library was built without X3DRC"};
#endif
  }, X3D_ERR_IO);
}

x3d_status x3d_session_x3drc_listen(x3d_session *session, const char *policy_file, uint16_t *port) {
  return listenForX3drc(session, policy_file, false, port);
}

x3d_status x3d_session_x3drc_listen_text(x3d_session *session, const char *policy_text, uint16_t *port) {
  return listenForX3drc(session, policy_text, true, port);
}

x3d_status x3d_session_x3drc_disconnect(x3d_session *pointer) {
  return boundary([&] {
    // A failed session may still release its clients: they have heard of the
    // fault and otherwise wait, unserviced, until the session is destroyed.
    auto &session = required(pointer);
    enterSession(session);
    require(!session.inHook, X3D_ERR_BUSY, "no session calls from this callback");
    requireIdle(session);
#if defined(X3D_C_X3DRC)
    session.remote.reset();
#else
    throw Error{X3D_ERR_UNSUPPORTED, "this library was built without X3DRC"};
#endif
  });
}

static x3d_status tick(x3d_session *pointer, double now_seconds, x3d_tick_timings *out) {
  return sessionBoundary(pointer, [&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    require(std::isfinite(now_seconds) && (!session.lastTick || now_seconds >= *session.lastTick),
            X3D_ERR_ARGUMENT, "tick time must be finite and nondecreasing");
    if (session.cancel && session.cancel->requested.load(std::memory_order_relaxed))
      throw x3d::OperationCancelled("x3d_session_tick: cancelled");
    // The native queue addresses raw nodes. Keep the resolved destinations
    // alive through the drain, including if one is detached during this tick.
    std::vector<std::shared_ptr<sdk::X3DNode>> keepAlive;
    keepAlive.reserve(session.pending.size());
    SessionOperation operation(session);
    dropBorrowedText(session);
    auto pending = std::exchange(session.pending, {});
    for (auto &entry : pending) {
      if (entry.step) {
        // Selects a node of the scene as it is now, which the tick starts from.
        (void)session.runtime->context().stepViewpoint(*entry.step, entry.layer);
        continue;
      }
      if (auto node = resolve(session, *entry.node)) {
        auto &ctx = session.runtime->context();
        if (entry.viewpointSelection) (void)ctx.postViewpointSelection(node.get());
        else (void)ctx.postEvent(node.get(), entry.field, entry.value);
        keepAlive.push_back(std::move(node));
      }
    }
    runtime::X3DExecutionContext::TickTimings timings;
    try {
#if defined(X3D_C_X3DRC)
      if (session.remote) {
        auto &server = session.remote->server;
        server.tick(now_seconds, out ? &timings : nullptr);
        if (server.faulted())
          throw OwnedError{X3D_ERR_INTERNAL,
                           "X3DRC submission faulted the session: " + server.faultReason()};
      } else
#endif
        session.runtime->tick(now_seconds, out ? &timings : nullptr);
    } catch (const x3d::OperationCancelled &) {
      // A cancel requested from another thread after the check above: the
      // runtime stopped before changing anything, and the events posted above
      // wait in the native queue for the next tick.
      std::move(keepAlive.begin(), keepAlive.end(), std::back_inserter(session.heldTargets));
      operation.complete();
      throw;
    }
    session.heldTargets.clear();
    session.lastTick = now_seconds;
    if (out)
      *out = {timings.systemsAndCascadeMs, timings.postCascadeMs, timings.transformsMs,
              timings.boundsMs};
    operation.complete();
  });
}

x3d_status x3d_session_tick(x3d_session *session, double now_seconds) {
  return tick(session, now_seconds, nullptr);
}

x3d_status x3d_session_tick_timed(x3d_session *session, double now_seconds, x3d_tick_timings *out,
                                  size_t size) {
  return fill(out, size, [&](auto &result) {
    const x3d_status status = tick(session, now_seconds, &result);
    if (status != X3D_OK) throw OwnedError{status, lastError};
  });
}

x3d_status x3d_session_failure(const x3d_session *session, x3d_status *status,
                               x3d_buffer *message) {
  if (status) *status = X3D_OK;
  if (message) *message = {};
  return boundary([&] {
    auto &failedStatus = output(status);
    auto &text = output(message);
    const auto &s = required(session);
    enterSession(s);
    text = ownedBuffer(s.failureMessage);
    failedStatus = s.failureStatus;
  });
}

x3d_status x3d_session_destroy(x3d_session *session) {
  return boundary([&] {
    if (!session) return;
    require(enterSession(*session), X3D_ERR_BUSY, "a session cannot be destroyed inside its own call");
    requireIdle(*session);
    require(!session->inHook, X3D_ERR_BUSY, "a session cannot be destroyed inside its own call");
    // shutdown() handlers can still reach the resource and glyph handlers:
    // their calls are refused as from any hook.
    session->inHook = true;
    leaveGate(session->gate);
    delete session;
  });
}

} // extern "C"
