#ifndef X3D_C_API_INTERNAL_HPP
#define X3D_C_API_INTERNAL_HPP

#include "field_value.hpp"

#include "AssetDocumentResolvers.hpp"
#include "FieldValue.hpp"
#include "ShaderTranslate.hpp"
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime { class SoundSystem; class BrowserState; struct RenderingProperties; }
namespace x3d::runtime::ext { class CaveInputSystem; }

namespace sdk = x3d::sdk;
namespace runtime = x3d::runtime;

namespace x3d::c_api {
// Text a call hands out by pointer. A name lasts as long as its owner. Other
// text lasts until the owner's next tick or edit, which clears it. Equal text
// is kept once, so repeated reads do not grow either set.
struct TextPool {
  const std::string &name(std::string_view text) { return *names.emplace(text).first; }
  const std::string &transient(std::string_view text) { return *transients.emplace(text).first; }

  std::unordered_set<std::string> names, transients;
};

// ADR-0125: a session or tileset is used by one thread at a time, and any
// thread may be that one. `owner` is the thread inside a call, if any: a call
// from another thread meanwhile gets X3D_ERR_BUSY, and a call from a callback
// on the owning thread re-enters. A diagnostic, not a lock.
struct CallGate {
  std::atomic<std::thread::id> owner{};
};

// The LOD hierarchy of a splat mesh, built by the first x3d_splats_cut
// or x3d_splats_parents.
// Handles of one mesh share it and may be cut on different threads.
struct SplatTree {
  std::mutex mutex;
  std::optional<runtime::extract::SplatHierarchy> hierarchy;

  const runtime::extract::SplatHierarchy &of(const sdk::MeshData &mesh) {
    const std::lock_guard lock(mutex);
    if (!hierarchy) hierarchy.emplace(mesh);
    return *hierarchy;
  }
};
} // namespace x3d::c_api

struct x3d_doc_node;

struct x3d_doc {
  sdk::X3DDocument document;
  std::string baseDir;
  x3d::codec::ProtoDeclarationResolver pendingProtoResolver{};
  runtime::InlineResolver deferredInlineResolver{};
  bool extensions = false; // loaded with x3d_load_options.extensions
  // Edit state, made on the first edit call: the builder then owns the
  // document. One handle per node, kept until the document is freed.
  std::unique_ptr<sdk::SceneBuilder> editor{};
  std::unordered_map<const sdk::X3DNode *, std::unique_ptr<x3d_doc_node>> handles{};
  x3d::c_api::TextPool text{};
  // PROTO instances out of the scene whose body peers and ROUTEs were dropped.
  std::unordered_set<const sdk::X3DNode *> retired{};
  x3d::codec::ParseLimits limits{}; // of the load; a session inherits them

  sdk::X3DDocument &doc() { return editor ? editor->document() : document; }
  const sdk::X3DDocument &doc() const { return editor ? editor->document() : document; }
  sdk::X3DDocument take() { return editor ? editor->take() : std::move(document); }
};

struct x3d_doc_node {
  x3d_doc *doc;
  std::shared_ptr<sdk::X3DNode> node;
};

struct x3d_diagnostics {
  struct Entry {
    x3d_diagnostic_category category;
    x3d_diagnostic_severity severity;
    std::string message;
    uint32_t line = 0;
  };
  std::vector<Entry> entries;
};

struct x3d_cancel {
  std::atomic<bool> requested{false};
};

struct x3d_node {
  const x3d_session *session;
  std::string def;
  sdk::NodeId id; // the node named when the handle was issued
  // A node x3d_session_create_nodes made, held until it is first placed; the
  // handle is detached until then.
  mutable std::shared_ptr<sdk::X3DNode> unplaced = {};
};

struct x3d_tile_selection {
  x3d::tiles::Selection selected;
};

