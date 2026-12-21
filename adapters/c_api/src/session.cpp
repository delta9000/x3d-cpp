#include "c_api_internal.hpp"

#include "AssetDocumentResolvers.hpp"
#include "ImportInlineResolver.hpp"
#include "ViewDependentSystem.hpp"
#include "io/file/FileResolver.hpp"

#if defined(X3D_C_X3DRC)
#include "x3drc/transport.hpp"
#endif

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <iterator>
#include <span>

// ABI 6: these unversioned outputs embed the reverse-Z camera layout.
static_assert(sizeof(x3d_camera_data) == 100);
static_assert(offsetof(x3d_camera_data, far_limited) == 96);
static_assert(sizeof(x3d_layer_data) == 124);
static_assert(offsetof(x3d_layer_data, camera) == 24);
static_assert(sizeof(x3d_rendered_texture_data) == (sizeof(void *) == 8 ? 160 : 144));
static_assert(offsetof(x3d_rendered_texture_data, camera) == 24);
static_assert(offsetof(x3d_rendered_texture_data, write) == 124);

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

x3d_status fail(x3d_status status, const char *message) noexcept {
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
    const bool outer = std::exchange(state->inHook, true);
    const x3d_resource_status status = decoder(user, url.c_str(), base.c_str(), &out);
    state->inHook = outer;
    if (status == X3D_RESOURCE_PENDING) return TexturePixelResult::makePending();
    if (status != X3D_RESOURCE_READY) return TexturePixelResult::makeFailed();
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
    m.advance_em = defaults.advanceEm;
    m.has_glyph_box = defaults.hasGlyphBox;
    m.bearing_x = defaults.bearingX;
    m.size_x = defaults.sizeX;
    m.size_y = defaults.sizeY;
    m.top = defaults.top;
    m.ascent = defaults.ascent;
    m.descent = defaults.descent;
    const x3d_glyph_request request{key.family.c_str(), key.style.c_str(), key.codepoint,
                                    key.language.c_str()};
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

} // namespace