struct x3d_session {
  struct PendingEvent {
    const x3d_node *node = nullptr; // null for `step`
    std::string field = {};
    runtime::FieldValue value = runtime::FieldValue{};
    bool viewpointSelection = false;
    std::optional<runtime::X3DExecutionContext::ViewpointStep> step = {};
    std::optional<int> layer = {};
  };

  mutable x3d::c_api::CallGate gate;
  bool busy = false;
  std::vector<runtime::SceneTextProblem> createProblems = {}; // of the last created text
  bool failed = false;
  // The first failure of a tick, extraction or audio render, kept for
  // x3d_session_failure and the X3D_ERR_SESSION_FAILED message.
  x3d_status failureStatus = X3D_OK;
  std::string failureMessage;
  mutable bool inHook = false; // inside a callback that may not use the session
  const x3d_cancel *cancel = nullptr;
  bool needsSnapshot = false; // a snapshot or delta was cancelled
  std::optional<double> lastTick;
  // Handle caches and the views below are filled by read-only calls.
  mutable std::unordered_map<std::string, std::vector<std::unique_ptr<x3d_node>>> nodes;
  std::vector<PendingEvent> pending;
  // Destinations of events a cancelled tick handed to the native queue: kept
  // alive until the next tick delivers them.
  std::vector<std::shared_ptr<sdk::X3DNode>> heldTargets;
  // Runtime listener ids this API issued; only these may be removed through it.
  std::unordered_set<x3d_listener_id> listeners;
  std::unordered_set<uint32_t> liveItems;
  // Handles for nodes without a DEF name (viewpoints), one per identity. They
  // stay allocated until destroy so a host's stale pointer is never dangling.
  mutable std::unordered_map<sdk::NodeId, std::unique_ptr<x3d_node>> anonymous;
  mutable std::vector<x3d_pick_step> pickSteps, itemSteps;
  // The LOD hierarchy of each splat mesh a handle was given for, until the
  // session drops the mesh.
  mutable std::map<std::weak_ptr<const sdk::MeshData>, std::shared_ptr<x3d::c_api::SplatTree>,
                   std::owner_less<>> splatTrees;
  mutable x3d::c_api::TextPool text;
  // RenderedTexture output urls handed out since the last extraction, tick or
  // edit, by index.
  struct RenderedTextureUrls {
    std::vector<std::string> text;
    std::vector<x3d_string> views;
    std::string baseUrl;
  };
  mutable std::unordered_map<std::size_t, RenderedTextureUrls> renderedTextureUrls;
  // What x3d_session_font_library_count found.
  struct FontLibraryText {
    runtime::extract::FontLibraryDesc desc;
    std::vector<x3d_string> urls;
  };
  mutable std::vector<FontLibraryText> fontLibraries;
  // The movies as x3d_session_movie_at lists them, until the next tick or edit.
  struct MovieEntry {
    runtime::extract::MovieDesc desc;
    std::vector<x3d_string> urls;
  };
  mutable std::optional<std::vector<MovieEntry>> movies;
  // What sceneViewpoints() returned, until the next call that can change the
  // session: a host reads the list with several calls per viewpoint.
  mutable std::optional<std::vector<sdk::ViewpointDesc>> viewpoints;
  // The same for the bounding boxes to display.
  mutable std::optional<std::vector<runtime::extract::BoundingBoxDisplayDesc>> boxes;
  // What x3d_session_show_tiles put under each parent.
  std::unordered_map<sdk::NodeId, runtime::ManagedChildren> tiles;
  x3d_interaction interaction = 0;
  const sdk::AnchorActivation *anchorCandidate = nullptr;
  x3d_browser_handler browserHandler = nullptr;
  void *browserUser = nullptr;
  x3d::codec::ParseLimits loadLimits; // the document's, without its cancel and deadline
  // How a replaceWorld document loads its Inline and EXTERNPROTO urls: the
  // session's resource handler, else the local file system.
  runtime::extract::AssetResolver worldAssets;
  std::shared_ptr<runtime::SoundSystem> sound;
  std::shared_ptr<runtime::ext::CaveInputSystem> room; // set with x3d_load_options.extensions
  // How much of each Script's log x3d_session_script_log has returned.
  std::unordered_map<const sdk::X3DNode *, std::size_t> scriptLogRead;
  // Destroy the native observer before its captured session state.
  std::unique_ptr<sdk::RuntimeSession> runtime;
#if defined(X3D_C_X3DRC)
  // The server removes its observers while the runtime is still alive.
  struct Remote;
  std::unique_ptr<Remote> remote;
#endif
};

namespace x3d::c_api {
// An owned texture descriptor with stable views for x3d_texture_data.
struct TextureCopy {
  x3d_texture_slot slot = X3D_TEXTURE_SLOT_BASE_COLOR;
  x3d_texture_source source = X3D_TEXTURE_SOURCE_URL;
  std::vector<std::string> urls;
  std::vector<x3d_string> urlViews;
  std::string baseUrl;
  uint32_t texcoordSet = 0;
  bool repeatS = true, repeatT = true;
  std::vector<uint8_t> rgba;
  uint32_t width = 0, height = 0, depth = 0;
  uint32_t components = 0;
  uint64_t target = 0;
  uint64_t movie = 0;
  std::string multiMode;
  std::string multiSource, multiFunction;
  std::array<float, 3> multiColor{1, 1, 1};
  float multiAlpha = 1;
  std::vector<TextureCopy> stages;
  runtime::extract::ExtendedSamplerParams sampler;
  bool hasTexCoordGen = false;
  x3d_tex_coord_gen_mode texCoordGenMode = X3D_TEXGEN_SPHERE;
  std::vector<float> texCoordGenParameter;
  // Column-major, as the C structs carry them.
  std::array<float, 9> generatedTransform{1, 0, 0, 0, 1, 0, 0, 0, 1};
  std::array<float, 16> texture3DMatrix{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  uint64_t refreshGeneration = 0;
  uint64_t refresh = 0;
  std::weak_ptr<sdk::X3DNode> sourceNode; // x3d_material_texture_node
};
} // namespace x3d::c_api

struct x3d_shader {
  struct Field {
    x3d_field_value value;
    std::vector<x3d::c_api::TextureCopy> textures;
  };
  runtime::extract::ShaderProgramDesc desc;
  std::vector<Field> fields;
  runtime::extract::MaterialDesc material; // the placement's textures only
};

struct x3d_shader_translation {
  runtime::extract::ShaderTranslation text;
  std::vector<std::optional<x3d::c_api::TextureCopy>> textures; // one per sampler
};

namespace x3d::c_api {

extern thread_local char lastError[1024];
extern thread_local uint32_t lastErrorLine; // 0 unless the input did not parse
x3d_status fail(x3d_status status, const char *message, uint32_t line = 0) noexcept;

// The gates this thread took inside the boundary() calls now on its stack.
std::vector<CallGate *> &enteredGates() noexcept;

// Take `gate` for the current boundary() call, or re-enter it from a callback
// on the thread that holds it. X3D_ERR_BUSY while another thread holds it.
// Returns false on re-entry.
bool enterGate(CallGate &gate, const char *what);
// Give back, now, a gate this boundary() call took (before freeing its owner).
void leaveGate(CallGate &gate) noexcept;

// Releases, when a boundary() call returns, the gates it took.
class GateScope {
public:
  GateScope() noexcept : mark_(enteredGates().size()) {}
  ~GateScope() {
    auto &gates = enteredGates();
    while (gates.size() > mark_) {
      gates.back()->owner.store(std::thread::id{}, std::memory_order_release);
      gates.pop_back();
    }
  }
  GateScope(const GateScope &) = delete;
  GateScope &operator=(const GateScope &) = delete;

private:
  std::size_t mark_;
};

// `fn` throws what fails. For an answer that hosts get for most items, as "no
// shader program", it can return fail(...) instead, and X3D_OK: an exception
// takes some microseconds.
template <class F>
x3d_status boundary(F &&fn, x3d_status runtimeError = X3D_ERR_INTERNAL) noexcept {
  const GateScope gates;
  try {
    if constexpr (std::is_same_v<decltype(fn()), x3d_status>) {
      if (const x3d_status status = fn(); status != X3D_OK) return status;
    } else {
      fn();
    }
    lastError[0] = '\0';
    lastErrorLine = 0;
    return X3D_OK;
  } catch (const Error &e) {
    return fail(e.status, e.message);
  } catch (const OwnedError &e) {
    return fail(e.status, e.message.c_str(), e.line);
  } catch (const x3d::OperationCancelled &e) {
    return fail(X3D_ERR_CANCELLED, e.what());
  } catch (const x3d::ParseResourceLimitError &e) {
    return fail(X3D_ERR_LIMIT, e.what());
  } catch (const std::bad_alloc &e) {
    return fail(X3D_ERR_MEMORY, e.what());
  } catch (const std::length_error &e) {
    return fail(X3D_ERR_LIMIT, e.what());
  } catch (const x3d::ParseError &e) {
    return fail(runtimeError, e.what(), e.line());
  } catch (const std::runtime_error &e) {
    return fail(runtimeError, e.what());
  } catch (const std::exception &e) {
    return fail(X3D_ERR_INTERNAL, e.what());
  } catch (...) {
    return fail(X3D_ERR_INTERNAL, "unexpected exception");
  }
}

// A header enumeration that numbers the values of an SDK one in order, from 1.
template <class Wire, class Native> constexpr Wire fromOne(Native value) {
  return static_cast<Wire>(static_cast<int32_t>(value) + 1);
}

template <class T> T &required(T *pointer) {
  require(pointer, X3D_ERR_ARGUMENT, "required pointer is null");
  return *pointer;
}

template <class T> T &output(T *pointer) {
  auto &value = required(pointer);
  value = {};
  return value;
}

inline x3d_string viewOf(std::string_view text) { return {text.data(), text.size()}; }

// A NUL-terminated malloc copy for an x3d_buffer the caller frees.
inline x3d_buffer ownedBuffer(std::string_view bytes) {
  auto *data = static_cast<uint8_t *>(std::malloc(bytes.size() + 1));
  if (!data) throw std::bad_alloc();
  if (!bytes.empty()) std::memcpy(data, bytes.data(), bytes.size());
  data[bytes.size()] = 0;
  return {data, bytes.size()};
}

// Take the session's gate for this call (see CallGate). Returns false when a
// callback re-enters a call on its own thread.
inline bool enterSession(const x3d_session &session) {
  return enterGate(session.gate, "session is in use by another thread");
}

template <class Session> Session &checkedSession(Session *pointer) {
  auto &session = required(pointer);
  enterSession(session);
  require(!session.inHook, X3D_ERR_BUSY, "no session calls from this callback");
  if (session.failed)
    throw OwnedError{X3D_ERR_SESSION_FAILED,
                     "session failed and must be destroyed: " + session.failureMessage};
  if constexpr (!std::is_const_v<Session>) {
    session.viewpoints.reset();
    session.boxes.reset();
  }
  return session;
}

// Pointers into the scene as it was end here: before a tick or a live edit.
inline void dropBorrowedText(x3d_session &session) {
  session.text.transients.clear();
  session.renderedTextureUrls.clear();
  session.fontLibraries.clear();
  session.movies.reset();
}

inline void requireIdle(const x3d_session &session) {
  require(!session.busy, X3D_ERR_BUSY, "session is already advancing or extracting");
}

// A failed SDK advance/extraction can leave partial native state.
class SessionOperation {
public:
  explicit SessionOperation(x3d_session &session) : session_(session) {
    requireIdle(session_);
    session_.busy = true;
  }