extern "C" {

uint32_t x3d_abi_version(void) { return X3D_C_API_VERSION; }

uint32_t x3d_abi_minor(void) { return X3D_C_API_MINOR; }

x3d_status x3d_get_build_info(x3d_build_info *out) {
  return boundary([&] {
    auto &info = required(out);
    const uint32_t size = info.struct_size;
    require(size >= offsetof(x3d_build_info, abi_minor) + sizeof(info.abi_minor), X3D_ERR_ARGUMENT,
            "x3d_build_info.struct_size does not cover abi_minor");
    x3d_feature features = 0;
    if (x3d_script_engine()) features |= X3D_FEATURE_SCRIPT_ENGINE;
#if defined(X3D_C_SCRIPT_HOST)
    features |= X3D_FEATURE_SCRIPT_HOST;
#endif
    if (x3d_physics_backend()) features |= X3D_FEATURE_PHYSICS;
#if defined(X3D_HAVE_EXT)
    features |= X3D_FEATURE_EXTENSIONS;
#endif
#if defined(X3D_C_HAVE_DRACO)
    features |= X3D_FEATURE_DRACO;
#endif
#if defined(X3D_C_X3DRC)
    features |= X3D_FEATURE_X3DRC;
#endif
    x3d_build_info full{};
    full.struct_size = static_cast<uint32_t>(std::min<std::size_t>(size, sizeof(x3d_build_info)));
    full.abi_major = X3D_C_API_VERSION;
    full.abi_minor = X3D_C_API_MINOR;
    full.sdk_version = X3D_C_SDK_VERSION;
    full.script_engine = x3d_script_engine();
    full.physics_backend = x3d_physics_backend();
    full.features = features;
    std::memcpy(out, &full, full.struct_size);
  });
}

const char *x3d_last_error(void) { return lastError; }

x3d_status x3d_cancel_create(x3d_cancel **out) {
  return boundary([&] { output(out) = new x3d_cancel; });
}

void x3d_cancel_request(x3d_cancel *cancel) {
  if (cancel) cancel->requested.store(true, std::memory_order_relaxed);
}

void x3d_cancel_reset(x3d_cancel *cancel) {
  if (cancel) cancel->requested.store(false, std::memory_order_relaxed);
}

void x3d_cancel_free(x3d_cancel *cancel) { delete cancel; }

x3d_status x3d_session_create(x3d_doc **doc, x3d_session **out) {
  return x3d_session_create_with_options(doc, nullptr, out);
}

x3d_status x3d_session_create_with_options(x3d_doc **doc, const x3d_session_options *opts,
                                           x3d_session **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &source = required(doc);
    required(source);
    // Callers built against an older header pass a shorter struct.
    constexpr std::size_t minimumSize =
        offsetof(x3d_session_options, anchor_user) + sizeof(void *);
    if (opts)
      require(opts->struct_size >= minimumSize, X3D_ERR_ARGUMENT,
              "x3d_session_options.struct_size is too small");
    std::unique_ptr<x3d_doc> consumed(std::exchange(source, nullptr));
    auto session = std::make_unique<x3d_session>();
    sdk::SessionOptions options;
#if defined(X3D_HAVE_PHYSICS)
    configurePhysics(options, opts);
#endif
    options.baseUrl = std::move(consumed->baseDir);
    options.protoResolver = std::move(consumed->pendingProtoResolver);
    const bool deferInlineExterns = bool(consumed->deferredInlineResolver);
    const bool extensions = consumed->extensions;
    options.inlineResolver = deferInlineExterns ? std::move(consumed->deferredInlineResolver)
        : extensions ? documentLoaders(nullptr, nullptr, options.baseUrl, true,
                                       x3d::codec::InlineExternProtos::Wait).inlineScene
                     : x3d::codec::makeLocalFileInlineResolver(options.baseUrl);
    if (opts) {
      if (opts->interactive) options.interaction = {true, true, true};
      session->anchorHandler = opts->anchor_handler;
      session->anchorUser = opts->anchor_user;
      if (opts->anchor_handler)
        options.anchorActivationHandler = [state = session.get()](const sdk::AnchorActivation &a) {
          withAnchorActivation(*state, a, [&](const auto *view) {
            state->anchorHandler(state->anchorUser, view);
          });
        };
    }
    if (hasOption(opts, offsetof(x3d_session_options, anchor_candidate_user), sizeof(void *)) &&
        opts->anchor_candidate_handler)
      options.anchorCandidateHandler =
          [state = session.get(), handler = opts->anchor_candidate_handler,
           user = opts->anchor_candidate_user](const sdk::AnchorActivation &activation,
                                               const auto &request) {
            const auto status = withAnchorActivation(*state, activation, [&](const auto *view) {
              return handler(user, view, request.candidate);
            });
            switch (status) {
            case X3D_RESOURCE_READY: return sdk::AssetStatus::Ready;
            case X3D_RESOURCE_PENDING: return sdk::AssetStatus::Pending;
            default: return sdk::AssetStatus::Failed;
            }
          };
    if (hasOption(opts, offsetof(x3d_session_options, cancel), sizeof(const x3d_cancel *)) && opts->cancel) {
      session->cancel = opts->cancel;
      options.budget.cancel = &opts->cancel->requested;
    }
    if (hasOption(opts, offsetof(x3d_session_options, emit_collision_proxies), sizeof(uint8_t)))
      options.meshOptions.emitCollisionProxies = opts->emit_collision_proxies != 0;
    if (hasOption(opts, offsetof(x3d_session_options, resource_user), sizeof(void *)) &&
        opts->resource_handler) {
      options.assetResolver = assetResolverFor(opts->resource_handler, opts->resource_user);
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
    if (hasOption(opts, offsetof(x3d_session_options, enable_audio), sizeof(uint64_t)) && opts->enable_audio) {
      enableAudio(*session, options, std::move(resolveAsset));
    }
    if (hasOption(opts, offsetof(x3d_session_options, shader_user), sizeof(void *)) &&
        opts->shader_validator)
      options.meshOptions.shaders.validator =
          [validator = opts->shader_validator, user = opts->shader_user,
           state = session.get()](const runtime::extract::ShaderProgramDesc &program) {
            const auto shader = copyShader(program);
            const char *error = nullptr;
            const bool outer = std::exchange(state->inHook, true);
            const bool valid = validator(user, shader.get(), &error) != 0;
            state->inHook = outer;
            return runtime::extract::ShaderValidation{
                valid, valid ? std::string() : std::string(error ? error : "rejected by the host")};
          };
    if (hasOption(opts, offsetof(x3d_session_options, glyph_user), sizeof(void *)) && opts->glyph_handler)
      options.meshOptions.fontMetrics = glyphMetricsFor(opts->glyph_handler, opts->glyph_user, session.get());
    if (hasOption(opts, offsetof(x3d_session_options, shader_stage_user), sizeof(void *)) &&
        opts->shader_stage_compiler) {
      options.meshOptions.shaders.compiler =
          [compiler = opts->shader_stage_compiler, user = opts->shader_stage_user,
           state = session.get()](const runtime::extract::ShaderStageDesc &stage) {
            const auto view = shaderStageView(stage);
            const char *error = nullptr;
            const bool outer = std::exchange(state->inHook, true);
            const bool valid = compiler(user, &view, &error) != 0;
            state->inHook = outer;
            return runtime::extract::ShaderValidation{
                valid, valid ? std::string() : std::string(error ? error : "rejected by the host")};
          };
    }
    if (hasOption(opts, offsetof(x3d_session_options, texture_decoder_user), sizeof(void *)) &&
        opts->texture_decoder)
      options.textureResolverWithBase =
          textureDecoderFor(opts->texture_decoder, opts->texture_decoder_user, session.get());
    configureScripts(*session, options, opts);
    configureExternalGeometry(*session, options, opts);
    session->runtime = sdk::RuntimeSession::create(consumed->take(), std::move(options));
    if (extensions) installRoomInput(*session);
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

x3d_status x3d_session_check_anchor_world(const x3d_session *pointer, const x3d_doc *world) {
  return boundary([&] {
    const auto &session = checkedSession(pointer);
    require(session.anchorCandidate, X3D_ERR_ARGUMENT,
            "Anchor world checks require an active candidate callback");
    require(session.anchorCandidate->checkWorld(required(world).doc().scene),
            X3D_ERR_UNSUPPORTED, "Anchor world exceeds its source document's component capabilities");
  });
}

static x3d_status setViewVolumes(x3d_session *pointer, const float *matrices16,
                                 const x3d_view_eye *eyes, uint32_t count, bool explicitEyes,
                                 const int32_t *pixels = nullptr, uint32_t depth = X3D_CLIP_GL) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    require(count <= runtime::ViewDependentSystem::kMaxViewVolumes, X3D_ERR_ARGUMENT,
            "view volume count must be at most 16");
    require(count == 0 || matrices16, X3D_ERR_ARGUMENT, "view volume matrices are required");
    require(!explicitEyes || !count || eyes, X3D_ERR_ARGUMENT, "view eyes are required");
    std::array<sdk::Mat4, runtime::ViewDependentSystem::kMaxViewVolumes> matrices;
    require(depth <= X3D_CLIP_ZERO_TO_ONE, X3D_ERR_ARGUMENT, "invalid clip depth");
    const auto convention = depth ? runtime::ClipDepth::ZeroToOne : runtime::ClipDepth::MinusOneToOne;
    std::array<runtime::ViewPixels, runtime::ViewDependentSystem::kMaxViewVolumes> sizes;
    if (pixels) for (uint32_t i = 0; i < count; ++i) {
      require(pixels[2*i] > 0 && pixels[2*i+1] > 0, X3D_ERR_ARGUMENT, "invalid view size");
      sizes[i] = {pixels[2*i], pixels[2*i+1]};
    }
    const auto dimensions = std::span{sizes}.first(pixels ? count : 0);
    std::array<sdk::ViewEye, runtime::ViewDependentSystem::kMaxViewVolumes> poses;
    for (uint32_t i = 0; i < count; ++i) {
      std::copy_n(matrices16 + i * matrices[i].m.size(), matrices[i].m.size(), matrices[i].m.begin());
      if (eyes) {
        const auto &p = eyes[i].position;
        const auto &up = eyes[i].up;
        poses[i] = {{p[0], p[1], p[2]}, {up[0], up[1], up[2]}};
      }
    }
    const auto volumes = std::span{matrices}.first(count);
    if (explicitEyes)
      require(session.runtime->setViewVolumes(volumes, std::span{poses}.first(count), convention, dimensions),
              X3D_ERR_ARGUMENT, "view eyes must be finite with nonzero up");
    else
      require(session.runtime->setViewVolumes(volumes, {}, convention, dimensions),
              X3D_ERR_UNSUPPORTED, "the session has no view-dependent system");
  });
}

x3d_status x3d_session_set_view_volumes_ex(x3d_session *session, const float *matrices16,
    const x3d_view_eye *eyes, const int32_t *pixels2, uint32_t count, uint32_t depth) {
  return setViewVolumes(session, matrices16, eyes, count, eyes != nullptr, pixels2, depth);
}

x3d_status x3d_session_set_view_volumes(x3d_session *session, const float *matrices16,
                                        uint32_t count) {
  return setViewVolumes(session, matrices16, nullptr, count, false);
}

x3d_status x3d_session_set_view_volumes_with_eyes(x3d_session *session, const float *matrices16,
                                                  const x3d_view_eye *eyes, uint32_t count) {
  return setViewVolumes(session, matrices16, eyes, count, true);
}

x3d_status x3d_session_x3drc_listen(x3d_session *pointer, const char *policy_file, uint16_t *port) {
  if (port) *port = 0;
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    require(port && policy_file && *policy_file, X3D_ERR_ARGUMENT, "expected a policy file and port output");
#if defined(X3D_C_X3DRC)
    rc::ServerOptions options;
    options.serverVersion = X3D_C_SDK_VERSION;
    try {
      options.policy = rc::Policy::load(policy_file);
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

x3d_status x3d_session_x3drc_disconnect(x3d_session *pointer) {
  return boundary([&] {
    // A failed session may still release its clients: they have heard of the
    // fault and otherwise wait, unserviced, until the session is destroyed.
    auto &session = required(pointer);
    enterSession(session);
    require(!session.inHook, X3D_ERR_BUSY, "no session calls from a shader, glyph or script-host callback");
    requireIdle(session);
#if defined(X3D_C_X3DRC)
    session.remote.reset();
#else
    throw Error{X3D_ERR_UNSUPPORTED, "this library was built without X3DRC"};
#endif
  });
}

x3d_status x3d_session_tick(x3d_session *pointer, double now_seconds) {
  return x3d_session_tick_timed(pointer, now_seconds, nullptr);
}

x3d_status x3d_session_tick_timed(x3d_session *pointer, double now_seconds, x3d_tick_timings *out) {
  if (out) *out = {};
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
    auto pending = std::exchange(session.pending, {});
    for (auto &entry : pending) {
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
    leaveGate(session->gate);
    delete session;
  });
}

} // extern "C"