  ~SessionOperation() {
    session_.failed = !completed_;
    session_.busy = false;
    session_.viewpoints.reset();
    session_.boxes.reset();
  }

  void complete() { completed_ = true; }

private:
  x3d_session &session_;
  bool completed_ = false;
};

// boundary() for a call that may fail its session: the first failure's status
// and message are kept on the session. The outer call holds the session's
// gate, so the record is made before another thread can enter.
template <class F> x3d_status sessionBoundary(x3d_session *session, F &&fn) noexcept {
  return boundary([&] {
    if (session) enterSession(*session);
    const x3d_status status = boundary(std::forward<F>(fn));
    if (status == X3D_OK) return;
    if (session && session->failed && session->failureStatus == X3D_OK) {
      session->failureStatus = status;
      session->failureMessage = lastError;
    }
    throw OwnedError{status, lastError, lastErrorLine};
  });
}

// boundary() for a call that fills a struct of `size` bytes, as the caller
// knows it: the members that fit are copied and the rest of it is zero, all of
// it on failure.
template <class T, class F> x3d_status fill(T *out, std::size_t size, F &&fn) noexcept {
  if (out) std::memset(static_cast<void *>(out), 0, size);
  return boundary([&] {
    require(out && size, X3D_ERR_ARGUMENT, "output struct or its size is missing");
    T full{};
    fn(full);
    std::memcpy(static_cast<void *>(out), &full, std::min(size, sizeof full));
  });
}

// The struct_size of a struct the caller filled.
inline std::size_t declaredSize(const void *in) {
  uint32_t size;
  std::memcpy(&size, in, sizeof size);
  require(size >= sizeof size, X3D_ERR_ARGUMENT, "struct_size is not set");
  return size;
}

// A caller's struct with the members past its struct_size zero, which selects
// their defaults. All zero for NULL.
template <class T> T given(const T *in) {
  static_assert(offsetof(T, struct_size) == 0 && sizeof(T::struct_size) == sizeof(uint32_t));
  T full{};
  if (in) std::memcpy(static_cast<void *>(&full), in, std::min(declaredSize(in), sizeof full));
  return full;
}

// Entry `index` of a caller's array, stepped by the struct_size its first
// entry declares and every entry must repeat.
template <class T> T givenAt(const T *array, std::size_t index) {
  const std::size_t stride = declaredSize(array);
  require(stride <= PTRDIFF_MAX / (index + 1), X3D_ERR_ARGUMENT, "struct_size is too large");
  const auto *at = reinterpret_cast<const T *>(reinterpret_cast<const unsigned char *>(array) +
                                               index * stride);
  require(declaredSize(at) == stride, X3D_ERR_ARGUMENT, "struct_size differs across the array");
  return given(at);
}

// The float array inside a vector of plain float structs, or NULL when empty.
template <class V> const float *floatsOf(const std::vector<V> &values) {
  static_assert(std::is_standard_layout_v<V> && std::is_trivially_copyable_v<V> &&
                sizeof(V) % sizeof(float) == 0 && alignof(V) == alignof(float));
  return values.empty() ? nullptr : reinterpret_cast<const float *>(values.data());
}

// A caller's limit: 0 keeps the default in `target`.
template <class T> void limit(T &target, uint64_t value) {
  if (value) target = static_cast<T>(std::min<uint64_t>(value, std::numeric_limits<T>::max()));
}

// A Budget from a caller's cancel flag and timeout (seconds; <= 0: none).
x3d::Budget budgetFor(const x3d_cancel *cancel, double timeout);

// AUTO is Unknown. Throws for a value that is no input encoding.
sdk::Encoding parseEncoding(x3d_encoding encoding);

/// The host's rendering properties, and one browser option it honours.
runtime::RenderingProperties renderingPropertiesOf(const x3d_rendering_properties &properties);
void offerOption(runtime::BrowserState &state, const char *name, const char *value);

runtime::extract::AssetResolver assetResolverFor(x3d_resource_handler handler, void *user,
                                                 size_t limit = SIZE_MAX);
/// Expands the ext EXTERNPROTOs when `extensions` is set; X3D_ERR_UNSUPPORTED
/// when the library has no ext layer.
x3d::codec::ProtoResolverDecorator extensionDecorator(bool extensions);
/// Document loaders over the handler, or over local files under `base`.
x3d::codec::AssetDocumentResolvers documentLoaders(x3d_resource_handler handler, void *user,
                                                   const std::string &base, bool extensions,
                                                   x3d::codec::InlineExternProtos mode,
                                                   size_t limit = SIZE_MAX);

#if defined(X3D_HAVE_PHYSICS)
void configurePhysics(sdk::SessionOptions &options, const x3d_session_options &opts);
#endif
void enableAudio(x3d_session &session, sdk::SessionOptions &options,
                 runtime::extract::AssetResolver &&resolveAsset, const x3d_session_options &opts);
void configureDis(sdk::SessionOptions &options, const x3d_session_options &opts);
void configureScripts(x3d_session &session, sdk::SessionOptions &options, const x3d_session_options &opts);
void configureExternalGeometry(x3d_session &session, sdk::SessionOptions &options,
                               const x3d_session_options &opts);
/// Attach the room and tracked-device input of a document loaded with extensions.
void installRoomInput(x3d_session &session);
/// The linked Script engine and rigid-body backend, or null without one.
const char *scriptEngineName() noexcept;
const char *physicsBackendName() noexcept;
/// The Script engine this build links (QuickJS or Duktape), or null.
std::shared_ptr<runtime::ScriptEngine> makeScriptEngine();

std::shared_ptr<sdk::X3DNode> resolve(const x3d_session &session, const x3d_node &handle);
std::shared_ptr<sdk::X3DNode> checkedNode(const x3d_session &session, const x3d_node *pointer);
/// A stable handle for `node`: its DEF binding when it has one, else an
/// anonymous handle that follows the node until it is detached.
const x3d_node *handleFor(const x3d_session &session, const std::shared_ptr<sdk::X3DNode> &node);
/// With the identity the node had when it was reported: detached if it has left
/// the scene since.
const x3d_node *handleFor(const x3d_session &session, sdk::NodeId id, const sdk::X3DNode *node);
const x3d_node *handleFor(const x3d_session &session, const sdk::X3DNode *node);
x3d_access accessOf(x3d::core::AccessType access);

/// `view` as the runtime's optional index, checked to have an eye.
std::optional<std::size_t> drawView(const x3d_session &session, uint32_t view);
/// The host's view for a tick or a visibility test.
runtime::ViewVolume viewVolumeOf(const x3d_view &view);

const sdk::RenderItem &checkedItem(const x3d_session &session, uint32_t id);
TextureCopy copyTexture(const runtime::extract::TextureRef &ref);
x3d_texture_data textureView(const TextureCopy &t);
std::unique_ptr<x3d_shader> copyShader(const runtime::extract::ShaderProgramDesc &desc);
/// What an x3d_shader_validator or x3d_shader_stage_compiler returned.
runtime::extract::ShaderValidation shaderVerdict(uint8_t verdict, const char *error);
x3d_shader_stage_data shaderStageView(const runtime::extract::ShaderStageDesc &stage);

inline void copy3(float out[3], const x3d::core::SFColor &c) { out[0] = c.r; out[1] = c.g; out[2] = c.b; }
inline void copy3(float out[3], const x3d::core::SFVec3f &v) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }

inline void copyViewport(float out[4], const runtime::extract::ViewportFractions &v) {
  out[0] = v.left;
  out[1] = v.right;
  out[2] = v.bottom;
  out[3] = v.top;
}

inline void copyBounds(x3d_bounds &out, const runtime::Aabb &box) {
  out.empty = box.empty ? 1 : 0;
  if (box.empty) return;
  copy3(out.min, box.min);
  copy3(out.max, box.max);
}

inline void copyMatrix(float out[16], const runtime::Mat4 &m) { std::copy(m.m.begin(), m.m.end(), out); }

} // namespace x3d::c_api

#endif
