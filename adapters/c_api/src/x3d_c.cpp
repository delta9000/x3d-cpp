#include "field_value.hpp"

#include "FieldRead.hpp"
#include "FieldValue.hpp"
#include "PathConfine.hpp"
#include "Texture3D.hpp"
#include "GeometryBounds.hpp"
#include "Layering.hpp"
#include "NavigationSystem.hpp"
#include "SoundSystem.hpp"
#include "ViewDependentSystem.hpp"
#include "Volume.hpp"
#include "X3DProtoClone.hpp"
#include "dsp/BuiltinDspBackend.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/nodes/NavigationInfo.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"
#include "x3d/sdk.hpp"
#include "x3d/tiles.hpp"
#include "AssetDocumentResolvers.hpp"
#include "ImportInlineResolver.hpp"
#include "io/file/FileResolver.hpp"
#include "io/wav/WavDecoder.hpp"
#if defined(__EMSCRIPTEN__) && !defined(X3D_C_LINK_BUILTIN_DSP)
// The standalone web targets compile the adapter sources directly and
// link only the core runtime. Include the same tile implementation here.
#include "dsp/BuiltinDspBackend.cpp"
#include "tiles/Metadata.cpp"
#include "tiles/Subtree.cpp"
#include "tiles/TileContainer.cpp"
#include "tiles/TileTree.cpp"
#include "tiles/Tileset.cpp"
#endif
#if defined(X3D_HAVE_PHYSICS)
#include "x3d/physics.hpp"
#endif
#if defined(X3D_C_SCRIPT_HOST)
#include "x3drc/script_host.hpp"
#endif
#if defined(X3D_C_SCRIPT_QUICKJS)
#include "QuickJsBackend.hpp"
#elif defined(X3D_C_SCRIPT_ECMASCRIPT)
#include "EcmaScriptBackend.hpp"
#endif

#include "SceneInfo.hpp"
#include "X3DProtoExpand.hpp"
#include "FieldTypeMatch.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <limits>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
namespace runtime = x3d::runtime;
namespace tiles = x3d::tiles;
using x3d::c_api::Error;
using x3d::c_api::require;
using x3d::core::AccessType;
using x3d::core::FieldInfo;

struct x3d_doc_node;

struct x3d_doc {
  sdk::X3DDocument document;
  std::string baseDir;
  x3d::codec::ProtoDeclarationResolver pendingProtoResolver{};
  runtime::InlineResolver deferredInlineResolver{};
  // Edit state, made on the first edit call: the builder then owns the
  // document. One handle per node, kept until the document is freed.
  std::unique_ptr<sdk::SceneBuilder> editor{};
  std::unordered_map<const sdk::X3DNode *, std::unique_ptr<x3d_doc_node>> handles{};
  std::array<std::string, 4> scratch{}; // strings handed out by the last call
  // PROTO instances out of the scene whose body peers and ROUTEs were dropped.
  std::unordered_set<const sdk::X3DNode *> retired{};

  sdk::X3DDocument &doc() { return editor ? editor->document() : document; }
  const sdk::X3DDocument &doc() const { return editor ? editor->document() : document; }
  sdk::X3DDocument take() { return editor ? editor->take() : std::move(document); }
};

struct x3d_doc_node {
  x3d_doc *doc;
  std::shared_ptr<sdk::X3DNode> node;
};

struct x3d_cancel {
  std::atomic<bool> requested{false};
};

struct x3d_tileset {
  tiles::Tileset controller;
  const std::thread::id thread = std::this_thread::get_id();
  bool busy = false;
};

struct x3d_tile_selection {
  tiles::Selection selected;
};

struct x3d_diagnostics {
  struct Entry {
    x3d_diagnostic_category category;
    x3d_diagnostic_severity severity;
    std::string message;
  };
  std::vector<Entry> entries;
};

struct x3d_node {
  const x3d_session *session;
  std::string def;
  sdk::NodeId id; // the node named when the handle was issued
};

struct x3d_session {
  struct PendingEvent {
    const x3d_node *node;
    std::string field;
    runtime::FieldValue value;
    bool viewpointSelection = false;
  };

  const std::thread::id thread = std::this_thread::get_id();
  bool busy = false;
  bool failed = false;
  bool inHook = false; // inside a shader, glyph or script-host callback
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
  mutable std::vector<x3d_pick_step> pickSteps;
  mutable std::string viewpointDescription, viewpointType, targetDescription, nodeType, fieldName;
  // Views handed out by x3d_session_rendered_texture.
  mutable runtime::extract::RenderedTextureDesc renderedTexture;
  mutable std::vector<x3d_string> renderedTextureUrls;
  x3d_anchor_handler anchorHandler = nullptr;
  void *anchorUser = nullptr;
  const sdk::AnchorActivation *anchorCandidate = nullptr;
  x3d_browser_handler browserHandler = nullptr;
  void *browserUser = nullptr;
  // How a replaceWorld document loads its Inline and EXTERNPROTO urls: the
  // session's resource handler, else the local file system.
  runtime::extract::AssetResolver worldAssets;
  std::shared_ptr<runtime::SoundSystem> sound;
  // Destroy the native observer before its captured session state.
  std::unique_ptr<sdk::RuntimeSession> runtime;
};

// One replaceWorld request, valid during the browser handler.
struct x3d_world {
  const runtime::BrowserRequest *request;
  const x3d_session *session;
};

struct x3d_mesh {
  runtime::extract::MeshRef source;
  std::vector<float> positions;
  std::vector<float> normals;
  std::vector<std::vector<float>> texcoordSets;
  std::vector<float> glyphTexcoords;
  std::vector<float> colors;
  std::vector<float> tangents;
  std::vector<float> texcoords3;
  std::vector<std::vector<float>> texcoordSets3;
  // §31.4.2 streams with one value per vertex, pointing into `source`.
  std::vector<const runtime::extract::MeshData::VertexAttribute *> attributes;
};

namespace x3d::c_api {
// An owned texture descriptor with stable views for x3d_texture_data.
struct TextureCopy {
  x3d_texture_slot slot = X3D_TEXTURE_BASE_COLOR;
  x3d_texture_source source = X3D_TEXTURE_URL;
  std::vector<std::string> urls;
  std::vector<x3d_string> urlViews;
  std::string baseUrl;
  uint32_t texcoordSet = 0;
  bool repeatS = true, repeatT = true;
  std::vector<uint8_t> rgba;
  uint32_t width = 0, height = 0, depth = 0;
  uint32_t components = 0;
  uint64_t target = 0;
  std::string multiMode;
  std::string multiSource, multiFunction;
  std::array<float, 3> multiColor{1, 1, 1};
  float multiAlpha = 1;
  std::vector<TextureCopy> stages;
  runtime::extract::ExtendedSamplerParams sampler;
  bool hasTexCoordGen = false;
  x3d_tex_coord_gen_mode texCoordGenMode = X3D_TEXGEN_SPHERE;
  std::vector<float> texCoordGenParameter;
  std::array<float, 9> generatedTransform{1, 0, 0, 0, 1, 0, 0, 0, 1};
  std::array<float, 16> texture3DMatrix{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  uint64_t refreshGeneration = 0;
};
} // namespace x3d::c_api

struct x3d_material {
  runtime::extract::MaterialDesc desc;
  bool volumeBoxDefault = false;
  std::vector<x3d::c_api::TextureCopy> textures;
  std::unique_ptr<x3d_material> back;
};

struct x3d_shader {
  struct Field {
    x3d_field_value value;
    std::vector<x3d::c_api::TextureCopy> textures;
  };
  runtime::extract::ShaderProgramDesc desc;
  std::vector<Field> fields;
};

struct x3d_lights {
  std::vector<runtime::extract::LightDesc> lights;
};

struct x3d_environment {
  bool hasBackground = false;
  std::vector<float> skyColor, skyAngle, groundColor, groundAngle;
  float transparency = 0;
  runtime::Mat4 orientation = runtime::Mat4::identity();
  runtime::extract::FogDesc fog;
  bool headlight = true;
  std::vector<std::optional<x3d::c_api::TextureCopy>> faces;
};

struct x3d_delta {
  sdk::RenderDelta changes;
};

struct x3d_projectors {
  const x3d_session *session = nullptr;
  std::vector<runtime::extract::ProjectorDesc> list;
  std::vector<x3d::c_api::TextureCopy> textures;
};

struct x3d_generated_cube_maps {
  std::vector<runtime::extract::GeneratedCubeMapDesc> list;
};

struct x3d_environment_lights {
  struct Placement {
    int32_t layer;
    uint64_t target;
  };
  const x3d_session *session = nullptr;
  std::vector<runtime::extract::EnvironmentLightDesc> list;
  std::vector<std::optional<x3d::c_api::TextureCopy>> diffuse, specular;
  std::vector<Placement> placements;
};

struct x3d_particles {
  x3d_particle_type type = X3D_PARTICLE_QUAD;
  std::size_t count = 0;
  std::vector<float> positions, velocities, sizes, ages, lifetimes, colors, texcoords;
};

struct x3d_volume {
  x3d_volume_data data{};
  std::vector<float> surfaceValues;
  std::vector<uint8_t> segmentEnabled;
  std::vector<x3d::c_api::TextureCopy> textures;
  std::vector<x3d_volume_style_data> styles;
};

struct x3d_splats {
  std::size_t count = 0;
  std::vector<float> scales, rotations, opacities, sh;
  int32_t shDegree = 0;
  bool linearColor = false;
};

namespace {

thread_local char lastError[1024]{};

x3d_status fail(x3d_status status, const char *message) noexcept {
  std::snprintf(lastError, sizeof lastError, "%s", message);
  return status;
}

// A failure whose message is not a literal.
struct OwnedError {
  x3d_status status;
  std::string message;
};

template <class F>
x3d_status boundary(F &&fn, x3d_status runtimeError = X3D_ERR_INTERNAL) noexcept {
  try {
    fn();
    lastError[0] = '\0';
    return X3D_OK;
  } catch (const Error &e) {
    return fail(e.status, e.message);
  } catch (const OwnedError &e) {
    return fail(e.status, e.message.c_str());
  } catch (const x3d::OperationCancelled &e) {
    return fail(X3D_ERR_CANCELLED, e.what());
  } catch (const x3d::ParseResourceLimitError &e) {
    return fail(X3D_ERR_LIMIT, e.what());
  } catch (const std::bad_alloc &e) {
    return fail(X3D_ERR_MEMORY, e.what());
  } catch (const std::length_error &e) {
    return fail(X3D_ERR_LIMIT, e.what());
  } catch (const std::runtime_error &e) {
    return fail(runtimeError, e.what());
  } catch (const std::exception &e) {
    return fail(X3D_ERR_INTERNAL, e.what());
  } catch (...) {
    return fail(X3D_ERR_INTERNAL, "unexpected exception");
  }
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

x3d_string viewOf(std::string_view text) { return {text.data(), text.size()}; }

void checkThread(const x3d_session &session) {
  require(session.thread == std::this_thread::get_id(), X3D_ERR_THREAD,
          "session belongs to another thread");
}

template <class Session> Session &checkedSession(Session *pointer) {
  auto &session = required(pointer);
  checkThread(session);
  require(!session.inHook, X3D_ERR_BUSY, "no session calls from a shader, glyph or script-host callback");
  require(!session.failed, X3D_ERR_SESSION_FAILED, "session failed and must be destroyed");
  return session;
}

void requireIdle(const x3d_session &session) {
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
  }

  void complete() { completed_ = true; }

private:
  x3d_session &session_;
  bool completed_ = false;
};

sdk::Encoding parseEncoding(x3d_encoding encoding) {
  switch (encoding) {
  case X3D_ENCODING_AUTO: return sdk::Encoding::Unknown;
  case X3D_ENCODING_XML: return sdk::Encoding::XML;
  case X3D_ENCODING_CLASSIC: return sdk::Encoding::ClassicVRML;
  case X3D_ENCODING_JSON: return sdk::Encoding::JSON;
  default: throw Error{X3D_ERR_ARGUMENT, "unknown input encoding"};
  }
}

std::string serialize(const sdk::X3DDocument &doc, x3d_encoding encoding) {
  switch (encoding) {
  case X3D_ENCODING_XML: return sdk::XmlWriter{}.writeDocument(doc);
  case X3D_ENCODING_CLASSIC: return sdk::VrmlWriter{}.writeDocument(doc);
  case X3D_ENCODING_JSON: return sdk::JsonWriter{}.writeDocument(doc);
  default: throw Error{X3D_ERR_ARGUMENT, "output requires XML, ClassicVRML, or JSON"};
  }
}

// Live while the node is in the scene and its DEF still names it.
std::shared_ptr<sdk::X3DNode> resolve(const x3d_session &session, const x3d_node &handle) {
  // An anonymous handle (no DEF name) follows its node until it is detached.
  const auto &context = session.runtime->context();
  auto node = handle.def.empty() ? context.lockById(handle.id) : session.runtime->scene().resolve(handle.def);
  if (node && !context.isStaticDescendant(node.get()) && session.runtime->nodeById(handle.id) == node.get())
    return node;
  return {};
}

std::shared_ptr<sdk::X3DNode> checkedNode(const x3d_session &session, const x3d_node *pointer) {
  const auto &handle = required(pointer);
  require(handle.session == &session, X3D_ERR_ARGUMENT, "node belongs to another session");
  auto node = resolve(session, handle);
  require(bool(node), X3D_ERR_DETACHED, "DEF binding has been detached");
  return node;
}

FieldInfo findField(const x3d_session &session, const sdk::X3DNode &node, const char *name) {
  require(name && *name, X3D_ERR_ARGUMENT, "field name is empty");
  auto &context = session.runtime->context();
  if (auto iface = context.protoFieldInfo(node, name)) return std::move(*iface);
  if (auto field = runtime::findEffectiveField(node, context.authorFields(), name)) return std::move(*field);
  throw Error{X3D_ERR_NOT_FOUND, "unknown field"};
}

// A stable handle for `node`: its DEF binding when it has one, else an
// anonymous handle that follows the node until it is detached.
template <class Id>
const x3d_node *handleFor(const x3d_session &session, Id id, const sdk::X3DNode *node) {
  const std::string &def = node->getDEF();
  if (!def.empty() && session.runtime->scene().resolve(def).get() == node) {
    auto &handles = session.nodes[def];
    if (handles.empty() || handles.back()->id != id)
      handles.push_back(std::make_unique<x3d_node>(x3d_node{&session, def, id}));
    return handles.back().get();
  }
  auto &slot = session.anonymous[id];
  if (!slot) slot = std::make_unique<x3d_node>(x3d_node{&session, std::string{}, id});
  return slot.get();
}

const x3d_node *handleFor(const x3d_session &session, const std::shared_ptr<sdk::X3DNode> &node) {
  return handleFor(session, session.runtime->idOf(node), node.get());
}

// A node the extractor reports by address (one it found in the scene).
const x3d_node *handleFor(const x3d_session &session, const sdk::X3DNode *node) {
  return handleFor(session, session.runtime->idOf(node), node);
}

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
      replace ? X3D_BROWSER_REPLACE_WORLD : X3D_BROWSER_LOAD_URL,
      script, urls.data(), urls.size(), parameters.data(), parameters.size(),
      request.baseUrl.c_str(), replace ? &world : nullptr};
  session.browserHandler(session.browserUser, &view);
}

runtime::NavigationSystem &navigationOf(const x3d_session &session) {
  const auto &nav = session.runtime->navigation();
  require(bool(nav), X3D_ERR_UNSUPPORTED, "session was created without interactive input");
  return *nav;
}

void requireInteractive(const x3d_session &session) { (void)navigationOf(session); }

// The scene's viewpoints in document order (each node once). Every call walks
// the current scene, so indices from count, enumeration, binding and
// x3d_navigation_data::bound_viewpoint always agree.
std::vector<std::shared_ptr<sdk::X3DNode>> viewpointsOf(const x3d_session &session) {
  std::vector<std::shared_ptr<sdk::X3DNode>> viewpoints;
  std::unordered_set<const sdk::X3DNode *> seen;
  const auto &scene = session.runtime->scene();
  const auto &context = session.runtime->context();
  const auto peers = runtime::protoPeersInSceneOrder(scene);
  std::function<void(const std::shared_ptr<sdk::X3DNode> &, std::size_t)> walk =
      [&](const std::shared_ptr<sdk::X3DNode> &node, std::size_t depth) {
        if (!node || depth >= x3d::kMaxNestingDepth || !seen.insert(node.get()).second) return;
        if (dynamic_cast<const x3d::nodes::X3DViewpointNode *>(node.get()))
          viewpoints.push_back(node);
        runtime::forEachSceneChild(scene.expandedInlineScenes, *node,
            [&](const FieldInfo &, const std::shared_ptr<sdk::X3DNode> &c) { walk(c, depth + 1); });
        const auto placement = peers.find(node.get());
        if (placement != peers.end())
          for (const auto *peer : placement->second) walk(context.sceneNodeRef(peer), depth + 1);
      };
  for (const auto &root : scene.rootNodes) walk(root, 0);
  std::unordered_set<const sdk::X3DNode *> placed;
  for (const auto &[primary, secondaries] : peers)
    placed.insert(secondaries.begin(), secondaries.end());
  for (const auto &peer : scene.protoPeerNodes)
    if (!placed.contains(peer.get())) walk(peer, 0);
  return viewpoints;
}

// The owning pointer of a ViewpointGroup the runtime reported, found in the
// same scene walk viewpointsOf uses.
std::shared_ptr<sdk::X3DNode> sceneNodeOf(const x3d_session &session, const sdk::X3DNode *target) {
  std::shared_ptr<sdk::X3DNode> found;
  std::unordered_set<const sdk::X3DNode *> seen;
  const auto &scene = session.runtime->scene();
  std::function<void(const std::shared_ptr<sdk::X3DNode> &, std::size_t)> walk =
      [&](const std::shared_ptr<sdk::X3DNode> &node, std::size_t depth) {
        if (found || !node || depth >= x3d::kMaxNestingDepth || !seen.insert(node.get()).second)
          return;
        if (node.get() == target) {
          found = node;
          return;
        }
        runtime::forEachSceneChild(scene.expandedInlineScenes, *node,
            [&](const FieldInfo &, const std::shared_ptr<sdk::X3DNode> &c) { walk(c, depth + 1); });
      };
  for (const auto &root : scene.rootNodes) walk(root, 0);
  for (const auto &peer : scene.protoPeerNodes) walk(peer, 0);
  return found;
}

x3d_nav_mode navModeOf(runtime::NavigationMode mode) {
  switch (mode) {
  case runtime::NavigationMode::None: return X3D_NAV_NONE;
  case runtime::NavigationMode::Examine: return X3D_NAV_EXAMINE;
  case runtime::NavigationMode::Fly: return X3D_NAV_FLY;
  case runtime::NavigationMode::Walk: return X3D_NAV_WALK;
  case runtime::NavigationMode::Lookat: return X3D_NAV_LOOKAT;
  case runtime::NavigationMode::Explore: return X3D_NAV_EXPLORE;
  }
  return X3D_NAV_NONE;
}

x3d_access accessOf(AccessType access) {
  switch (access) {
  case AccessType::InitializeOnly: return X3D_ACCESS_INITIALIZE_ONLY;
  case AccessType::InputOnly: return X3D_ACCESS_INPUT_ONLY;
  case AccessType::OutputOnly: return X3D_ACCESS_OUTPUT_ONLY;
  case AccessType::InputOutput: return X3D_ACCESS_INPUT_OUTPUT;
  }
  return X3D_ACCESS_INPUT_OUTPUT;
}

x3d_field_desc describe(const x3d_session &session, const FieldInfo &field) {
  session.fieldName = field.x3dName;
  return {session.fieldName.c_str(), x3d::c_api::typeTag(field), accessOf(field.access)};
}

x3d_status queueInput(x3d_session *pointer, const x3d_node *handle, const char *name,
                      const x3d_value *value, bool event) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    auto field = findField(session, *node, name);
    require(field.isWritable() &&
                (field.access == AccessType::InputOutput ||
                 (event && field.access == AccessType::InputOnly)),
            X3D_ERR_NOT_WRITABLE, "field does not accept this kind of host input");
    auto input = x3d::c_api::copyInput(field, required(value));
    session.pending.push_back({handle, std::move(field.x3dName), std::move(input)});
  });
}

x3d_status extract(x3d_session *pointer, x3d_delta **out, bool snapshot) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    requireIdle(session);
    require(snapshot || !session.needsSnapshot, X3D_ERR_CANCELLED,
            "an extraction was cancelled: call x3d_session_snapshot");
    auto delta = std::make_unique<x3d_delta>();
    SessionOperation operation(session);
    try {
      delta->changes = snapshot ? session.runtime->fullSnapshot() : session.runtime->delta();
    } catch (const x3d::OperationCancelled &) {
      // The extractor re-baselines on the next full snapshot; until then its
      // item table may be half rebuilt, so no item is live.
      session.needsSnapshot = true;
      session.liveItems.clear();
      operation.complete();
      throw;
    }
    session.needsSnapshot = false;
    if (snapshot) session.liveItems.clear();
    for (const auto id : delta->changes.removed) session.liveItems.erase(id);
    session.liveItems.insert(delta->changes.added.begin(), delta->changes.added.end());
    result = delta.release();
    operation.complete();
  });
}

const sdk::RenderItem &checkedItem(const x3d_session &session, uint32_t id) {
  require(session.liveItems.contains(id), X3D_ERR_NOT_FOUND, "render item is not live");
  return session.runtime->extractor().item(id);
}

std::vector<float> flatten(const std::vector<x3d::core::SFVec3f> &source) {
  std::vector<float> result;
  require(source.size() <= result.max_size() / 3, X3D_ERR_LIMIT, "mesh exceeds the array size limit");
  result.reserve(source.size() * 3);
  for (const auto &vertex : source) result.insert(result.end(), {vertex.x, vertex.y, vertex.z});
  return result;
}

template <class V, std::size_t N>
std::vector<float> flattenN(const std::vector<V> &source, float (*get)(const V &, std::size_t)) {
  std::vector<float> result;
  require(source.size() <= result.max_size() / N, X3D_ERR_LIMIT, "mesh exceeds the array size limit");
  result.reserve(source.size() * N);
  for (const auto &v : source)
    for (std::size_t i = 0; i < N; ++i) result.push_back(get(v, i));
  return result;
}

/// The texture coordinate sets copyMesh keeps for `m`.
std::size_t texcoordSetCount(const runtime::extract::MeshData &m) {
  const std::size_t n = m.positions.size();
  if (m.texcoordSets.empty())
    return !m.isGlyphMesh && m.texcoords.size() == n && n ? 1 : 0;
  return static_cast<std::size_t>(std::count_if(m.texcoordSets.begin(), m.texcoordSets.end(),
                                                [n](const auto &set) { return set.size() == n; }));
}

/// Point every texture at a set the mesh has: a stage past the last set uses
/// the last one (§18.4.3), as the SDK's own samplers do.
void clampTexcoordSets(x3d_material &material, std::size_t sets) {
  const uint32_t last = sets ? static_cast<uint32_t>(sets - 1) : 0;
  std::function<void(x3d::c_api::TextureCopy &)> clamp = [&](x3d::c_api::TextureCopy &t) {
    t.texcoordSet = std::min(t.texcoordSet, last);
    for (auto &stage : t.stages) clamp(stage);
  };
  for (auto &t : material.textures) clamp(t);
  if (material.back) clampTexcoordSets(*material.back, sets);
}

std::unique_ptr<x3d_mesh> copyMesh(runtime::extract::MeshRef source) {
  using namespace x3d::core;
  const auto &m = *source;
  auto mesh = std::make_unique<x3d_mesh>();
  const std::size_t n = m.positions.size();
  mesh->positions = flatten(m.positions);
  if (m.hasNormals && m.normals.size() == n) mesh->normals = flatten(m.normals);
  const auto uv = [](const SFVec2f &v, std::size_t i) { return i == 0 ? v.x : v.y; };
  const auto str = [](const SFVec3f &v, std::size_t i) {
    return i == 0 ? v.x : i == 1 ? v.y : v.z;
  };
  if (m.isGlyphMesh && m.texcoords.size() == n && n)
    mesh->glyphTexcoords = flattenN<SFVec2f, 2>(m.texcoords, uv);
  if (!m.texcoordSets.empty()) {
    for (std::size_t i = 0; i < m.texcoordSets.size(); ++i) {
      const auto &set = m.texcoordSets[i];
      if (set.size() != n) continue;
      mesh->texcoordSets.push_back(flattenN<SFVec2f, 2>(set, uv));
      if (!m.texcoordSets3.empty()) {
        const auto &set3 = m.texcoordSets3[std::min(i, m.texcoordSets3.size() - 1)];
        auto &dest = mesh->texcoordSets3.emplace_back();
        if (set3.size() == n && n) dest = flattenN<SFVec3f, 3>(set3, str);
      }
    }
  } else if (!m.isGlyphMesh && m.texcoords.size() == n && n) {
    mesh->texcoordSets.push_back(flattenN<SFVec2f, 2>(m.texcoords, uv));
  }
  if (m.hasColors && m.colors.size() == n)
    mesh->colors = flattenN<SFColorRGBA, 4>(m.colors, [](const SFColorRGBA &c, std::size_t i) {
      return i == 0 ? c.r : i == 1 ? c.g : i == 2 ? c.b : c.a;
    });
  if (m.hasTangents && m.tangents.size() == n)
    mesh->tangents = flattenN<SFVec4f, 4>(m.tangents, [](const SFVec4f &t, std::size_t i) {
      return i == 0 ? t.x : i == 1 ? t.y : i == 2 ? t.z : t.w;
    });
  if (m.texcoords3.size() == n && n)
    mesh->texcoords3 = flattenN<SFVec3f, 3>(m.texcoords3, str);
  for (const auto &attribute : m.vertexAttributes)
    if (attribute.components && attribute.values.size() / attribute.components == n &&
        attribute.values.size() % attribute.components == 0)
      mesh->attributes.push_back(&attribute);
  mesh->source = std::move(source);
  return mesh;
}

x3d::c_api::TextureCopy copyTexture(const runtime::extract::TextureRef &ref) {
  using Ref = runtime::extract::TextureRef;
  x3d::c_api::TextureCopy t;
  switch (ref.slot) {
  case Ref::Slot::BaseColor: t.slot = X3D_TEXTURE_BASE_COLOR; break;
  case Ref::Slot::Normal: t.slot = X3D_TEXTURE_NORMAL; break;
  case Ref::Slot::Emissive: t.slot = X3D_TEXTURE_EMISSIVE; break;
  case Ref::Slot::Occlusion: t.slot = X3D_TEXTURE_OCCLUSION; break;
  case Ref::Slot::MetallicRoughness: t.slot = X3D_TEXTURE_METALLIC_ROUGHNESS; break;
  case Ref::Slot::Specular: t.slot = X3D_TEXTURE_SPECULAR; break;
  case Ref::Slot::Diffuse: t.slot = X3D_TEXTURE_DIFFUSE; break;
  case Ref::Slot::Shininess: t.slot = X3D_TEXTURE_SHININESS; break;
  case Ref::Slot::Ambient: t.slot = X3D_TEXTURE_AMBIENT; break;
  }
  t.urls.assign(ref.url.begin(), ref.url.end());
  t.baseUrl = ref.baseUrl;
  t.texcoordSet = static_cast<uint32_t>(std::max(0, ref.channel));
  t.repeatS = ref.repeatS;
  t.repeatT = ref.repeatT;
  if (ref.multiStage) { // the defaults below for a texture that is not a MultiTexture stage
    t.multiMode = ref.multiMode;
    t.multiSource = ref.multiSource;
    t.multiFunction = ref.multiFunction;
    t.multiColor = {ref.multiColor.r, ref.multiColor.g, ref.multiColor.b};
    t.multiAlpha = ref.multiAlpha;
  }
  t.sampler = ref.extSampler;
  t.hasTexCoordGen = ref.hasTexCoordGen;
  t.refreshGeneration = ref.refreshGeneration;
  if (ref.hasTexCoordGen) {
    t.texCoordGenMode = static_cast<x3d_tex_coord_gen_mode>(ref.texCoordGen.mode) + 1;
    t.texCoordGenParameter = ref.texCoordGen.parameter;
  }
  t.generatedTransform = runtime::extract::makeTextureTransform3x3(ref.generatedTransform);
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c) t.texture3DMatrix[r * 4 + c] = ref.texture3DMatrix.matrix[r][c];
  const auto copyStages = [&](const std::vector<Ref> &stages) {
    for (const auto &stage : stages) t.stages.push_back(copyTexture(stage));
  };
  switch (ref.source) {
  case Ref::Source::Url:
  case Ref::Source::Buffer: t.source = X3D_TEXTURE_URL; break;
  case Ref::Source::Inline: {
    t.source = X3D_TEXTURE_PIXELS;
    const auto &image = ref.inlinePixels;
    const int c = image.numComponents;
    if (image.width > 0 && image.height > 0 && c >= 1 && c <= 4 &&
        image.data.size() >= std::size_t(image.width) * image.height * c) {
      t.width = static_cast<uint32_t>(image.width);
      t.height = static_cast<uint32_t>(image.height);
      t.depth = 1;
      t.components = static_cast<uint32_t>(c);
      t.rgba.resize(std::size_t(t.width) * t.height * 4);
      for (std::size_t i = 0, n = std::size_t(t.width) * t.height; i < n; ++i) {
        const unsigned char *p = image.data.data() + i * c;
        uint8_t *q = t.rgba.data() + i * 4;
        q[0] = p[0];
        q[1] = c >= 3 ? p[1] : p[0];
        q[2] = c >= 3 ? p[2] : p[0];
        q[3] = c == 2 ? p[1] : c == 4 ? p[3] : 255;
      }
    }
    break;
  }
  case Ref::Source::Movie: t.source = X3D_TEXTURE_MOVIE; break;
  case Ref::Source::Multi: t.source = X3D_TEXTURE_MULTI; copyStages(ref.multiStages); break;
  case Ref::Source::Cube:
    if (ref.generatedCube.node) {
      t.source = X3D_TEXTURE_GENERATED_CUBE;
      t.width = t.height = static_cast<uint32_t>(std::max(0, ref.generatedCube.size));
      t.target = reinterpret_cast<std::uintptr_t>(ref.generatedCube.node);
    } else {
      t.source = X3D_TEXTURE_CUBE;
      copyStages(ref.cubeFaces);
    }
    break;
  case Ref::Source::Tex3D: {
    t.source = X3D_TEXTURE_3D;
    if (!ref.tex3dSlices.empty()) copyStages(ref.tex3dSlices);
    // A ComposedTexture3D also carries its composed volume once every slice is
    // decoded: x3d_volume_texture has no stage accessor.
    if (auto volume = runtime::extract::volumeOf(ref)) {
      t.width = volume->width;
      t.height = volume->height;
      t.depth = volume->depth;
      t.components = volume->components;
      t.rgba = std::move(volume->rgba);
    }
    break;
  }
  case Ref::Source::Rendered:
    t.source = X3D_TEXTURE_RENDERED;
    t.width = static_cast<uint32_t>(std::max(0, ref.rendered.width));
    t.height = static_cast<uint32_t>(std::max(0, ref.rendered.height));
    t.target = reinterpret_cast<std::uintptr_t>(ref.rendered.node);
    break;
  }
  if (ref.source != Ref::Source::Tex3D && t.rgba.empty() &&
      ref.resolvedPixels.ready() && ref.resolvedPixels.pixels) {
    const auto &px = *ref.resolvedPixels.pixels;
    const std::size_t layers = std::max<uint32_t>(1, px.layers);
    if (px.rgba.size() == std::size_t(px.width) * px.height * 4 * layers) {
      t.rgba = px.rgba;
      t.width = px.width;
      t.height = px.height;
      t.depth = static_cast<uint32_t>(layers);
      t.components = px.components;
    }
  }
  t.urlViews.reserve(t.urls.size());
  for (const auto &url : t.urls) t.urlViews.push_back({url.data(), url.size()});
  return t;
}

std::unique_ptr<x3d_material> copyMaterial(const runtime::extract::MaterialDesc &desc,
                                           bool volumeBoxDefault) {
  auto material = std::make_unique<x3d_material>();
  material->desc = desc;
  material->volumeBoxDefault = volumeBoxDefault;
  material->desc.backMaterial.reset();
  for (const auto &ref : desc.textures) material->textures.push_back(copyTexture(ref));
  if (desc.backMaterial) material->back = copyMaterial(*desc.backMaterial, volumeBoxDefault);
  return material;
}

// The GLSL uniform form of a shader field (Annex I Table I.3), as the
// x3d_shader_field_data comment lists it; 0 for a type without one.
x3d_field_type uniformTag(x3d::core::X3DFieldType type) {
  using T = x3d::core::X3DFieldType;
  switch (type) {
  case T::SFFloat: case T::SFDouble: case T::SFTime: return X3D_SFFLOAT;
  case T::MFFloat: case T::MFDouble: case T::MFTime: return X3D_MFFLOAT;
  case T::SFInt32: return X3D_SFINT32;
  case T::MFInt32: case T::SFImage: case T::MFImage: return X3D_MFINT32;
  case T::SFBool: return X3D_SFBOOL;
  case T::MFBool: return X3D_MFBOOL;
  case T::SFString: return X3D_SFSTRING;
  case T::SFVec2f: case T::SFVec2d: return X3D_SFVEC2F;
  case T::MFVec2f: case T::MFVec2d: return X3D_MFVEC2F;
  case T::SFVec3f: case T::SFVec3d: return X3D_SFVEC3F;
  case T::MFVec3f: case T::MFVec3d: return X3D_MFVEC3F;
  case T::SFVec4f: case T::SFVec4d: case T::SFRotation: case T::SFQuaternion: return X3D_SFVEC4F;
  case T::MFVec4f: case T::MFVec4d: case T::MFRotation: case T::MFQuaternion: return X3D_MFVEC4F;
  case T::SFColor: return X3D_SFCOLOR;
  case T::MFColor: return X3D_MFCOLOR;
  case T::SFColorRGBA: return X3D_SFCOLORRGBA;
  case T::MFColorRGBA: return X3D_MFCOLORRGBA;
  case T::SFMatrix3f: case T::SFMatrix3d: return X3D_SFMATRIX3F;
  case T::MFMatrix3f: case T::MFMatrix3d: return X3D_MFMATRIX3F;
  case T::SFMatrix4f: case T::SFMatrix4d: return X3D_SFMATRIX4F;
  case T::MFMatrix4f: case T::MFMatrix4d: return X3D_MFMATRIX4F;
  default: return 0;
  }
}

x3d_field_value uniformValue(const runtime::extract::ShaderFieldBinding &binding) {
  using runtime::extract::X3DFieldValue;
  const auto none = [] { return x3d_field_value{0, 0, std::vector<uint8_t>{}}; };
  const x3d_field_type tag = uniformTag(binding.type);
  if (!tag) return none();
  const bool multi = tag % 2 == 0; // MF tags are even
  if (!multi && std::holds_alternative<std::monostate>(binding.value.value)) return none();
  const std::vector<X3DFieldValue> single = multi ? std::vector<X3DFieldValue>{}
                                                  : std::vector<X3DFieldValue>{binding.value};
  const auto &values = multi ? binding.elements : single;
  const auto collect = [&]<class Wire, class Native>(auto &&wire) {
    std::vector<Wire> out;
    std::size_t count = 0;
    for (const auto &v : values)
      if (const auto *p = std::get_if<Native>(&v.value)) {
        out.push_back(wire(*p));
        ++count;
      }
    return x3d_field_value{tag, count, std::move(out)};
  };
  switch (tag) {
  case X3D_SFBOOL: case X3D_MFBOOL:
    return collect.template operator()<uint8_t, bool>([](bool b) { return uint8_t(b); });
  case X3D_SFINT32: case X3D_MFINT32:
    return collect.template operator()<int32_t, int>([](int i) { return int32_t(i); });
  case X3D_SFSTRING: {
    std::vector<std::string> text;
    for (const auto &v : values)
      if (const auto *p = std::get_if<std::string>(&v.value)) text.push_back(*p);
    if (text.empty()) return none();
    return x3d_field_value{tag, 1, x3d_field_value::Strings(std::move(text))};
  }
  default: break;
  }
  std::vector<float> out;
  std::size_t count = 0;
  for (const auto &v : values) {
    const std::size_t before = out.size();
    std::visit([&](const auto &x) {
      using V = std::decay_t<decltype(x)>;
      using namespace x3d::core;
      if constexpr (std::is_same_v<V, float>) out.push_back(x);
      else if constexpr (std::is_same_v<V, SFColor>) out.insert(out.end(), {x.r, x.g, x.b});
      else if constexpr (std::is_same_v<V, SFColorRGBA>) out.insert(out.end(), {x.r, x.g, x.b, x.a});
      else if constexpr (std::is_same_v<V, SFVec2f>) out.insert(out.end(), {x.x, x.y});
      else if constexpr (std::is_same_v<V, SFVec3f>) out.insert(out.end(), {x.x, x.y, x.z});
      else if constexpr (std::is_same_v<V, SFVec4f>) out.insert(out.end(), {x.x, x.y, x.z, x.w});
      else if constexpr (std::is_same_v<V, SFMatrix3f> || std::is_same_v<V, SFMatrix4f>)
        for (const auto &row : x.matrix) out.insert(out.end(), std::begin(row), std::end(row));
    }, v.value);
    if (out.size() != before) ++count;
  }
  if (!multi && count != 1) return none();
  return x3d_field_value{tag, count, std::move(out)};
}

std::unique_ptr<x3d_shader> copyShader(const runtime::extract::ShaderProgramDesc &desc) {
  auto shader = std::make_unique<x3d_shader>();
  shader->desc = desc;
  shader->fields.reserve(desc.fields.size());
  for (const auto &binding : desc.fields) {
    x3d_shader::Field field{uniformValue(binding), {}};
    for (const auto &ref : binding.textures) field.textures.push_back(copyTexture(ref));
    shader->fields.push_back(std::move(field));
  }
  return shader;
}

// x3d_shader_stage numbers the SDK stages in order, from 1.
static_assert(int(runtime::extract::ShaderStageDesc::Stage::TessEval) + 1 ==
              X3D_SHADER_TESS_EVALUATION);

x3d_shader_stage_data shaderStageView(const runtime::extract::ShaderStageDesc &stage) {
  return {static_cast<x3d_shader_stage>(stage.stage) + 1,
          {stage.source.data(), stage.source.size()}, stage.entryPoint.c_str()};
}

x3d_texture_data textureView(const x3d::c_api::TextureCopy &t) {
  x3d_texture_data out{};
  out.slot = t.slot;
  out.source = t.source;
  out.urls = t.urlViews.empty() ? nullptr : t.urlViews.data();
  out.url_count = t.urlViews.size();
  out.base_url = t.baseUrl.c_str();
  out.texcoord_set = t.texcoordSet;
  out.repeat_s = t.repeatS;
  out.repeat_t = t.repeatT;
  out.rgba = t.rgba.empty() ? nullptr : t.rgba.data();
  out.width = t.width;
  out.height = t.height;
  out.depth = t.depth;
  out.target = t.target;
  out.stage_count = t.stages.size();
  out.multi_mode = t.multiMode.c_str();
  const auto &sm = t.sampler;
  out.repeat_r = sm.repeatR;
  // The SDK enums are in header order, starting at 0.
  out.boundary_mode[0] = static_cast<x3d_boundary_mode>(sm.boundaryModeS) + 1;
  out.boundary_mode[1] = static_cast<x3d_boundary_mode>(sm.boundaryModeT) + 1;
  out.boundary_mode[2] = static_cast<x3d_boundary_mode>(sm.boundaryModeR) + 1;
  out.border_color[0] = sm.borderColor.r;
  out.border_color[1] = sm.borderColor.g;
  out.border_color[2] = sm.borderColor.b;
  out.border_color[3] = sm.borderColor.a;
  out.mag_filter = static_cast<x3d_mag_filter>(sm.magnificationFilter) + 1;
  out.min_filter = static_cast<x3d_min_filter>(sm.minificationFilter) + 1;
  out.generate_mipmaps = sm.generateMipmaps;
  out.anisotropic_degree = sm.anisotropicDegree;
  out.border_width = sm.borderWidth;
  out.texture_priority = sm.texturePriority;
  out.texture_compression = static_cast<x3d_texture_compression>(sm.textureCompression) + 1;
  out.multi_source = t.multiSource.c_str();
  out.multi_function = t.multiFunction.c_str();
  std::copy(t.multiColor.begin(), t.multiColor.end(), out.multi_color);
  out.multi_alpha = t.multiAlpha;
  out.components = t.components;
  out.has_tex_coord_gen = t.hasTexCoordGen;
  out.tex_coord_gen_mode = t.texCoordGenMode;
  out.tex_coord_gen_parameter =
      t.texCoordGenParameter.empty() ? nullptr : t.texCoordGenParameter.data();
  out.tex_coord_gen_parameter_count = t.texCoordGenParameter.size();
  std::copy(t.generatedTransform.begin(), t.generatedTransform.end(), out.generated_transform);
  std::copy(t.texture3DMatrix.begin(), t.texture3DMatrix.end(), out.texture3d_matrix);
  out.refresh_generation = t.refreshGeneration;
  return out;
}

// textureView maps the SDK sampler and generator enums by position.
namespace ex = runtime::extract;
static_assert(int(ex::BoundaryMode::MirroredRepeat) + 1 == X3D_BOUNDARY_MIRRORED_REPEAT);
static_assert(int(ex::MagFilter::Nicest) + 1 == X3D_MAG_NICEST);
static_assert(int(ex::MinFilter::Nicest) + 1 == X3D_MIN_NICEST);
static_assert(int(ex::TexCoordGenMode::SphereReflectLocal) + 1 == X3D_TEXGEN_SPHERE_REFLECT_LOCAL);
static_assert(int(ex::TextureCompression::Nicest) + 1 == X3D_TEXTURE_COMPRESSION_NICEST);

void copy3(float out[3], const x3d::core::SFColor &c) { out[0] = c.r; out[1] = c.g; out[2] = c.b; }
void copy3(float out[3], const x3d::core::SFVec3f &v) { out[0] = v.x; out[1] = v.y; out[2] = v.z; }

std::vector<float> flattenColors(const std::vector<x3d::core::SFColor> &colors) {
  std::vector<float> out;
  out.reserve(colors.size() * 3);
  for (const auto &c : colors) out.insert(out.end(), {c.r, c.g, c.b});
  return out;
}

void cameraData(const runtime::extract::CameraDesc &camera, x3d_camera_data &result) {
  std::copy(camera.viewMatrix.m.begin(), camera.viewMatrix.m.end(), result.view);
  result.field_of_view = camera.fieldOfView;
  result.near_plane = camera.nearPlane;
  result.far_plane = camera.farPlane;
  result.ortho = camera.ortho;
  const float defaults[4] = {-1, -1, 1, 1};
  for (std::size_t i = 0; i < 4; ++i)
    result.ortho_extent[i] =
        i < camera.orthoFieldOfView.size() ? camera.orthoFieldOfView[i] : defaults[i];
}

std::unique_ptr<x3d_environment> makeEnvironment(const runtime::extract::BackgroundDesc &bg,
                                                 const runtime::extract::FogDesc &fog,
                                                 bool headlight) {
  auto env = std::make_unique<x3d_environment>();
  env->hasBackground = bg.node != nullptr;
  env->skyColor = flattenColors(bg.skyColor);
  env->skyAngle = bg.skyAngle;
  env->groundColor = flattenColors(bg.groundColor);
  env->groundAngle = bg.groundAngle;
  env->transparency = bg.transparency;
  env->orientation = bg.orientation;
  for (const auto *face : {&bg.front, &bg.back, &bg.left, &bg.right, &bg.top, &bg.bottom}) {
    env->faces.push_back(runtime::extract::BackgroundDesc::authoredFace(*face)
                             ? std::optional(copyTexture(*face)) : std::nullopt);
  }
  env->fog = fog;
  env->headlight = headlight;
  return env;
}

x3d_fog_type fogType(runtime::extract::FogDesc::Type type) {
  return type == runtime::extract::FogDesc::Type::Exponential ? X3D_FOG_EXPONENTIAL
                                                              : X3D_FOG_LINEAR;
}

void copyViewport(float out[4], const runtime::extract::ViewportFractions &v) {
  out[0] = v.left;
  out[1] = v.right;
  out[2] = v.bottom;
  out[3] = v.top;
}

void copyMatrix(float out[16], const runtime::Mat4 &m) { std::copy(m.m.begin(), m.m.end(), out); }

// A texture field that the scene left NULL: a URL ref with no url and no content.
bool authoredTexture(const runtime::extract::TextureRef &ref) {
  using Source = runtime::extract::TextureRef::Source;
  return ref.source != Source::Url || !ref.url.empty() || ref.resolvedPixels.ready();
}

template <class Desc, class Applies>
void indicesFor(const std::vector<Desc> &list, const x3d_session *owner, const x3d_session *pointer,
                uint32_t id, uint32_t *indices, size_t capacity, size_t *count, Applies applies) {
  auto &total = output(count);
  require(indices || capacity == 0, X3D_ERR_ARGUMENT, "index buffer is null");
  const auto &session = checkedSession(pointer);
  require(owner == &session, X3D_ERR_ARGUMENT, "list belongs to another session");
  const auto &item = checkedItem(session, id);
  std::size_t n = 0;
  for (std::size_t i = 0; i < list.size(); ++i) {
    if (!applies(list[i], item)) continue;
    if (n < capacity) indices[n] = static_cast<uint32_t>(i);
    ++n;
  }
  total = n;
}

x3d_volume_style_kind styleKind(runtime::extract::VolumeStyle::Kind kind) {
  using K = runtime::extract::VolumeStyle::Kind;
  switch (kind) {
  case K::OpacityMap: return X3D_VOLUME_STYLE_OPACITY_MAP;
  case K::BoundaryEnhancement: return X3D_VOLUME_STYLE_BOUNDARY_ENHANCEMENT;
  case K::Cartoon: return X3D_VOLUME_STYLE_CARTOON;
  case K::Composed: return X3D_VOLUME_STYLE_COMPOSED;
  case K::EdgeEnhancement: return X3D_VOLUME_STYLE_EDGE_ENHANCEMENT;
  case K::Projection: return X3D_VOLUME_STYLE_PROJECTION;
  case K::SilhouetteEnhancement: return X3D_VOLUME_STYLE_SILHOUETTE_ENHANCEMENT;
  case K::Shaded: return X3D_VOLUME_STYLE_SHADED;
  case K::ToneMapped: return X3D_VOLUME_STYLE_TONE_MAPPED;
  case K::Blended: return X3D_VOLUME_STYLE_BLENDED;
  }
  throw Error{X3D_ERR_INTERNAL, "unknown volume style"};
}

x3d_volume_weight weightOf(runtime::extract::VolumeStyle::WeightFunction w) {
  using W = runtime::extract::VolumeStyle::WeightFunction;
  switch (w) {
  case W::Constant: return X3D_WEIGHT_CONSTANT;
  case W::Alpha1: return X3D_WEIGHT_ALPHA1;
  case W::Alpha2: return X3D_WEIGHT_ALPHA2;
  case W::OneMinusAlpha1: return X3D_WEIGHT_ONE_MINUS_ALPHA1;
  case W::OneMinusAlpha2: return X3D_WEIGHT_ONE_MINUS_ALPHA2;
  case W::Table: return X3D_WEIGHT_TABLE;
  }
  throw Error{X3D_ERR_INTERNAL, "unknown weight function"};
}

void copy4(float out[4], const x3d::core::SFColorRGBA &c) {
  out[0] = c.r;
  out[1] = c.g;
  out[2] = c.b;
  out[3] = c.a;
}

// Appends `styles` as one contiguous run of the flat table, then each one's
// children after it; returns the run's first index.
std::size_t flattenStyles(const std::vector<runtime::extract::VolumeStyle> &styles,
                          std::vector<x3d_volume_style_data> &flat) {
  using S = runtime::extract::VolumeStyle;
  const std::size_t first = flat.size();
  flat.resize(first + styles.size());
  for (std::size_t i = 0; i < styles.size(); ++i) {
    const S &s = styles[i];
    x3d_volume_style_data d{};
    d.kind = styleKind(s.kind);
    d.enabled = s.enabled;
    d.surface_normals = s.surfaceNormals;
    d.transfer_function = s.transferFunction;
    d.retained_opacity = s.retainedOpacity;
    d.boundary_opacity = s.boundaryOpacity;
    d.opacity_factor = s.opacityFactor;
    d.color_steps = s.colorSteps;
    copy4(d.orthogonal_color, s.orthogonalColor);
    copy4(d.parallel_color, s.parallelColor);
    copy4(d.edge_color, s.edgeColor);
    d.gradient_threshold = s.gradientThreshold;
    d.projection_type = s.projectionType == S::ProjectionType::Min       ? X3D_PROJECTION_MIN
                        : s.projectionType == S::ProjectionType::Average ? X3D_PROJECTION_AVERAGE
                                                                         : X3D_PROJECTION_MAX;
    d.intensity_threshold = s.intensityThreshold;
    d.silhouette_boundary_opacity = s.silhouetteBoundaryOpacity;
    d.silhouette_retained_opacity = s.silhouetteRetainedOpacity;
    d.silhouette_sharpness = s.silhouetteSharpness;
    d.lighting = s.lighting;
    d.shadows = s.shadows;
    d.henyey_greenstein = s.henyeyGreenstein;
    const runtime::extract::VolumeMaterial material = s.material.value_or(
        runtime::extract::VolumeMaterial{});
    d.has_material = s.material.has_value();
    copy3(d.diffuse, material.diffuseColor);
    copy3(d.specular, material.specularColor);
    copy3(d.emissive, material.emissiveColor);
    d.ambient_intensity = material.ambientIntensity;
    d.shininess = material.shininess;
    d.transparency = material.transparency;
    copy4(d.cool_color, s.coolColor);
    copy4(d.warm_color, s.warmColor);
    d.voxels = s.voxels;
    d.weight_constant1 = s.weightConstant1;
    d.weight_constant2 = s.weightConstant2;
    d.weight_function1 = weightOf(s.weightFunction1);
    d.weight_function2 = weightOf(s.weightFunction2);
    d.weight_transfer_function1 = s.weightTransferFunction1;
    d.weight_transfer_function2 = s.weightTransferFunction2;
    d.child_count = s.styles.size();
    flat[first + i] = d;
  }
  for (std::size_t i = 0; i < styles.size(); ++i)
    if (!styles[i].styles.empty()) {
      const std::size_t children = flattenStyles(styles[i].styles, flat);
      flat[first + i].first_child = children;
    }
  return first;
}

runtime::extract::LayerDesc layerAt(const x3d_session *pointer, size_t index) {
  auto layers = checkedSession(pointer).runtime->extractor().layers();
  require(index < layers.size(), X3D_ERR_NOT_FOUND, "no such layer");
  return std::move(layers[index]);
}
runtime::extract::RenderedTextureDesc renderedTextureAt(const x3d_session &session,
                                                        size_t index) {
  auto list = session.runtime->extractor().renderedTextures();
  require(index < list.size(), X3D_ERR_NOT_FOUND, "no such RenderedTexture");
  return std::move(list[index]);
}
// Exactly one well-formed UTF-8 encoded scalar value, NUL-terminated.
bool oneCodePoint(const char *text) {
  const auto *p = reinterpret_cast<const unsigned char *>(text);
  const unsigned char lead = p[0];
  std::size_t length = 0;
  uint32_t cp = 0;
  if (lead < 0x80) { length = 1; cp = lead; }
  else if (lead >= 0xC2 && lead <= 0xDF) { length = 2; cp = lead & 0x1Fu; }
  else if (lead >= 0xE0 && lead <= 0xEF) { length = 3; cp = lead & 0x0Fu; }
  else if (lead >= 0xF0 && lead <= 0xF4) { length = 4; cp = lead & 0x07u; }
  else return false;
  for (std::size_t i = 1; i < length; ++i) {
    if ((p[i] & 0xC0u) != 0x80u) return false;
    cp = (cp << 6) | (p[i] & 0x3Fu);
  }
  const uint32_t minimum[] = {0, 0, 0x80, 0x800, 0x10000};
  return lead != 0 && p[length] == 0 && cp >= minimum[length] && cp <= 0x10FFFF &&
         (cp < 0xD800 || cp > 0xDFFF);
}

x3d_topology topology(sdk::Topology value) {
  switch (value) {
  case sdk::Topology::Triangles: return X3D_TRIANGLES;
  case sdk::Topology::Lines: return X3D_LINES;
  case sdk::Topology::Points: return X3D_POINTS;
  }
  throw Error{X3D_ERR_INTERNAL, "unknown mesh topology"};
}

} // namespace

namespace {
std::shared_ptr<runtime::ScriptEngine> makeScriptEngine() {
#if defined(X3D_C_SCRIPT_QUICKJS)
  return std::make_shared<runtime::QuickJsBackend>();
#elif defined(X3D_C_SCRIPT_ECMASCRIPT)
  return std::make_shared<runtime::EcmaScriptBackend>();
#else
  return nullptr;
#endif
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
    return io(hook([&] { return host_.write(host_.user, link_, bytes.data(), bytes.size(), ms(deadline)); }));
  }
  Io read(std::string &into, Clock::time_point deadline) override {
    if (!open_) return Io::Closed;
    char buffer[65536];
    std::size_t size = 0;
    const auto status =
        hook([&] { return host_.read(host_.user, link_, buffer, sizeof buffer, &size, ms(deadline)); });
    if (status != X3D_SCRIPT_IO_OK) return io(status);
    if (size == 0) return Io::Timeout;
    into.append(buffer, std::min(size, sizeof buffer));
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

runtime::extract::AssetResolver assetResolverFor(x3d_resource_handler handler, void *user,
                                                 size_t limit = SIZE_MAX) {
  if (!handler) return nullptr;
  return [handler, user, limit](const std::string &url, runtime::extract::AssetKind kind) {
    using K = runtime::extract::AssetKind;
    x3d_resource_kind k = X3D_RESOURCE_INLINE;
    switch (kind) {
    case K::Inline: k = X3D_RESOURCE_INLINE; break;
    case K::ExternProto: k = X3D_RESOURCE_EXTERNPROTO; break;
    case K::Texture: k = X3D_RESOURCE_TEXTURE; break;
    case K::Movie: k = X3D_RESOURCE_MOVIE; break;
    case K::Audio: k = X3D_RESOURCE_AUDIO; break;
    case K::Shader: k = X3D_RESOURCE_SHADER; break;
    case K::Font: k = X3D_RESOURCE_FONT; break;
    case K::ExternalGeometry: k = X3D_RESOURCE_EXTERNAL_GEOMETRY; break;
    case K::Script: k = X3D_RESOURCE_SCRIPT; break;
    case K::Metadata: k = X3D_RESOURCE_METADATA; break;
    case K::Anchor: return runtime::extract::AssetResult::makeFailed(); // never fetched
    }
    const uint8_t *data = nullptr;
    size_t size = 0;
    switch (handler(user, url.c_str(), k, &data, &size)) {
    case X3D_RESOURCE_READY:
      if ((!data && size) || size > PTRDIFF_MAX)
        return runtime::extract::AssetResult::makeFailed();
      if (size > limit) throw std::runtime_error("resource exceeds the byte limit");
      return runtime::extract::AssetResult::makeReady(
          std::vector<std::uint8_t>(data, data + size));
    case X3D_RESOURCE_PENDING: return runtime::extract::AssetResult::makePending();
    default: return runtime::extract::AssetResult::makeFailed();
    }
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

namespace {
// A base given as a URL (a page in a browser) is kept as written; a filesystem base is made
// absolute. Hosts without a working directory (wasm without a filesystem) get an empty base.
std::string baseDirectory(const char *base_dir) {
  std::error_code ec;
  if (base_dir && *base_dir) {
    const std::string_view text(base_dir);
    if (text.find("://") != std::string_view::npos) return std::string(text);
    auto absolute = std::filesystem::absolute(base_dir, ec);
    return ec ? std::string(text) : absolute.string();
  }
  auto cwd = std::filesystem::current_path(ec);
  return ec ? std::string() : cwd.string();
}
} // namespace

extern "C" {

uint32_t x3d_abi_version(void) { return X3D_C_API_VERSION; }

const char *x3d_script_engine(void) {
#if defined(X3D_C_SCRIPT_QUICKJS)
  return "quickjs";
#elif defined(X3D_C_SCRIPT_ECMASCRIPT)
  return "ecmascript";
#else
  return nullptr;
#endif
}
const char *x3d_physics_backend(void) {
#if defined(X3D_HAVE_PHYSICS)
  return "jolt";
#else
  return nullptr;
#endif
}
const char *x3d_last_error(void) { return lastError; }

static void checkLoad(const sdk::LoadResult &loaded) {
  using Status = sdk::LoadResult::Status;
  switch (loaded.status) {
  case Status::Ok: return;
  case Status::IoError: throw OwnedError{X3D_ERR_IO, loaded.message};
  case Status::LimitExceeded: throw OwnedError{X3D_ERR_LIMIT, loaded.message};
  case Status::Cancelled: throw OwnedError{X3D_ERR_CANCELLED, loaded.message};
  case Status::Pending: throw OwnedError{X3D_PENDING, loaded.message};
  case Status::ParseError: break;
  }
  throw OwnedError{X3D_ERR_PARSE, loaded.message};
}

} // extern "C"

namespace {
// A field of a caller's options struct, or nullopt past its struct_size.
template <class Options, class T>
std::optional<T> optionField(const Options *opts, std::size_t offset, const T &value) {
  if (!opts || opts->struct_size < offset + sizeof(T)) return std::nullopt;
  return value;
}
#define X3D_LOAD_OPTION(opts, member) \
  optionField(opts, offsetof(x3d_load_options, member), (opts)->member)

struct LoadSettings {
  x3d::codec::ParseLimits limits;
  sdk::Encoding encoding = sdk::Encoding::Unknown;
  const char *baseDir = nullptr;
  x3d_resource_handler handler = nullptr;
  void *user = nullptr;
  bool deferExternProtos = false;
};

LoadSettings loadSettings(const x3d_load_options *opts) {
  LoadSettings settings;
  if (!opts) return settings;
  require(opts->struct_size >= offsetof(x3d_load_options, encoding) + sizeof(x3d_encoding),
          X3D_ERR_ARGUMENT, "x3d_load_options.struct_size is too small");
  settings.encoding = parseEncoding(opts->encoding);
  settings.baseDir = X3D_LOAD_OPTION(opts, base_dir).value_or(nullptr);
  settings.handler = X3D_LOAD_OPTION(opts, resource_handler).value_or(nullptr);
  settings.user = X3D_LOAD_OPTION(opts, resource_user).value_or(nullptr);
  settings.deferExternProtos = X3D_LOAD_OPTION(opts, defer_extern_protos).value_or(0) != 0;
  if (const auto *cancel = X3D_LOAD_OPTION(opts, cancel).value_or(nullptr))
    settings.limits.budget.cancel = &cancel->requested;
  const double timeout = X3D_LOAD_OPTION(opts, timeout_seconds).value_or(0.0);
  require(!std::isnan(timeout), X3D_ERR_ARGUMENT, "timeout_seconds is NaN");
  if (timeout > 0) {
    const auto now = std::chrono::steady_clock::now();
    const auto room = std::chrono::duration<double>(
        std::chrono::steady_clock::time_point::max() - now).count();
    if (timeout < room)
      settings.limits.budget.deadline =
          now + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                    std::chrono::duration<double>(timeout));
  }
  auto limit = [](std::size_t &target, std::optional<uint64_t> value) {
    if (value && *value)
      target = static_cast<std::size_t>(
          std::min<uint64_t>(*value, std::numeric_limits<std::size_t>::max()));
  };
  limit(settings.limits.maxInputBytes, X3D_LOAD_OPTION(opts, max_input_bytes));
  limit(settings.limits.maxDocumentDepth, X3D_LOAD_OPTION(opts, max_document_depth));
  limit(settings.limits.maxNodes, X3D_LOAD_OPTION(opts, max_nodes));
  limit(settings.limits.maxProtoInstances, X3D_LOAD_OPTION(opts, max_proto_instances));
  limit(settings.limits.maxInlineLoads, X3D_LOAD_OPTION(opts, max_inline_loads));
  limit(settings.limits.maxFieldElements, X3D_LOAD_OPTION(opts, max_field_elements));
  return settings;
}
#undef X3D_LOAD_OPTION

tiles::Limits tileLimits(const x3d_tileset_options *opts) {
  tiles::Limits limits;
#define X3D_TILE_LIMIT(field, member) \
  if (auto value = optionField(opts, offsetof(x3d_tileset_options, field), opts->field); \
      value && *value) limits.member = *value
  X3D_TILE_LIMIT(json_bytes, jsonBytes);
  X3D_TILE_LIMIT(content_bytes, contentBytes);
  X3D_TILE_LIMIT(resident_bytes, residentBytes);
  X3D_TILE_LIMIT(tiles, tiles);
  X3D_TILE_LIMIT(depth, depth);
  X3D_TILE_LIMIT(children, children);
  X3D_TILE_LIMIT(instances, instances);
  X3D_TILE_LIMIT(points, points);
  X3D_TILE_LIMIT(requests_per_tick, requestsPerTick);
  X3D_TILE_LIMIT(in_flight_requests, inFlightRequests);
  X3D_TILE_LIMIT(subtree_bits, subtreeBits);
  X3D_TILE_LIMIT(metadata_values, metadataValues);
#undef X3D_TILE_LIMIT
  return limits;
}

runtime::geo::OriginFrame tileOrigin(const x3d_tileset_options *opts) {
  runtime::geo::OriginFrame frame;
  const auto finiteVector = [](const double *v) {
    require(std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]),
            X3D_ERR_ARGUMENT, "non-finite tileset origin frame");
    return x3d::core::SFVec3d{v[0], v[1], v[2]};
  };
  if (opts->struct_size >= offsetof(x3d_tileset_options, origin) + sizeof opts->origin)
    frame.origin = finiteVector(opts->origin);
  if (const auto *basis = optionField(opts, offsetof(x3d_tileset_options, basis),
                                      opts->basis).value_or(nullptr)) {
    frame.rotateYUp = true;
    frame.basis = {finiteVector(basis), finiteVector(basis + 3), finiteVector(basis + 6)};
  }
  return frame;
}

x3d_tileset &idleTileset(x3d_tileset *pointer) {
  auto &set = required(pointer);
  require(set.thread == std::this_thread::get_id(), X3D_ERR_THREAD,
          "tileset belongs to another thread");
  require(!set.busy, X3D_ERR_BUSY, "tileset is already advancing");
  return set;
}

const tiles::Content &tileContent(const x3d_tile_selection *selection, size_t index) {
  const auto &contents = required(selection).selected.contents;
  require(index < contents.size(), X3D_ERR_NOT_FOUND, "tile content index is out of range");
  return *contents[index];
}

// A Scene copy aliases mutable nodes, including cached property tables.
// Clone the displayed graph once per document, preserving shared nodes and
// base URLs without retaining the tileset's resolver callbacks.
sdk::X3DDocument tileDocument(const runtime::Scene &source) {
  sdk::X3DDocument doc;
  doc.profile = source.sourceProfile.value_or(runtime::Profile::Full);
  if (source.sourceVersion) doc.version = source.sourceVersion->str();
  doc.head.components = source.sourceComponents;
  doc.head.units = source.sourceUnits;
  auto &scene = doc.scene;
  std::unordered_map<const sdk::X3DNode *, x3d::core::SFNode> clones;
  const runtime::CloneContext context{source.authorFields.get(), scene.authorFields.get(), {}};
  for (const auto &root : source.rootNodes)
    scene.rootNodes.push_back(runtime::deepClone(root, clones, context));
  for (const auto &[name, node] : source.defs)
    if (auto it = clones.find(node.get()); it != clones.end()) scene.define(name, it->second);
  for (const auto &[weak, base] : source.nodeBaseUrls) {
    if (auto node = weak.lock()) {
      if (auto it = clones.find(node.get()); it != clones.end())
        scene.nodeBaseUrls[it->second] = base;
    }
  }
  for (const auto &route : source.routes)
    scene.routes.emplace_back(route.fromNode, route.fromField, route.toNode, route.toField);
  return doc;
}

std::vector<x3d::core::SFNode> itemMetadata(const x3d_session &session, uint32_t item) {
  std::vector<x3d::core::SFNode> result;
  const auto &context = session.runtime->context();
  for (const auto *node : checkedItem(session, item).path) {
    auto owner = context.sceneNodeRef(node);
    if (owner && owner->getMetadata() && !context.isStaticDescendant(owner->getMetadata().get()))
      result.push_back(owner->getMetadata());
  }
  return result;
}

std::shared_ptr<x3d::nodes::MetadataSet> metadataSet(const x3d_session &session,
                                                     const x3d_node *handle) {
  auto set = std::dynamic_pointer_cast<x3d::nodes::MetadataSet>(checkedNode(session, handle));
  require(bool(set), X3D_ERR_TYPE, "expected a MetadataSet");
  return set;
}
} // namespace

extern "C" {

x3d_status x3d_tileset_create(const char *json, size_t size, const char *document_uri,
                              const x3d_tileset_options *opts, x3d_tileset **out) {
  return boundary([&] {
    auto &result = output(out);
    require(json && size && document_uri && *document_uri, X3D_ERR_ARGUMENT,
            "empty tileset JSON or document URI");
    require(opts && opts->struct_size >= offsetof(x3d_tileset_options, asset_user) + sizeof(void *),
            X3D_ERR_ARGUMENT, "x3d_tileset_options.struct_size is too small");
    require(opts->asset_handler, X3D_ERR_ARGUMENT, "missing tileset asset handler");
    const auto limits = tileLimits(opts);
    require(size <= limits.jsonBytes && size <= PTRDIFF_MAX, X3D_ERR_LIMIT,
            "tileset exceeds the JSON byte limit");
    auto assets = assetResolverFor(opts->asset_handler, opts->asset_user, limits.contentBytes);
    // Model urls go to the Inline handler, or to the asset handler without
    // one; glTF models, embedded GLBs included, are imported here.
    auto modelAssets = assets;
    if (auto handler = optionField(opts, offsetof(x3d_tileset_options, inline_handler),
                                   opts->inline_handler).value_or(nullptr)) {
      auto user = optionField(opts, offsetof(x3d_tileset_options, inline_user),
                              opts->inline_user).value_or(nullptr);
      modelAssets = assetResolverFor(handler, user, x3d::codec::ParseLimits{}.maxInputBytes);
    }
    auto models = runtime::importer::assetResolversWithGltf(std::move(modelAssets)).inlineScene;
    result = new x3d_tileset{tiles::Tileset({reinterpret_cast<const uint8_t *>(json), size},
        document_uri, std::move(assets), std::move(models), limits, tileOrigin(opts))};
  }, X3D_ERR_PARSE);
}

x3d_status x3d_tileset_destroy(x3d_tileset *set) {
  return boundary([&] {
    if (set) {
      idleTileset(set);
      delete set;
    }
  });
}

x3d_status x3d_tileset_tick(x3d_tileset *pointer, const x3d_tile_view *views, size_t count,
                            double maximum_error_pixels, x3d_tile_selection **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &set = idleTileset(pointer);
    std::array<tiles::View, 16> input;
    require(count <= input.size() && (!count || views), X3D_ERR_ARGUMENT, "invalid tile view array");
    // Use the caller's stride even when the library knows more view fields.
    const size_t stride = count ? views->struct_size : 0;
    constexpr auto minimum = offsetof(x3d_tile_view, height_pixels) + sizeof(double);
    require(!count || (stride >= minimum && stride <= PTRDIFF_MAX / count),
            X3D_ERR_ARGUMENT, "invalid x3d_tile_view.struct_size");
    for (size_t i = 0; i < count; ++i) {
      x3d_tile_view v{};
      std::memcpy(&v, reinterpret_cast<const uint8_t *>(views) + i * stride,
                  std::min(stride, sizeof v));
      require(v.struct_size == stride, X3D_ERR_ARGUMENT, "tile view sizes differ");
      input[i] = {{v.eye[0], v.eye[1], v.eye[2]}, v.vertical_fov, v.height_pixels, {}};
      if (const float *m = optionField(&v, offsetof(x3d_tile_view, world_to_clip),
                                       v.world_to_clip).value_or(nullptr))
        std::copy_n(m, 16, input[i].worldToClip.emplace().m.begin());
    }
    struct Reset {
      bool &busy;
      ~Reset() { busy = false; }
    } reset{set.busy};
    set.busy = true;
    result = new x3d_tile_selection{set.controller.tick({input.data(), count}, maximum_error_pixels)};
  }, X3D_ERR_ARGUMENT);
}

void x3d_tile_selection_free(x3d_tile_selection *selection) { delete selection; }

x3d_status x3d_tile_selection_pending(const x3d_tile_selection *selection, uint8_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(selection).selected.pending;
  });
}

x3d_status x3d_tile_selection_error_count(const x3d_tile_selection *selection, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(selection).selected.errors.size();
  });
}

x3d_status x3d_tile_selection_error(const x3d_tile_selection *selection, size_t index,
                                   x3d_string *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &errors = required(selection).selected.errors;
    require(index < errors.size(), X3D_ERR_NOT_FOUND, "tile error index is out of range");
    result = {errors[index].data(), errors[index].size()};
  });
}

x3d_status x3d_tile_selection_count(const x3d_tile_selection *selection, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(selection).selected.contents.size();
  });
}

x3d_status x3d_tile_selection_get(const x3d_tile_selection *selection, size_t index,
                                 x3d_tile_content *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &c = tileContent(selection, index);
    result = {{c.tilesetUri.data(), c.tilesetUri.size()}, {c.uri.data(), c.uri.size()},
              c.group.has_value(), c.group.value_or(0), c.placements.size()};
  });
}

x3d_status x3d_tile_selection_placement(const x3d_tile_selection *selection, size_t index,
                                       size_t placement, double out[16]) {
  return boundary([&] {
    require(out, X3D_ERR_ARGUMENT, "placement buffer is null");
    const auto &matrices = tileContent(selection, index).placements;
    require(placement < matrices.size(), X3D_ERR_NOT_FOUND, "tile placement index is out of range");
    std::copy_n(matrices[placement].begin(), 16, out);
  });
}

x3d_status x3d_tile_selection_document(const x3d_tile_selection *selection, size_t index,
                                      x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &c = tileContent(selection, index);
    auto base = x3d::codec::asset_document_detail::documentBaseDir(c.uri);
    result = new x3d_doc{tileDocument(*c.scene), std::move(base)};
  });
}

x3d_status x3d_session_item_metadata_count(const x3d_session *pointer, uint32_t item, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = itemMetadata(checkedSession(pointer), item).size();
  });
}

x3d_status x3d_session_item_metadata_get(const x3d_session *pointer, uint32_t item,
                                        size_t index, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto nodes = itemMetadata(session, item);
    require(index < nodes.size(), X3D_ERR_NOT_FOUND, "item metadata index is out of range");
    result = handleFor(session, nodes[index]);
  });
}

x3d_status x3d_session_metadata_count(const x3d_session *pointer, const x3d_node *set, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = metadataSet(checkedSession(pointer), set)->getValue().size();
  });
}

x3d_status x3d_session_metadata_get(const x3d_session *pointer, const x3d_node *set,
                                   size_t index, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto parent = metadataSet(session, set);
    const auto &values = parent->getValue();
    require(index < values.size() && values[index], X3D_ERR_NOT_FOUND, "missing metadata child");
    result = handleFor(session, values[index]);
  });
}

x3d_status x3d_session_feature_properties(const x3d_session *pointer, const x3d_node *table,
                                         size_t feature_id, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto row = tiles::featureProperties(*metadataSet(session, table), feature_id);
    require(bool(row), X3D_ERR_NOT_FOUND, "feature ID has no property row");
    result = handleFor(session, row);
  });
}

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

x3d_status x3d_doc_load_file(const char *path, x3d_doc **out) {
  return x3d_doc_load_file_with_options(path, nullptr, out);
}

x3d_status x3d_doc_load_file_with_options(const char *path, const x3d_load_options *options,
                                          x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    require(path && *path, X3D_ERR_ARGUMENT, "file path is empty");
    const auto settings = loadSettings(options);
    const auto file = std::filesystem::absolute(path);
    auto base = file.parent_path().string();
    auto loaded = sdk::loadFile(file.string(), "", settings.limits);
    checkLoad(loaded);
    result = new x3d_doc{std::move(loaded.document), std::move(base)};
  });
}

x3d_status x3d_doc_load_memory(const char *data, size_t size, x3d_encoding encoding,
                               const char *base_dir, x3d_doc **out) {
  return x3d_doc_load_memory_with_resources(data, size, encoding, base_dir, nullptr, nullptr,
                                            out);
}

x3d_status x3d_doc_load_memory_with_resources(const char *data, size_t size,
                                              x3d_encoding encoding, const char *base_dir,
                                              x3d_resource_handler handler, void *user,
                                              x3d_doc **out) {
  x3d_load_options options{};
  options.struct_size = sizeof options;
  options.encoding = encoding;
  options.base_dir = base_dir;
  options.resource_handler = handler;
  options.resource_user = user;
  return x3d_doc_load_memory_with_options(data, size, &options, out);
}

x3d_status x3d_doc_load_memory_with_options(const char *data, size_t size,
                                            const x3d_load_options *options, x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    require(data && size, X3D_ERR_ARGUMENT, "document bytes are empty");
    const auto settings = loadSettings(options);
    require(size <= settings.limits.maxInputBytes, X3D_ERR_LIMIT,
            "document exceeds the input byte limit");
    auto base = baseDirectory(settings.baseDir);
    sdk::LoadResult loaded;
    x3d::codec::ProtoDeclarationResolver pendingResolver;
    runtime::InlineResolver deferredInline;
    if (settings.handler) {
      const auto mode = settings.deferExternProtos ? x3d::codec::InlineExternProtos::Defer
                                                  : x3d::codec::InlineExternProtos::Wait;
      auto loaders = runtime::importer::assetResolversWithGltf(
          assetResolverFor(settings.handler, settings.user), sdk::Encoding::Unknown, {}, mode);
      loaded = sdk::loadDocument(std::string(data, size), settings.encoding, base, loaders.proto,
                                 loaders.inlineScene, settings.limits);
      if (settings.deferExternProtos && loaded.status == sdk::LoadResult::Status::Pending) {
        if (loaded.document.scene.canResumeExternProtos())
          pendingResolver = std::move(loaders.proto);
      }
      if (settings.deferExternProtos) deferredInline = std::move(loaders.inlineScene);
    } else {
      loaded = sdk::loadDocument(std::string(data, size), settings.encoding, base,
                                 settings.limits);
    }
    if (!pendingResolver) checkLoad(loaded);
    result = new x3d_doc{std::move(loaded.document), std::move(base), std::move(pendingResolver),
                         std::move(deferredInline)};
  });
}

void x3d_doc_free(x3d_doc *doc) { delete doc; }

x3d_status x3d_doc_write(const x3d_doc *doc, x3d_encoding encoding, x3d_buffer *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto text = serialize(required(doc).doc(), encoding);
    auto *data = static_cast<char *>(std::malloc(text.size() + 1));
    if (!data) throw std::bad_alloc();
    std::memcpy(data, text.c_str(), text.size() + 1);
    result = {data, text.size()};
  });
}

void x3d_buffer_free(x3d_buffer *buffer) {
  if (!buffer) return;
  std::free(buffer->data);
  *buffer = {};
}

x3d_status x3d_doc_validate(const x3d_doc *pointer, x3d_diagnostics **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &doc = required(pointer).doc();
    auto diagnostics = std::make_unique<x3d_diagnostics>();
    for (auto &d : sdk::validate(doc).diagnostics) {
      using Category = sdk::DiagnosticCategory;
      x3d_diagnostic_category category = X3D_DIAGNOSTIC_READER;
      switch (d.category) {
      case Category::Range: category = X3D_DIAGNOSTIC_RANGE; break;
      case Category::Proto: category = X3D_DIAGNOSTIC_PROTO; break;
      case Category::Inline: category = X3D_DIAGNOSTIC_INLINE; break;
      case Category::UnknownNode:
      case Category::Value:
      case Category::CyclicUse:
      case Category::UnknownField:
      case Category::Syntax:
      case Category::ProfileToken: category = X3D_DIAGNOSTIC_READER; break;
      case Category::Version: category = X3D_DIAGNOSTIC_VERSION; break;
      case Category::Route: category = X3D_DIAGNOSTIC_ROUTE; break;
      case Category::ProfileExceeded: category = X3D_DIAGNOSTIC_PROFILE; break;
      case Category::DuplicateMeta: category = X3D_DIAGNOSTIC_DUPLICATE_META; break;
      case Category::UnusedProto: category = X3D_DIAGNOSTIC_UNUSED_PROTO; break;
      case Category::IfsCoordIndex:
      case Category::IlsCoordIndex: category = X3D_DIAGNOSTIC_COORD_INDEX; break;
      case Category::HAnim: category = X3D_DIAGNOSTIC_HANIM; break;
      case Category::DefName: category = X3D_DIAGNOSTIC_DEF_NAME; break;
      }
      diagnostics->entries.push_back(
          {category,
           d.severity == sdk::DiagnosticSeverity::Error ? X3D_DIAGNOSTIC_ERROR
                                                        : X3D_DIAGNOSTIC_WARNING,
           std::move(d.message)});
    }
    result = diagnostics.release();
  });
}

x3d_status x3d_diagnostics_count(const x3d_diagnostics *diagnostics, size_t *out) {
  return boundary([&] {
    auto &count = output(out);
    count = required(diagnostics).entries.size();
  });
}

x3d_status x3d_diagnostics_get(const x3d_diagnostics *diagnostics, size_t index,
                               x3d_diagnostic *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &entries = required(diagnostics).entries;
    require(index < entries.size(), X3D_ERR_NOT_FOUND, "diagnostic index is out of range");
    const auto &entry = entries[index];
    result = {entry.category, entry.severity, entry.message.c_str()};
  });
}

void x3d_diagnostics_free(x3d_diagnostics *diagnostics) { delete diagnostics; }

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
    const auto has = [&](std::size_t offset, std::size_t size) {
      return opts && opts->struct_size >= offset + size;
    };
    if (opts)
      require(opts->struct_size >= minimumSize, X3D_ERR_ARGUMENT,
              "x3d_session_options.struct_size is too small");
    std::unique_ptr<x3d_doc> consumed(std::exchange(source, nullptr));
    auto session = std::make_unique<x3d_session>();
    sdk::SessionOptions options;
#if defined(X3D_HAVE_PHYSICS)
    if (!has(offsetof(x3d_session_options, disable_physics), sizeof(uint8_t)) ||
        !opts->disable_physics)
      options.physics.backend = sdk::makeJoltBackend();
#endif
    options.baseUrl = std::move(consumed->baseDir);
    options.protoResolver = std::move(consumed->pendingProtoResolver);
    const bool deferInlineExterns = bool(consumed->deferredInlineResolver);
    options.inlineResolver = deferInlineExterns ? std::move(consumed->deferredInlineResolver)
        : x3d::codec::makeLocalFileInlineResolver(options.baseUrl);
    if (opts) {
      options.interactive = opts->interactive != 0;
      session->anchorHandler = opts->anchor_handler;
      session->anchorUser = opts->anchor_user;
      if (opts->anchor_handler)
        options.anchorActivationHandler = [state = session.get()](const sdk::AnchorActivation &a) {
          withAnchorActivation(*state, a, [&](const auto *view) {
            state->anchorHandler(state->anchorUser, view);
          });
        };
    }
    if (has(offsetof(x3d_session_options, anchor_candidate_user), sizeof(void *)) &&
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
    if (has(offsetof(x3d_session_options, cancel), sizeof(const x3d_cancel *)) && opts->cancel) {
      session->cancel = opts->cancel;
      options.budget.cancel = &opts->cancel->requested;
    }
    if (has(offsetof(x3d_session_options, emit_collision_proxies), sizeof(uint8_t)))
      options.meshOptions.emitCollisionProxies = opts->emit_collision_proxies != 0;
    if (has(offsetof(x3d_session_options, resource_user), sizeof(void *)) &&
        opts->resource_handler) {
      options.assetResolver = assetResolverFor(opts->resource_handler, opts->resource_user);
      const auto mode = deferInlineExterns ? x3d::codec::InlineExternProtos::Defer
                                          : x3d::codec::InlineExternProtos::Wait;
      options.inlineResolver = runtime::importer::assetResolversWithGltf(
          options.assetResolver, sdk::Encoding::Unknown, {}, mode).inlineScene;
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
    if (has(offsetof(x3d_session_options, enable_audio), sizeof(uint64_t)) && opts->enable_audio) {
      session->sound = std::make_shared<runtime::SoundSystem>(
          std::make_shared<runtime::BuiltinDspBackend>());
      session->sound->setAssetResolver(std::move(resolveAsset));
      session->sound->setAudioDecoder(runtime::io::wav::makeWavDecoder());
      options.systems.push_back(session->sound);
    }
    if (has(offsetof(x3d_session_options, shader_user), sizeof(void *)) &&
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
    if (has(offsetof(x3d_session_options, glyph_user), sizeof(void *)) && opts->glyph_handler)
      options.meshOptions.fontMetrics = glyphMetricsFor(opts->glyph_handler, opts->glyph_user, session.get());
    if (has(offsetof(x3d_session_options, shader_stage_user), sizeof(void *)) &&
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
    if (has(offsetof(x3d_session_options, world_url), sizeof(const char *)) && opts->world_url)
      options.scripts.worldUrl = opts->world_url;
    if (has(offsetof(x3d_session_options, scripts), sizeof(uint8_t)) && opts->scripts) {
      const x3d_script_host *external =
          has(offsetof(x3d_session_options, script_host), sizeof(const x3d_script_host *)) ? opts->script_host
                                                                                            : nullptr;
      std::shared_ptr<runtime::ScriptEngine> engine;
      if (external) {
#if defined(X3D_C_SCRIPT_HOST)
        x3d_script_host host{};
        require(external->struct_size >= offsetof(x3d_script_host, user) + sizeof(void *), X3D_ERR_ARGUMENT,
                "x3d_script_host.struct_size is too small");
        std::memcpy(&host, external, std::min<std::size_t>(external->struct_size, sizeof host));
        require(host.open && host.write && host.read && host.close, X3D_ERR_ARGUMENT,
                "x3d_script_host needs open, write, read and close");
        x3d::x3drc::ScriptHostOptions hostOptions;
        hostOptions.language = "ecmascript";
        hostOptions.hostPerScript = true;
        hostOptions.hangLimit = std::chrono::milliseconds(0);
        hostOptions.link = [host, state = session.get()] {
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
      }
      require(engine != nullptr, X3D_ERR_UNSUPPORTED, "this library was built without a Script engine");
      options.scripts.engines.push_back(std::move(engine));
      options.scripts.sceneFactory = x3d::codec::makeStringSceneFactory();
      if (!options.assetResolverWithBase)
        options.scripts.resolver = runtime::io::file::makeFileResolver(options.baseUrl);
      if (has(offsetof(x3d_session_options, browser_user), sizeof(void *)) &&
          opts->browser_handler) {
        session->browserHandler = opts->browser_handler;
        session->browserUser = opts->browser_user;
        session->worldAssets = options.assetResolver;
        options.scripts.browserHandler = [state = session.get()](const runtime::BrowserRequest &r) {
          notifyBrowserRequest(*state, r);
        };
      }
    }
    session->runtime = sdk::RuntimeSession::create(consumed->take(), std::move(options));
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

x3d_status x3d_world_document(const x3d_world *world, x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &request = *required(world).request;
    const auto &session = *world->session;
    checkThread(session);
    const auto &base = request.baseUrl;
    auto document = [&] {
      if (session.worldAssets) {
        const auto loaders = runtime::importer::assetResolversWithGltf(session.worldAssets);
        return x3d::codec::documentFromNodes(request.nodes, request.authorFields, base,
                                             loaders.proto, loaders.inlineScene);
      }
      return x3d::codec::documentFromNodes(request.nodes, request.authorFields, base,
                                           x3d::codec::localFileProtoResolver,
                                           x3d::codec::makeLocalFileInlineResolver(base));
    }();
    result = new x3d_doc{std::move(document), base};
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

x3d_status x3d_session_set_view_volumes(x3d_session *pointer, const float *matrices16,
                                        uint32_t count) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    require(count <= runtime::ViewDependentSystem::kMaxViewVolumes, X3D_ERR_ARGUMENT,
            "view volume count must be at most 16");
    require(count == 0 || matrices16, X3D_ERR_ARGUMENT, "view volume matrices are required");
    std::array<sdk::Mat4, runtime::ViewDependentSystem::kMaxViewVolumes> matrices;
    for (uint32_t i = 0; i < count; ++i)
      std::copy_n(matrices16 + i * matrices[i].m.size(), matrices[i].m.size(), matrices[i].m.begin());
    require(session.runtime->context().setViewVolumes(std::span{matrices}.first(count)),
            X3D_ERR_UNSUPPORTED, "the session has no view-dependent system");
  });
}

x3d_status x3d_session_tick(x3d_session *pointer, double now_seconds) {
  return boundary([&] {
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
    try {
      session.runtime->tick(now_seconds);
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
    operation.complete();
  });
}

x3d_status x3d_session_render_audio(x3d_session *pointer, float *out,
                                   uint32_t frames, uint32_t channels, float sample_rate) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    require(out, X3D_ERR_ARGUMENT, "audio output buffer is required");
    require(frames > 0 && frames <= 16384, X3D_ERR_ARGUMENT, "audio frame count must be 1 to 16384");
    require(channels > 0 && channels <= runtime::kMaxAudioChannels, X3D_ERR_ARGUMENT,
            "audio channel count must be 1 to 32");
    require(std::isfinite(sample_rate) && sample_rate > 0.0f && sample_rate <= 384000.0f,
            X3D_ERR_ARGUMENT, "audio sample rate must be positive and at most 384000 Hz");
    require(bool(session.sound), X3D_ERR_UNSUPPORTED, "session was created without audio");
    SessionOperation operation(session);
    std::vector<float> samples;
    session.sound->renderChannels(static_cast<int>(frames), sample_rate,
                                  static_cast<int>(channels), samples);
    if (samples.empty())
      std::fill_n(out, frames * channels, 0.0f);
    else
      std::copy(samples.begin(), samples.end(), out);
    operation.complete();
  });
}

x3d_status x3d_session_destroy(x3d_session *session) {
  return boundary([&] {
    if (!session) return;
    checkThread(*session);
    requireIdle(*session);
    delete session;
  });
}

x3d_status x3d_session_find_def(const x3d_session *pointer, const char *def_name, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    require(def_name && *def_name, X3D_ERR_ARGUMENT, "DEF name is empty");
    auto node = session.runtime->scene().resolve(def_name);
    require(node && !session.runtime->context().isStaticDescendant(node.get()),
            X3D_ERR_NOT_FOUND, "unknown DEF name");
    const auto id = session.runtime->idOf(node);
    auto &handles = session.nodes[def_name];
    if (handles.empty() || handles.back()->id != id)
      handles.push_back(std::make_unique<x3d_node>(x3d_node{&session, def_name, id}));
    result = handles.back().get();
  });
}

x3d_status x3d_session_get_field(const x3d_session *pointer, const x3d_node *handle,
                                 const char *field, x3d_field_value **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    result = new x3d_field_value(x3d::c_api::readValue(findField(session, *node, field), *node));
  });
}

x3d_status x3d_field_value_view(const x3d_field_value *value, x3d_value *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(value).view();
  });
}

void x3d_field_value_free(x3d_field_value *value) { delete value; }

x3d_status x3d_session_set_field(x3d_session *session, const x3d_node *node,
                                 const char *field, const x3d_value *value) {
  return queueInput(session, node, field, value, false);
}

x3d_status x3d_session_post_event(x3d_session *session, const x3d_node *node,
                                  const char *field, const x3d_value *value) {
  return queueInput(session, node, field, value, true);
}

x3d_status x3d_session_add_field_listener(x3d_session *pointer, const x3d_node *handle,
                                          const char *field, x3d_field_listener callback,
                                          void *user, x3d_listener_id *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    require(callback, X3D_ERR_ARGUMENT, "listener callback is null");
    const auto node = checkedNode(session, handle);
    auto info = findField(session, *node, field);
    require(info.access == AccessType::InputOutput || info.access == AccessType::OutputOnly,
            X3D_ERR_NOT_READABLE, "listeners require inputOutput or outputOnly fields");
    x3d::c_api::checkReadable(info);
    // Follow the generation-checked handle so a pending EXTERNPROTO can
    // acquire a body without losing its listener. Report the observed name
    // even when the runtime delivers the event through an IS body field.
    result = session.runtime->context().observe(
        node.get(), info.x3dName,
        [state = &session, handle, callback, user,
         name = info.x3dName](const sdk::X3DExecutionContext::FieldEvent &e) {
          if (!state->busy || !resolve(*state, *handle)) return;
          const auto value = e.fieldValue();
          if (!value) return;
          const auto payload = x3d::c_api::wireValue(*value);
          const auto view = payload.view();
          callback(user, handle, name.c_str(), &view);
        });
    session.listeners.insert(result);
  });
}

x3d_status x3d_session_remove_field_listener(x3d_session *pointer, x3d_listener_id id) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    require(session.listeners.erase(id) != 0, X3D_ERR_NOT_FOUND, "unknown listener ID");
    session.runtime->context().removeListener(id); // already gone if its node was detached
  });
}

x3d_status x3d_session_snapshot(x3d_session *session, x3d_delta **out) {
  return extract(session, out, true);
}

x3d_status x3d_session_delta(x3d_session *session, x3d_delta **out) {
  return extract(session, out, false);
}

x3d_status x3d_delta_view(const x3d_delta *delta, x3d_render_changes *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &d = required(delta).changes;
    auto ids = [](const auto &v) -> x3d_item_ids { return {v.data(), v.size()}; };
    result = {ids(d.added), ids(d.removed), ids(d.updatedTransform), ids(d.updatedGeometry),
              ids(d.updatedSkinPose), ids(d.updatedMaterial),
              d.cameraChanged, d.backgroundChanged, d.fogChanged, d.lightsChanged};
  });
}

x3d_status x3d_delta_truncated(const x3d_delta *delta, uint8_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(delta).changes.truncated ? 1 : 0;
  });
}

void x3d_delta_free(x3d_delta *delta) { delete delta; }

x3d_status x3d_session_item_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).liveItems.size();
  });
}

x3d_status x3d_session_item_transform(const x3d_session *pointer, uint32_t id, float world[16]) {
  return boundary([&] {
    require(world, X3D_ERR_ARGUMENT, "transform buffer is null");
    const auto &item = checkedItem(checkedSession(pointer), id);
    std::copy(item.worldTransform.m.begin(), item.worldTransform.m.end(), world);
  });
}

x3d_status x3d_session_item_mesh(const x3d_session *pointer, uint32_t id, x3d_mesh **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(bool(item.mesh), X3D_ERR_NOT_FOUND, "render item has no mesh");
    result = copyMesh(item.mesh).release();
  });
}

x3d_status x3d_session_item_mesh_key(const x3d_session *pointer, uint32_t id, uint64_t *source,
                                     uint32_t *version) {
  return boundary([&] {
    auto &key = output(source);
    auto &ver = output(version);
    const auto &item = checkedItem(checkedSession(pointer), id);
    key = static_cast<uint64_t>(reinterpret_cast<std::uintptr_t>(item.geometry.node));
    ver = item.geometry.contentVersion;
  });
}

x3d_status x3d_session_item_deformed_mesh(const x3d_session *pointer, uint32_t id,
                                          x3d_mesh **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(bool(item.mesh), X3D_ERR_NOT_FOUND, "render item has no mesh");
    if (!item.skin) {
      result = copyMesh(item.mesh).release();
      return;
    }
    auto deformed = std::make_shared<const sdk::MeshData>(session.runtime->extractor().deformedMesh(id));
    result = copyMesh(std::move(deformed)).release();
  });
}

x3d_status x3d_session_item_render_target(const x3d_session *pointer, uint32_t id, uint64_t *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    result = reinterpret_cast<std::uintptr_t>(item.renderedTexture);
  });
}

x3d_status x3d_mesh_view(const x3d_mesh *pointer, x3d_mesh_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    const auto &source = *mesh.source;
    result.positions = mesh.positions.data();
    result.normals = mesh.normals.empty() ? nullptr : mesh.normals.data();
    result.indices = source.indices.data();
    result.vertex_count = source.positions.size();
    result.index_count = source.indices.size();
    result.topology = topology(source.topology);
    result.ccw = source.ccw;
    result.solid = source.solid;
    const auto *primary = source.isGlyphMesh ? &mesh.glyphTexcoords
                        : mesh.texcoordSets.empty() ? nullptr : &mesh.texcoordSets.front();
    result.texcoords = primary && !primary->empty() ? primary->data() : nullptr;
    result.texcoord_set_count = mesh.texcoordSets.size();
    result.colors = mesh.colors.empty() ? nullptr : mesh.colors.data();
    result.tangents = mesh.tangents.empty() ? nullptr : mesh.tangents.data();
    result.glyph_mesh = source.isGlyphMesh;
    result.color_alpha = !mesh.colors.empty() && source.colorsHaveAlpha;
    result.vertex_attribute_count = mesh.attributes.size();
    result.fog_depths = source.fogDepths.size() == source.positions.size() && !source.fogDepths.empty()
                            ? source.fogDepths.data() : nullptr;
  });
}

x3d_status x3d_mesh_vertex_attribute(const x3d_mesh *pointer, size_t index,
                                     x3d_vertex_attribute_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    require(index < mesh.attributes.size(), X3D_ERR_NOT_FOUND, "no such vertex attribute");
    const auto &attribute = *mesh.attributes[index];
    result.name = attribute.name.c_str();
    result.components = attribute.components;
    result.values = attribute.values.data();
  });
}

x3d_status x3d_mesh_texcoord_set(const x3d_mesh *pointer, size_t set, const float **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    require(set < mesh.texcoordSets.size(), X3D_ERR_NOT_FOUND, "no such texture coordinate set");
    result = mesh.texcoordSets[set].data();
  });
}

x3d_status x3d_mesh_glyph_atlas(const x3d_mesh *pointer, uint64_t *atlas, uint64_t *revision) {
  return boundary([&] {
    auto &id = output(atlas);
    auto &rev = output(revision);
    const auto &source = *required(pointer).source;
    require(source.isGlyphMesh && source.atlas.has_value(), X3D_ERR_NOT_FOUND,
            "mesh has no glyph atlas");
    id = *source.atlas;
    rev = source.atlasRevision;
  });
}

x3d_status x3d_mesh_texcoords3(const x3d_mesh *pointer, const float **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    require(!mesh.texcoords3.empty(), X3D_ERR_NOT_FOUND, "no 3D texture coordinates");
    result = mesh.texcoords3.data();
  });
}

x3d_status x3d_mesh_texcoord_set3(const x3d_mesh *pointer, size_t set, const float **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    require(set < mesh.texcoordSets.size(), X3D_ERR_NOT_FOUND, "no such texture coordinate set");
    const auto &coords = mesh.texcoordSets3.empty() ? mesh.texcoords3 : mesh.texcoordSets3[set];
    require(!coords.empty(), X3D_ERR_NOT_FOUND, "no authored 3D coordinates for this set");
    result = coords.data();
  });
}

void x3d_mesh_free(x3d_mesh *mesh) { delete mesh; }

x3d_status x3d_session_item_material(const x3d_session *pointer, uint32_t id,
                                     x3d_material **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    auto material = copyMaterial(item.material,
                                 runtime::extract::texture3DBoxDefault(item.material.textures));
    clampTexcoordSets(*material, item.mesh ? texcoordSetCount(*item.mesh) : 0);
    result = material.release();
  });
}

x3d_status x3d_material_view(const x3d_material *pointer, x3d_material_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    const auto &d = material.desc;
    using Model = runtime::extract::MaterialModel;
    using Alpha = runtime::extract::AlphaMode;
    result.model = d.model == Model::Phong ? X3D_MATERIAL_PHONG
                 : d.model == Model::Physical ? X3D_MATERIAL_PHYSICAL : X3D_MATERIAL_UNLIT;
    copy3(result.diffuse, d.phong.diffuse);
    copy3(result.specular, d.phong.specular);
    result.ambient_intensity = d.phong.ambientIntensity;
    result.shininess = d.phong.shininess;
    copy3(result.base_color, d.physical.baseColor);
    result.metallic = d.physical.metallic;
    result.roughness = d.physical.roughness;
    result.occlusion_strength = d.model == Model::Physical ? d.physical.occlusionStrength
                                                           : d.phong.occlusionStrength;
    copy3(result.emissive, d.emissive);
    result.normal_scale = d.normalScale;
    result.transparency = d.transparency;
    result.alpha_mode = d.alphaMode == Alpha::Mask ? X3D_ALPHA_MASK
                      : d.alphaMode == Alpha::Blend ? X3D_ALPHA_BLEND
                      : d.alphaMode == Alpha::Opaque ? X3D_ALPHA_OPAQUE : X3D_ALPHA_AUTO;
    result.alpha_cutoff = d.alphaCutoff;
    result.double_sided = d.doubleSided;
    result.has_back_material = material.back != nullptr;
    result.texture_count = material.textures.size();
    result.line_applied = d.line.applied;
    result.line_type = d.line.linetype;
    result.linewidth_scale = d.line.linewidthScaleFactor;
    copy3(result.point_attenuation, d.point.attenuation);
    result.point_size_scale = d.point.pointSizeScaleFactor;
    result.point_size_min = d.point.pointSizeMinValue;
    result.point_size_max = d.point.pointSizeMaxValue;
    result.filled = d.fill.filled;
    result.hatched = d.fill.hatched;
    copy3(result.hatch_color, d.fill.hatchColor);
    result.hatch_style = d.fill.hatchStyle;
    result.back_material_constraint_met = d.backMaterialConstraintMet;
    result.point_sprite = d.point.sprite;
  });
}

x3d_status x3d_material_volume_box_default(const x3d_material *pointer, uint8_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(pointer).volumeBoxDefault;
  });
}

x3d_status x3d_material_texture(const x3d_material *pointer, size_t index, x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    require(index < material.textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    result = textureView(material.textures[index]);
  });
}

x3d_status x3d_material_texture_stage(const x3d_material *pointer, size_t index, size_t stage,
                                      x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    require(index < material.textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    const auto &stages = material.textures[index].stages;
    require(stage < stages.size(), X3D_ERR_NOT_FOUND, "no such texture stage");
    result = textureView(stages[stage]);
  });
}

x3d_status x3d_material_back(const x3d_material *pointer, const x3d_material **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    require(material.back != nullptr, X3D_ERR_NOT_FOUND, "material has no back material");
    result = material.back.get();
  });
}

x3d_status x3d_material_acoustic(const x3d_material *pointer, x3d_acoustic_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &material = required(pointer);
    const auto &acoustic = material.desc.acoustic;
    require(acoustic.has_value(), X3D_ERR_NOT_FOUND, "material has no acoustic properties");
    result.enabled = acoustic->enabled;
    result.absorption = acoustic->absorption;
    result.diffuse = acoustic->diffuse;
    result.refraction = acoustic->refraction;
    result.specular = acoustic->specular;
    result.description = acoustic->description.c_str();
  });
}

void x3d_material_free(x3d_material *material) { delete material; }

x3d_status x3d_session_item_shader(const x3d_session *pointer, uint32_t id, x3d_shader **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(item.shaderProgram.has_value(), X3D_ERR_NOT_FOUND, "render item has no shader program");
    result = copyShader(*item.shaderProgram).release();
  });
}

x3d_status x3d_shader_view(const x3d_shader *pointer, x3d_shader_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    result.language = shader.desc.language.c_str();
    result.stage_count = shader.desc.stages.size();
    result.field_count = shader.fields.size();
  });
}

x3d_status x3d_shader_stage_get(const x3d_shader *pointer, size_t index,
                                x3d_shader_stage_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    require(index < shader.desc.stages.size(), X3D_ERR_NOT_FOUND, "no such shader stage");
    result = shaderStageView(shader.desc.stages[index]);
  });
}

x3d_status x3d_shader_field(const x3d_shader *pointer, size_t index, x3d_shader_field_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    require(index < shader.fields.size(), X3D_ERR_NOT_FOUND, "no such shader field");
    const auto &binding = shader.desc.fields[index];
    const auto &field = shader.fields[index];
    result.name = binding.name.c_str();
    result.type = x3d::c_api::typeTag(binding.type);
    result.access = accessOf(binding.access);
    result.value = field.value.view();
    result.texture_count = field.textures.size();
  });
}

x3d_status x3d_shader_field_texture(const x3d_shader *pointer, size_t field, size_t texture,
                                    x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    require(field < shader.fields.size(), X3D_ERR_NOT_FOUND, "no such shader field");
    const auto &textures = shader.fields[field].textures;
    require(texture < textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    result = textureView(textures[texture]);
  });
}

x3d_status x3d_shader_field_texture_stage(const x3d_shader *pointer, size_t field,
                                          size_t texture, size_t stage, x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &shader = required(pointer);
    require(field < shader.fields.size(), X3D_ERR_NOT_FOUND, "no such shader field");
    const auto &textures = shader.fields[field].textures;
    require(texture < textures.size(), X3D_ERR_NOT_FOUND, "no such texture");
    const auto &stages = textures[texture].stages;
    require(stage < stages.size(), X3D_ERR_NOT_FOUND, "no such texture stage");
    result = textureView(stages[stage]);
  });
}

void x3d_shader_free(x3d_shader *shader) { delete shader; }

x3d_status x3d_session_camera(const x3d_session *pointer, x3d_camera_data *out) {
  return boundary([&] {
    auto &result = output(out);
    cameraData(checkedSession(pointer).runtime->extractor().camera(), result);
  });
}

x3d_status x3d_session_lights(const x3d_session *pointer, x3d_lights **out) {
  return boundary([&] {
    auto &result = output(out);
    auto lights = std::make_unique<x3d_lights>();
    lights->lights = checkedSession(pointer).runtime->extractor().snapshotLights();
    result = lights.release();
  });
}

x3d_status x3d_lights_count(const x3d_lights *lights, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(lights).lights.size();
  });
}

x3d_status x3d_lights_get(const x3d_lights *pointer, size_t index, x3d_light_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &lights = required(pointer).lights;
    require(index < lights.size(), X3D_ERR_NOT_FOUND, "no such light");
    const auto &l = lights[index];
    using Type = runtime::extract::LightDesc::Type;
    result.type = l.type == Type::Point ? X3D_LIGHT_POINT
                : l.type == Type::Spot ? X3D_LIGHT_SPOT : X3D_LIGHT_DIRECTIONAL;
    copy3(result.color, l.color);
    result.intensity = l.intensity;
    result.ambient_intensity = l.ambientIntensity;
    copy3(result.direction, l.worldDirection);
    copy3(result.location, l.worldLocation);
    copy3(result.attenuation, l.attenuation);
    result.radius = l.radius;
    result.beam_width = l.beamWidth;
    result.cut_off_angle = l.cutOffAngle;
    result.global = l.global;
    result.shadows = l.shadows;
    result.shadow_intensity = l.shadowIntensity;
    copyMatrix(result.world_to_falloff, l.worldToFalloff);
  });
}

void x3d_lights_free(x3d_lights *lights) { delete lights; }

x3d_status x3d_session_item_lights(const x3d_session *pointer, uint32_t id, uint32_t *indices,
                                   size_t capacity, size_t *count) {
  return boundary([&] {
    auto &total = output(count);
    require(indices || capacity == 0, X3D_ERR_ARGUMENT, "index buffer is null");
    const auto &session = checkedSession(pointer);
    checkedItem(session, id);
    const auto &lit = session.runtime->extractor().lightsOf(id);
    for (std::size_t i = 0; i < lit.size() && i < capacity; ++i)
      indices[i] = static_cast<uint32_t>(lit[i]);
    total = lit.size();
  });
}

x3d_status x3d_session_environment(const x3d_session *pointer, x3d_environment **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &extractor = session.runtime->extractor();
    bool headlight = true;
    if (const auto *nav = session.runtime->context().boundNavigationInfo())
      headlight = runtime::geombounds::getField<bool>(*nav, "headlight", true);
    result = makeEnvironment(extractor.background(), extractor.fog(), headlight).release();
  });
}

x3d_status x3d_environment_view(const x3d_environment *pointer, x3d_environment_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &env = required(pointer);
    const auto data = [](const std::vector<float> &v) { return v.empty() ? nullptr : v.data(); };
    result.has_background = env.hasBackground;
    result.sky_color = data(env.skyColor);
    result.sky_color_count = env.skyColor.size() / 3;
    result.sky_angle = data(env.skyAngle);
    result.sky_angle_count = env.skyAngle.size();
    result.ground_color = data(env.groundColor);
    result.ground_color_count = env.groundColor.size() / 3;
    result.ground_angle = data(env.groundAngle);
    result.ground_angle_count = env.groundAngle.size();
    result.background_transparency = env.transparency;
    std::copy(env.orientation.m.begin(), env.orientation.m.end(), result.background_orientation);
    copy3(result.fog_color, env.fog.color);
    result.fog_type = fogType(env.fog.fogType);
    result.fog_visibility_range = env.fog.visibilityRange;
    result.headlight = env.headlight;
  });
}

x3d_status x3d_environment_face(const x3d_environment *pointer, size_t face,
                                x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &env = required(pointer);
    require(face < 6, X3D_ERR_ARGUMENT, "face index must be 0-5");
    require(face < env.faces.size() && env.faces[face], X3D_ERR_NOT_FOUND,
            "Background does not author this face");
    result = textureView(*env.faces[face]);
  });
}

void x3d_environment_free(x3d_environment *environment) { delete environment; }

static_assert(X3D_MAX_CLIP_PLANES * 4 == sizeof(x3d_item_info::clip_planes) / sizeof(float));
static_assert(X3D_MAX_CLIP_PLANES == runtime::extract::ClipPlaneList::kMaxClipPlanes);

x3d_status x3d_session_item_clip(const x3d_session *pointer, uint32_t id, float out[4]) {
  return boundary([&] {
    require(out, X3D_ERR_ARGUMENT, "clip buffer is null");
    const auto &item = checkedItem(checkedSession(pointer), id);
    copyViewport(out, item.clip);
  });
}

x3d_status x3d_session_item_info(const x3d_session *pointer, uint32_t id, x3d_item_info *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    result = x3d_item_info{};
    result.kind = item.particles ? X3D_ITEM_PARTICLES
                  : item.volume  ? X3D_ITEM_VOLUME
                  : item.mesh && item.mesh->splats ? X3D_ITEM_SPLATS
                                                   : X3D_ITEM_MESH;
    result.role = item.role == sdk::RenderItem::Role::CollisionProxy ? X3D_ITEM_COLLISION_PROXY
                                                                    : X3D_ITEM_VISUAL;
    result.layer = item.layer;
    copyViewport(result.viewport, item.viewport);
    result.cast_shadow = item.castShadow;
    result.beyond_visibility_limit = item.beyondVisibilityLimit;
    result.local_fog = item.localFog;
    for (const auto &plane : item.clipPlanes) {
      const auto &p = plane.planeWorld;
      float *q = result.clip_planes + 4 * result.clip_plane_count++;
      q[0] = p.x;
      q[1] = p.y;
      q[2] = p.z;
      q[3] = p.w;
    }
  });
}

x3d_status x3d_session_local_fog_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).runtime->extractor().snapshotLocalFogs().size();
  });
}

x3d_status x3d_session_local_fog(const x3d_session *pointer, size_t index,
                                 x3d_local_fog_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &fogs = checkedSession(pointer).runtime->extractor().snapshotLocalFogs();
    require(index < fogs.size(), X3D_ERR_NOT_FOUND, "no such LocalFog");
    copy3(result.color, fogs[index].color);
    result.fog_type = fogType(fogs[index].fogType);
    result.visibility_range = fogs[index].visibilityRange;
  });
}

x3d_status x3d_session_bbox_display_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).runtime->extractor().boundingBoxDisplays().size();
  });
}

x3d_status x3d_session_bbox_display(const x3d_session *pointer, size_t index,
                                    x3d_bbox_display_data *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto boxes = session.runtime->extractor().boundingBoxDisplays();
    require(index < boxes.size(), X3D_ERR_NOT_FOUND, "no such bounding box display");
    const auto &box = boxes[index];
    result.node = handleFor(session, box.node);
    copyMatrix(result.world, box.world);
    copy3(result.center, box.center);
    copy3(result.size, box.size);
    result.authored = box.authored;
    result.layer = box.layer;
    result.target = reinterpret_cast<std::uintptr_t>(box.renderedTexture);
  });
}

x3d_status x3d_session_pdu_visual_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).runtime->extractor().disPduVisuals().size();
  });
}

x3d_status x3d_session_pdu_visual(const x3d_session *pointer, size_t index,
                                  x3d_pdu_visual_data *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto visuals = session.runtime->extractor().disPduVisuals();
    require(index < visuals.size(), X3D_ERR_NOT_FOUND, "no such PDU visual");
    const auto &v = visuals[index];
    result.node = handleFor(session, v.node);
    copyMatrix(result.world, v.world);
    result.which_geometry = v.whichGeometry;
    copy3(result.bbox_center, v.bboxCenter);
    copy3(result.bbox_size, v.bboxSize);
  });
}

x3d_status x3d_session_layer_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).runtime->extractor().layers().size();
  });
}

x3d_status x3d_session_set_surface(x3d_session *pointer, uint32_t width, uint32_t height,
                                   float pixels_per_point) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    constexpr uint32_t kMaxSurface = 65536;
    require(width > 0 && height > 0 && width <= kMaxSurface && height <= kMaxSurface,
            X3D_ERR_ARGUMENT, "surface width and height must be 1 to 65536 pixels");
    require(std::isfinite(pixels_per_point) && pixels_per_point >= 0, X3D_ERR_ARGUMENT,
            "pixels_per_point must be finite and not negative");
    x3d::runtime::layout::Surface surface;
    surface.width = static_cast<int>(width);
    surface.height = static_cast<int>(height);
    if (pixels_per_point > 0) surface.pixelsPerPoint = pixels_per_point;
    session.runtime->context().setSurface(surface);
  });
}

x3d_status x3d_session_layer(const x3d_session *pointer, size_t index, x3d_layer_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto layer = layerAt(pointer, index);
    result.ordinal = layer.ordinal;
    copyViewport(result.viewport, layer.viewport);
    result.pickable = layer.pickable;
    result.active = layer.active;
    result.headlight = layer.headlight;
    cameraData(layer.camera, result.camera);
  });
}

x3d_status x3d_session_layer_environment(const x3d_session *pointer, size_t index,
                                         x3d_environment **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto layer = layerAt(pointer, index);
    result = makeEnvironment(layer.background, layer.fog, layer.headlight).release();
  });
}

x3d_status x3d_session_projectors(const x3d_session *pointer, x3d_projectors **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto projectors = std::make_unique<x3d_projectors>();
    projectors->session = &session;
    projectors->list = session.runtime->extractor().projectors();
    for (const auto &p : projectors->list) projectors->textures.push_back(copyTexture(p.texture));
    result = projectors.release();
  });
}

x3d_status x3d_projectors_count(const x3d_projectors *projectors, size_t *out) {
  return boundary([&] { output(out) = required(projectors).list.size(); });
}

x3d_status x3d_projectors_get(const x3d_projectors *pointer, size_t index,
                              x3d_projector_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &list = required(pointer).list;
    require(index < list.size(), X3D_ERR_NOT_FOUND, "no such projector");
    const auto &p = list[index];
    result = x3d_projector_data{};
    result.type = p.type == runtime::extract::ProjectorDesc::Type::Parallel
                      ? X3D_PROJECTOR_PARALLEL : X3D_PROJECTOR_PERSPECTIVE;
    copy3(result.color, p.color);
    result.intensity = p.intensity;
    result.ambient_intensity = p.ambientIntensity;
    result.shadows = p.shadows;
    result.shadow_intensity = p.shadowIntensity;
    copy3(result.location, p.worldLocation);
    copy3(result.direction, p.worldDirection);
    copy3(result.up, p.worldUp);
    result.near_distance = p.nearDistance;
    result.far_distance = p.farDistance;
    result.aspect_ratio = p.aspectRatio;
    result.field_of_view = p.fieldOfView;
    result.parallel_field_of_view[0] = p.parallelFieldOfView.x;
    result.parallel_field_of_view[1] = p.parallelFieldOfView.y;
    result.parallel_field_of_view[2] = p.parallelFieldOfView.z;
    result.parallel_field_of_view[3] = p.parallelFieldOfView.w;
    copyMatrix(result.view, p.view);
    copyMatrix(result.projection, p.projection);
    result.global = p.global;
  });
}

x3d_status x3d_projectors_texture(const x3d_projectors *pointer, size_t index,
                                  x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &projectors = required(pointer);
    require(index < projectors.textures.size(), X3D_ERR_NOT_FOUND, "no such projector");
    result = textureView(projectors.textures[index]);
  });
}

void x3d_projectors_free(x3d_projectors *projectors) { delete projectors; }

x3d_status x3d_projectors_for_item(const x3d_projectors *pointer, const x3d_session *session,
                                   uint32_t id, uint32_t *indices, size_t capacity,
                                   size_t *count) {
  return boundary([&] {
    const auto &projectors = required(pointer);
    indicesFor(projectors.list, projectors.session, session, id, indices, capacity, count,
               runtime::extract::projectorApplies);
  });
}

x3d_status x3d_session_environment_lights(const x3d_session *pointer,
                                          x3d_environment_lights **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto lights = std::make_unique<x3d_environment_lights>();
    lights->session = &session;
    lights->list = session.runtime->extractor().environmentLights();
    const auto texture = [](const runtime::extract::TextureRef &ref) {
      return authoredTexture(ref) ? std::optional(copyTexture(ref)) : std::nullopt;
    };
    lights->placements.reserve(lights->list.size());
    for (const auto &l : lights->list) {
      lights->diffuse.push_back(texture(l.diffuseTexture));
      lights->specular.push_back(texture(l.specularTexture));
      int32_t layer = 0;
      if (l.path.size() >= 2 && runtime::layering::isLayerSet(l.path.front()))
        layer = runtime::layering::ordinalOf(l.path.front(), l.path[1]);
      lights->placements.push_back({layer, reinterpret_cast<std::uintptr_t>(l.renderedScene)});
    }
    result = lights.release();
  });
}

x3d_status x3d_environment_lights_count(const x3d_environment_lights *lights, size_t *out) {
  return boundary([&] { output(out) = required(lights).list.size(); });
}

x3d_status x3d_environment_lights_get(const x3d_environment_lights *pointer, size_t index,
                                      x3d_environment_light_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &lights = required(pointer);
    require(index < lights.list.size(), X3D_ERR_NOT_FOUND, "no such EnvironmentLight");
    const auto &l = lights.list[index];
    result = x3d_environment_light_data{};
    copy3(result.color, l.color);
    result.intensity = l.intensity;
    result.ambient_intensity = l.ambientIntensity;
    result.shadows = l.shadows;
    result.shadow_intensity = l.shadowIntensity;
    result.diffuse_coefficients = l.hasDiffuseCoefficients() ? l.diffuseCoefficients.data() : nullptr;
    copy3(result.origin, l.worldOrigin);
    copyMatrix(result.environment_to_world, l.environmentToWorld);
    result.global = l.global;
    result.has_diffuse_texture = lights.diffuse[index].has_value();
    result.has_specular_texture = lights.specular[index].has_value();
    result.layer = lights.placements[index].layer;
    result.target = lights.placements[index].target;
  });
}

x3d_status x3d_environment_lights_texture(const x3d_environment_lights *pointer, size_t index,
                                          int which, x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &lights = required(pointer);
    require(which == 0 || which == 1, X3D_ERR_ARGUMENT, "which must be 0 or 1");
    require(index < lights.list.size(), X3D_ERR_NOT_FOUND, "no such EnvironmentLight");
    const auto &texture = which == 0 ? lights.diffuse[index] : lights.specular[index];
    require(texture.has_value(), X3D_ERR_NOT_FOUND, "texture is not authored");
    result = textureView(*texture);
  });
}

void x3d_environment_lights_free(x3d_environment_lights *lights) { delete lights; }

x3d_status x3d_environment_lights_for_item(const x3d_environment_lights *pointer,
                                           const x3d_session *session, uint32_t id,
                                           uint32_t *indices, size_t capacity, size_t *count) {
  return boundary([&] {
    const auto &lights = required(pointer);
    indicesFor(lights.list, lights.session, session, id, indices, capacity, count,
               runtime::extract::environmentLightApplies);
  });
}

x3d_status x3d_session_generated_cube_maps(const x3d_session *pointer,
                                           x3d_generated_cube_maps **out) {
  return boundary([&] {
    auto &result = output(out);
    auto maps = std::make_unique<x3d_generated_cube_maps>();
    maps->list = checkedSession(pointer).runtime->extractor().generatedCubeMaps();
    result = maps.release();
  });
}

x3d_status x3d_generated_cube_maps_count(const x3d_generated_cube_maps *maps, size_t *out) {
  return boundary([&] { output(out) = required(maps).list.size(); });
}

x3d_status x3d_generated_cube_maps_get(const x3d_generated_cube_maps *maps, size_t index,
                                       x3d_generated_cube_map_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &list = required(maps).list;
    require(index < list.size(), X3D_ERR_NOT_FOUND, "generated cube map index out of range");
    const auto &d = list[index];
    result = x3d_generated_cube_map_data{};
    result.target = reinterpret_cast<std::uintptr_t>(d.node);
    result.size = static_cast<uint32_t>(std::max(0, d.size));
    result.render = d.render;
    result.update = d.update.c_str();
    result.origin[0] = d.worldOrigin.x;
    result.origin[1] = d.worldOrigin.y;
    result.origin[2] = d.worldOrigin.z;
    result.user_count = d.users.size();
  });
}

x3d_status x3d_generated_cube_maps_users(const x3d_generated_cube_maps *maps, size_t index,
                                         uint32_t *ids, size_t capacity, size_t *count) {
  return boundary([&] {
    auto &total = output(count);
    const auto &list = required(maps).list;
    require(index < list.size(), X3D_ERR_NOT_FOUND, "generated cube map index out of range");
    const auto &users = list[index].users;
    require(ids || capacity == 0, X3D_ERR_ARGUMENT, "ids is null");
    std::copy_n(users.begin(), std::min(capacity, users.size()), ids);
    total = users.size();
  });
}

void x3d_generated_cube_maps_free(x3d_generated_cube_maps *maps) { delete maps; }

x3d_status x3d_session_rendered_texture_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    output(out) = checkedSession(pointer).runtime->extractor().renderedTextures().size();
  });
}

x3d_status x3d_session_rendered_texture(const x3d_session *pointer, size_t index,
                                        x3d_rendered_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    session.renderedTexture = renderedTextureAt(session, index);
    const auto &t = session.renderedTexture;
    session.renderedTextureUrls.clear();
    for (const auto &url : t.output.urls) session.renderedTextureUrls.push_back({url.data(), url.size()});
    result = x3d_rendered_texture_data{};
    result.target = reinterpret_cast<std::uintptr_t>(t.node);
    result.width = static_cast<uint32_t>(std::max(0, t.width));
    result.height = static_cast<uint32_t>(std::max(0, t.height));
    result.color_depth = static_cast<uint32_t>(std::clamp(t.colorDepth, 1, 4));
    result.depth_map = t.depthMap;
    result.render = t.render;
    result.headlight = t.headlight;
    cameraData(t.camera, result.camera);
    result.write = t.output.write;
    result.urls = session.renderedTextureUrls.empty() ? nullptr : session.renderedTextureUrls.data();
    result.url_count = session.renderedTextureUrls.size();
    result.base_url = t.output.baseUrl.c_str();
    result.frame = t.output.frame;
  });
}

x3d_status x3d_session_rendered_texture_environment(const x3d_session *pointer, size_t index,
                                                    x3d_environment **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto t = renderedTextureAt(checkedSession(pointer), index);
    result = makeEnvironment(t.background, t.fog, t.headlight).release();
  });
}

x3d_status x3d_session_item_particles(const x3d_session *pointer, uint32_t id,
                                      x3d_particles **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(item.particles.has_value(), X3D_ERR_ARGUMENT, "not a particle item");
    auto particles = std::make_unique<x3d_particles>();
    using G = runtime::extract::ParticleGeometry;
    switch (item.particles->type) {
    case G::Line: particles->type = X3D_PARTICLE_LINE; break;
    case G::Point: particles->type = X3D_PARTICLE_POINT; break;
    case G::Quad: particles->type = X3D_PARTICLE_QUAD; break;
    case G::Sprite: particles->type = X3D_PARTICLE_SPRITE; break;
    case G::Triangle: particles->type = X3D_PARTICLE_TRIANGLE; break;
    case G::Geometry: particles->type = X3D_PARTICLE_GEOMETRY; break;
    }
    if (const auto *frame = session.runtime->extractor().particleFrame(id)) {
      const std::size_t n = frame->size();
      particles->count = n;
      particles->positions = flatten(frame->positions);
      if (frame->velocities.size() == n) particles->velocities = flatten(frame->velocities);
      for (const auto &s : frame->sizes) particles->sizes.insert(particles->sizes.end(), {s.x, s.y});
      particles->ages = frame->ages;
      particles->lifetimes = frame->lifetimes;
      if (frame->colors.size() == n)
        for (const auto &c : frame->colors)
          particles->colors.insert(particles->colors.end(), {c.r, c.g, c.b, c.a});
      if (frame->texCoords.size() == n)
        for (const auto &corners : frame->texCoords)
          for (const auto &uv : corners) particles->texcoords.insert(particles->texcoords.end(), {uv.x, uv.y});
      require(particles->sizes.size() == 2 * n && particles->ages.size() == n &&
                  particles->lifetimes.size() == n && particles->velocities.size() == 3 * n,
              X3D_ERR_INTERNAL, "particle arrays disagree in length");
    }
    result = particles.release();
  });
}

x3d_status x3d_particles_view(const x3d_particles *pointer, x3d_particle_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &p = required(pointer);
    const auto data = [](const std::vector<float> &v) { return v.empty() ? nullptr : v.data(); };
    result.type = p.type;
    result.count = p.count;
    result.positions = data(p.positions);
    result.velocities = data(p.velocities);
    result.sizes = data(p.sizes);
    result.ages = data(p.ages);
    result.lifetimes = data(p.lifetimes);
    result.colors = data(p.colors);
    result.texcoords = data(p.texcoords);
  });
}

void x3d_particles_free(x3d_particles *particles) { delete particles; }

x3d_status x3d_session_item_particle_mesh(const x3d_session *pointer, uint32_t id,
                                          const float camera_right[3], const float camera_up[3],
                                          x3d_mesh **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto &item = checkedItem(session, id);
    require(item.particles.has_value(), X3D_ERR_ARGUMENT, "not a particle item");
    const x3d::core::SFVec3f right = camera_right
        ? x3d::core::SFVec3f{camera_right[0], camera_right[1], camera_right[2]}
        : x3d::core::SFVec3f{1, 0, 0};
    const x3d::core::SFVec3f up = camera_up
        ? x3d::core::SFVec3f{camera_up[0], camera_up[1], camera_up[2]}
        : x3d::core::SFVec3f{0, 1, 0};
    auto mesh = std::make_shared<const runtime::extract::MeshData>(
        session.runtime->extractor().particleMesh(id, right, up));
    result = copyMesh(std::move(mesh)).release();
  });
}

x3d_status x3d_session_item_volume(const x3d_session *pointer, uint32_t id, x3d_volume **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(item.volume != nullptr, X3D_ERR_ARGUMENT, "not a volume item");
    const auto &v = *item.volume;
    auto volume = std::make_unique<x3d_volume>();
    using K = runtime::extract::VolumeDesc::Kind;
    auto &d = volume->data;
    d.kind = v.kind == K::IsoSurface ? X3D_VOLUME_ISO_SURFACE
             : v.kind == K::Segmented ? X3D_VOLUME_SEGMENTED : X3D_VOLUME_DATA;
    copy3(d.dimensions, v.dimensions);
    d.voxels = v.voxels;
    d.gradients = v.gradients;
    d.segment_identifiers = v.segmentIdentifiers;
    for (const auto &ref : v.textures) volume->textures.push_back(copyTexture(ref));
    d.texture_count = volume->textures.size();
    flattenStyles(v.styles, volume->styles);
    d.style_count = v.styles.size();
    d.total_style_count = volume->styles.size();
    d.contour_step_size = v.contourStepSize;
    d.surface_tolerance = v.surfaceTolerance;
    volume->surfaceValues = v.surfaceValues;
    volume->segmentEnabled.assign(v.segmentEnabled.begin(), v.segmentEnabled.end());
    d.surface_values = volume->surfaceValues.empty() ? nullptr : volume->surfaceValues.data();
    d.surface_value_count = volume->surfaceValues.size();
    d.segment_enabled = volume->segmentEnabled.empty() ? nullptr : volume->segmentEnabled.data();
    d.segment_enabled_count = volume->segmentEnabled.size();
    result = volume.release();
  });
}

x3d_status x3d_volume_view(const x3d_volume *volume, x3d_volume_data *out) {
  return boundary([&] { output(out) = required(volume).data; });
}

x3d_status x3d_volume_texture(const x3d_volume *pointer, size_t index, x3d_texture_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &volume = required(pointer);
    require(index < volume.textures.size(), X3D_ERR_NOT_FOUND, "no such volume texture");
    result = textureView(volume.textures[index]);
  });
}

x3d_status x3d_volume_style(const x3d_volume *pointer, size_t index, x3d_volume_style_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &volume = required(pointer);
    require(index < volume.styles.size(), X3D_ERR_NOT_FOUND, "no such volume style");
    result = volume.styles[index];
  });
}

void x3d_volume_free(x3d_volume *volume) { delete volume; }

x3d_status x3d_session_item_splats(const x3d_session *pointer, uint32_t id, x3d_splats **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(item.mesh && item.mesh->splats.has_value(), X3D_ERR_ARGUMENT, "not a splat item");
    const auto &s = *item.mesh->splats;
    auto splats = std::make_unique<x3d_splats>();
    const std::size_t n = s.count();
    require(s.scales.size() == n && s.rotations.size() == n &&
                s.sh.size() == n * s.coefficientsPerSplat(),
            X3D_ERR_INTERNAL, "splat arrays disagree in length");
    splats->count = n;
    splats->scales = flatten(s.scales);
    for (const auto &q : s.rotations) splats->rotations.insert(splats->rotations.end(), {q.x, q.y, q.z, q.w});
    splats->opacities = s.opacities;
    splats->sh = flatten(s.sh);
    splats->shDegree = s.shDegree;
    splats->linearColor = s.linearColor;
    result = splats.release();
  });
}

x3d_status x3d_splats_view(const x3d_splats *pointer, x3d_splat_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &s = required(pointer);
    const auto data = [](const std::vector<float> &v) { return v.empty() ? nullptr : v.data(); };
    result.count = s.count;
    result.scales = data(s.scales);
    result.rotations = data(s.rotations);
    result.opacities = data(s.opacities);
    result.sh_degree = s.shDegree;
    result.sh = data(s.sh);
    result.linear_color = s.linearColor;
  });
}

void x3d_splats_free(x3d_splats *splats) { delete splats; }

x3d_status x3d_session_set_pointer(x3d_session *pointer, const x3d_pointer *input) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto &in = required(input);
    requireInteractive(session);
    const auto finite = [](const float *v, std::size_t n) {
      return std::all_of(v, v + n, [](float x) { return std::isfinite(x); });
    };
    require(std::isfinite(in.screen_x) && std::isfinite(in.screen_y) &&
                finite(in.ray_origin, 3) && finite(in.ray_direction, 3),
            X3D_ERR_ARGUMENT, "pointer position and ray must be finite");
    auto &ctx = session.runtime->context();
    ctx.setPointerScreen(in.screen_x, in.screen_y);
    ctx.setPointer(sdk::Ray{{in.ray_origin[0], in.ray_origin[1], in.ray_origin[2]},
                            {in.ray_direction[0], in.ray_direction[1], in.ray_direction[2]}});
    ctx.setPointerModifiers(in.modifiers & (X3D_MODIFIER_SHIFT | X3D_MODIFIER_CTRL | X3D_MODIFIER_ALT));
    // The button change is queued with the state of this call, presence included.
    ctx.setPointerPresent(in.present != 0);
    ctx.setPointerButton(in.button != 0);
  });
}

x3d_status x3d_session_set_nav_key(x3d_session *pointer, x3d_nav_key key, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    require(key >= X3D_NAV_KEY_FORWARD && key <= X3D_NAV_KEY_RIGHT, X3D_ERR_ARGUMENT,
            "unknown navigation key");
    session.runtime->context().setKey(key, down != 0);
  });
}

x3d_status x3d_session_key_character(x3d_session *pointer, const char *utf8, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    require(utf8 && oneCodePoint(utf8), X3D_ERR_ARGUMENT,
            "key character must be one well-formed UTF-8 character");
    session.runtime->context().pushKeyCharacter(utf8, down != 0);
  });
}

x3d_status x3d_session_action_key(x3d_session *pointer, int32_t code, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    require(code >= 1 && code <= 20, X3D_ERR_ARGUMENT, "action key codes are 1-20 (Table 21.2)");
    session.runtime->context().pushActionKey(code, down != 0);
  });
}

x3d_status x3d_session_string_key(x3d_session *pointer, x3d_string_key key) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    switch (key) {
    case X3D_STRING_KEY_TERMINATE: session.runtime->context().pushStringTerminator(); break;
    case X3D_STRING_KEY_DELETE: session.runtime->context().pushStringDeletion(); break;
    default: throw Error{X3D_ERR_ARGUMENT, "unknown string key"};
    }
  });
}

x3d_status x3d_session_modifier_key(x3d_session *pointer, int32_t which, uint8_t down) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireInteractive(session);
    require(which >= 1 && which <= 3, X3D_ERR_ARGUMENT, "modifier is 1 shift, 2 control or 3 alt");
    session.runtime->context().pushModifierKey(which, down != 0);
  });
}

x3d_status x3d_session_nav_zoom(x3d_session *pointer, float amount) {
  return boundary([&] {
    require(std::isfinite(amount), X3D_ERR_ARGUMENT, "zoom must be finite");
    navigationOf(checkedSession(pointer)).zoom(amount);
  });
}

x3d_status x3d_session_nav_pan(x3d_session *pointer, float dx, float dy) {
  return boundary([&] {
    require(std::isfinite(dx) && std::isfinite(dy), X3D_ERR_ARGUMENT, "pan must be finite");
    navigationOf(checkedSession(pointer)).pan(dx, dy);
  });
}

x3d_status x3d_session_nav_move(x3d_session *pointer, float forward, float right, float up) {
  return boundary([&] {
    require(std::isfinite(forward) && std::isfinite(right) && std::isfinite(up),
            X3D_ERR_ARGUMENT, "move must be finite");
    navigationOf(checkedSession(pointer))
        .setMove(std::clamp(forward, -1.0f, 1.0f), std::clamp(right, -1.0f, 1.0f),
                 std::clamp(up, -1.0f, 1.0f));
  });
}

x3d_status x3d_session_nav_view_all(x3d_session *pointer) {
  return boundary([&] { navigationOf(checkedSession(pointer)).viewAll(); });
}

x3d_status x3d_session_nav_reset(x3d_session *pointer) {
  return boundary([&] { navigationOf(checkedSession(pointer)).resetView(); });
}

x3d_status x3d_session_view_offset(const x3d_session *pointer, float *out16) {
  return boundary([&] {
    const auto &m = navigationOf(checkedSession(pointer)).viewOffset().m;
    std::copy(m.begin(), m.end(), &output(out16));
  });
}

x3d_status x3d_session_set_view_offset(x3d_session *pointer, const float *matrix16) {
  return boundary([&] {
    auto &nav = navigationOf(checkedSession(pointer));
    runtime::Mat4 m;
    std::copy(&required(matrix16), matrix16 + 16, m.m.begin());
    require(std::all_of(m.m.begin(), m.m.end(), [](float v) { return std::isfinite(v); }),
            X3D_ERR_ARGUMENT, "view offset must be finite");
    nav.setViewOffset(m);
  });
}

x3d_status x3d_session_set_nav_mode(x3d_session *pointer, x3d_nav_mode mode) {
  return boundary([&] {
    auto &nav = navigationOf(checkedSession(pointer));
    using M = runtime::NavigationMode;
    switch (mode) {
    case X3D_NAV_SCENE: nav.setForcedMode(std::nullopt); break;
    case X3D_NAV_NONE: nav.setForcedMode(M::None); break;
    case X3D_NAV_EXAMINE: nav.setForcedMode(M::Examine); break;
    case X3D_NAV_FLY: nav.setForcedMode(M::Fly); break;
    case X3D_NAV_WALK: nav.setForcedMode(M::Walk); break;
    case X3D_NAV_LOOKAT: nav.setForcedMode(M::Lookat); break;
    case X3D_NAV_EXPLORE: nav.setForcedMode(M::Explore); break;
    default: throw Error{X3D_ERR_ARGUMENT, "unknown navigation mode"};
    }
  });
}

x3d_status x3d_session_navigation(const x3d_session *pointer, x3d_navigation_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto &ctx = session.runtime->context();
    result = {};
    const auto &nav = session.runtime->navigation();
    result.mode = nav ? navModeOf(nav->activeMode()) : x3d_nav_mode{X3D_NAV_NONE};
    result.speed = 1.0f;
    result.avatar_size[0] = 0.25f;
    result.avatar_size[1] = 1.6f;
    result.avatar_size[2] = 0.75f;
    const auto *info = dynamic_cast<const x3d::nodes::NavigationInfo *>(ctx.boundNavigationInfo());
    const auto offered = runtime::offeredNavigationModes(info);
    for (const auto mode : runtime::kNavigationModes)
      if (offered & runtime::navigationModeBit(mode)) result.offered_modes |= 1u << navModeOf(mode);
    if (info) {
      result.speed = info->getSpeed();
      const auto &avatar = info->getAvatarSize();
      for (std::size_t i = 0; i < 3 && i < avatar.size(); ++i) result.avatar_size[i] = avatar[i];
      result.visibility_limit = info->getVisibilityLimit();
    }
    result.near_distance = result.far_distance = -1.0f;
    result.bound_viewpoint = -1;
    if (const auto *vp = ctx.boundViewpoint()) {
      result.near_distance = runtime::geombounds::getField<float>(*vp, "nearDistance", -1.0f);
      result.far_distance = runtime::geombounds::getField<float>(*vp, "farDistance", -1.0f);
      const auto viewpoints = viewpointsOf(session);
      for (std::size_t i = 0; i < viewpoints.size(); ++i)
        if (viewpoints[i].get() == vp) result.bound_viewpoint = static_cast<int32_t>(i);
    }
  });
}

x3d_status x3d_session_viewpoint_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    result = viewpointsOf(session).size();
  });
}

x3d_status x3d_session_viewpoint(const x3d_session *pointer, size_t index, x3d_viewpoint_data *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto viewpoints = viewpointsOf(session);
    require(index < viewpoints.size(), X3D_ERR_NOT_FOUND, "viewpoint index is out of range");
    const auto &node = viewpoints[index];
    session.viewpointDescription =
        sdk::readField<x3d::core::SFString>(*node, "description").value_or("");
    session.viewpointType = std::string(node->nodeTypeName());
    result = {handleFor(session, node), session.viewpointDescription.c_str(),
              {session.viewpointType.data(), session.viewpointType.size()},
              static_cast<uint8_t>(session.runtime->context().boundViewpoint() == node.get())};
  });
}

x3d_status x3d_session_viewpoint_group_count(const x3d_session *pointer, size_t index,
                                             size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto viewpoints = viewpointsOf(session);
    require(index < viewpoints.size(), X3D_ERR_NOT_FOUND, "viewpoint index is out of range");
    result = session.runtime->context().viewpointGroupsOf(viewpoints[index].get()).size();
  });
}

x3d_status x3d_session_viewpoint_group(const x3d_session *pointer, size_t index, size_t depth,
                                       x3d_viewpoint_group_data *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto viewpoints = viewpointsOf(session);
    require(index < viewpoints.size(), X3D_ERR_NOT_FOUND, "viewpoint index is out of range");
    auto &ctx = session.runtime->context();
    const auto groups = ctx.viewpointGroupsOf(viewpoints[index].get());
    require(depth < groups.size(), X3D_ERR_NOT_FOUND, "viewpoint group depth is out of range");
    const auto &group = groups[depth];
    const auto node = sceneNodeOf(session, group.node);
    require(node != nullptr, X3D_ERR_INTERNAL, "viewpoint group is not in the scene");
    session.viewpointDescription = group.description;
    result = {handleFor(session, node), session.viewpointDescription.c_str(),
              static_cast<uint8_t>(group.displayed), static_cast<uint8_t>(group.inRange),
              static_cast<uint8_t>(group.retainUserOffsets)};
  });
}

x3d_status x3d_session_bind_viewpoint(x3d_session *pointer, size_t index) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto viewpoints = viewpointsOf(session);
    require(index < viewpoints.size(), X3D_ERR_NOT_FOUND, "viewpoint index is out of range");
    const auto &node = viewpoints[index];
    for (const auto &group : session.runtime->context().viewpointGroupsOf(node.get()))
      require(group.inRange, X3D_ERR_ARGUMENT,
              "viewpoint is in a ViewpointGroup the viewer is outside of");
    session.pending.push_back({handleFor(session, node), "set_bind",
                               runtime::FieldValue::of(x3d::core::X3DFieldType::SFBool, true), true});
  });
}

x3d_status x3d_session_pointer_target(const x3d_session *pointer, x3d_pointer_target *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    result = {};
    session.targetDescription.clear();
    result.description = session.targetDescription.c_str();
    auto &ctx = session.runtime->context();
    if (!ctx.pointerState().present) return;
    const auto pick = ctx.pickPointer();
    if (!pick.hit) return;
    result.hit = 1;
    result.point[0] = pick.point.x;
    result.point[1] = pick.point.y;
    result.point[2] = pick.point.z;
    if (ctx.pointerReservedForNavigation()) return;
    const auto targets = session.runtime->interactionTargets(pick);
    result.sensor = !targets.sensors.empty();
    if (targets.anchor && targets.sensors.empty()) {
      result.anchor = 1;
      session.targetDescription =
          sdk::readField<x3d::core::SFString>(*targets.anchor, "description").value_or("");
      result.description = session.targetDescription.c_str();
    }
  });
}

x3d_status x3d_session_pick(const x3d_session *pointer, const x3d_ray *ray,
                            x3d_pick_hit *hits, size_t capacity, size_t *count) {
  return boundary([&] {
    auto &total = output(count);
    require(hits || !capacity, X3D_ERR_ARGUMENT, "hit buffer is null");
    const auto &session = checkedSession(pointer);
    std::optional<sdk::Ray> bearing;
    if (ray) {
      const auto vector = [](const float v[3]) {
        require(std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]),
                X3D_ERR_ARGUMENT, "ray must be finite");
        return x3d::core::SFVec3f{v[0], v[1], v[2]};
      };
      bearing = sdk::Ray{vector(ray->origin), vector(ray->direction)};
      const auto &d = bearing->direction;
      require(d.x != 0 || d.y != 0 || d.z != 0, X3D_ERR_ARGUMENT, "ray direction is zero");
    }
    const auto picks = session.runtime->pickAll(bearing, capacity);
    require(!picks.budgetExceeded, X3D_ERR_LIMIT, "pick traversal exceeded its visit limit");
    const auto &ctx = session.runtime->context();
    const auto handle = [&](const sdk::X3DNode *node) -> const x3d_node * {
      if (!node || ctx.isStaticDescendant(node)) return nullptr;
      // Issue a tracked identity even for an anonymous or scope-local node.
      auto owner = ctx.sceneNodeRef(node);
      return owner ? handleFor(session, owner) : nullptr;
    };
    auto &steps = session.pickSteps;
    steps.clear();
    size_t length = 0;
    for (const auto &hit : picks.hits) length += hit.steps.size();
    steps.reserve(length); // Keep every returned path stable while filling later hits.
    for (const auto &hit : picks.hits) {
      auto &out = *hits++;
      out = {};
      out.item_id = session.liveItems.contains(hit.itemId) ? hit.itemId : UINT32_MAX;
      out.triangle_index = hit.triangleIndex;
      copy3(out.barycentric, hit.barycentric);
      out.distance = hit.distance;
      copy3(out.point, hit.point);
      copy3(out.normal, hit.normal);
      out.geometry = handle(hit.geometry);
      out.path_count = hit.steps.size();
      out.path = steps.data() + steps.size();
      for (const auto &step : hit.steps) {
        auto &entry = steps.emplace_back();
        entry.node = handle(step.node);
        entry.field = viewOf(step.field);
        entry.index = step.index;
        if (!entry.node) continue;
        entry.def = viewOf(step.node->getDEF());
        entry.enters_inline = step.inlineScene != nullptr;
        if (step.protoInstance) entry.proto_name = viewOf(step.protoInstance->name);
      }
      out.shape = steps.back().node;
    }
    total = picks.total;
  });
}

x3d_status x3d_session_node_type(const x3d_session *pointer, const x3d_node *handle, x3d_string *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    session.nodeType = std::string(node->nodeTypeName());
    result = {session.nodeType.data(), session.nodeType.size()};
  });
}

x3d_status x3d_session_field_count(const x3d_session *pointer, const x3d_node *handle, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    result = runtime::scene_info::fields(session.runtime->context(), &session.runtime->scene(), *node).size();
  });
}

x3d_status x3d_session_field_desc(const x3d_session *pointer, const x3d_node *handle, size_t index,
                                  x3d_field_desc *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    const auto fields = runtime::scene_info::fields(session.runtime->context(), &session.runtime->scene(), *node);
    require(index < fields.size(), X3D_ERR_NOT_FOUND, "field index is out of range");
    result = describe(session, fields[index]);
  });
}

x3d_status x3d_session_find_field(const x3d_session *pointer, const x3d_node *handle, const char *field,
                                  x3d_field_desc *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    result = describe(session, findField(session, *node, field));
  });
}

} // extern "C"

// ---- Editing a document ----

namespace {

sdk::SceneBuilder &editorOf(x3d_doc &doc) {
  if (!doc.editor) doc.editor = std::make_unique<sdk::SceneBuilder>(std::move(doc.document));
  return *doc.editor;
}

// Run a builder call, reporting its checks as argument errors.
template <class F> auto edit(F &&fn) {
  try {
    return fn();
  } catch (const std::invalid_argument &e) {
    throw OwnedError{X3D_ERR_ARGUMENT, e.what()};
  }
}

x3d_doc_node *handleFor(x3d_doc &doc, const std::shared_ptr<sdk::X3DNode> &node) {
  auto &slot = doc.handles[node.get()];
  if (!slot) slot = std::make_unique<x3d_doc_node>(x3d_doc_node{&doc, node});
  return slot.get();
}

x3d_doc_node &checkedDocNode(x3d_doc &doc, const x3d_doc_node *pointer) {
  auto &handle = required(const_cast<x3d_doc_node *>(pointer));
  require(handle.doc == &doc, X3D_ERR_ARGUMENT, "node belongs to another document");
  return handle;
}

std::string_view keep(x3d_doc &doc, std::size_t slot, std::string text) {
  doc.scratch[slot] = std::move(text);
  return doc.scratch[slot];
}

runtime::ProtoInstance *instanceOf(x3d_doc &doc, const sdk::X3DNode &node) {
  auto &sources = doc.doc().scene.expandedSources;
  const auto it = sources.find(const_cast<sdk::X3DNode *>(&node));
  return it == sources.end() ? nullptr : &it->second;
}

const std::vector<runtime::ProtoField> &interfaceOf(const runtime::ProtoInstance &instance) {
  if (instance.declaration) return instance.declaration->interface;
  require(instance.externDeclaration != nullptr, X3D_ERR_INTERNAL, "PROTO instance without a declaration");
  return instance.externDeclaration->interface;
}

const runtime::ProtoField &interfaceField(const runtime::ProtoInstance &instance, const char *name) {
  require(name && *name, X3D_ERR_ARGUMENT, "field name is empty");
  for (const auto &f : interfaceOf(instance))
    if (f.name == name) return f;
  throw OwnedError{X3D_ERR_NOT_FOUND, "PROTO " + instance.name + " has no field '" + name + "'"};
}

// The node's fields: reflected, then author-declared.
std::vector<FieldInfo> docFields(x3d_doc &doc, const sdk::X3DNode &node) {
  std::vector<FieldInfo> fields(node.fields().begin(), node.fields().end());
  if (const auto &store = doc.doc().scene.authorFields)
    for (auto &f : store->authorFields(node)) fields.push_back(std::move(f));
  return fields;
}

struct DocField {
  FieldInfo info;
  bool author = false;
};

DocField docField(x3d_doc &doc, const sdk::X3DNode &node, const char *name) {
  require(name && *name, X3D_ERR_ARGUMENT, "field name is empty");
  if (const auto *f = runtime::findField(node, name)) return {*f, false};
  if (const auto &store = doc.doc().scene.authorFields)
    for (auto &f : store->authorFields(node))
      if (f.x3dName == name) return {std::move(f), true};
  throw OwnedError{X3D_ERR_NOT_FOUND, std::string(node.nodeTypeName()) + " has no field '" + name + "'"};
}

std::any parseText(x3d::core::X3DFieldType type, const std::string &field, const char *text) {
  require(text != nullptr, X3D_ERR_ARGUMENT, "text is null");
  if (auto problem = x3d::codec::checkValueSyntax(type, text))
    throw OwnedError{X3D_ERR_PARSE, field + ": " + *problem};
  std::any value = x3d::codec::parseValue(type, text);
  require(value.has_value(), X3D_ERR_PARSE, "the value cannot be parsed from text");
  return value;
}

bool holdsNodes(x3d::core::X3DFieldType type) {
  return type == x3d::core::X3DFieldType::SFNode || type == x3d::core::X3DFieldType::MFNode;
}

// The nodes in a slot: the root list, a reflected node field or an author one.
std::vector<std::shared_ptr<sdk::X3DNode>> slotNodes(x3d_doc &doc, const x3d_doc_node *parent,
                                                     const char *field) {
  if (!parent) return doc.doc().scene.rootNodes;
  const auto &node = *checkedDocNode(doc, parent).node;
  require(!instanceOf(doc, node), X3D_ERR_UNSUPPORTED,
          "the node fields of a PROTO instance are not editable");
  const auto f = docField(doc, node, field);
  require(holdsNodes(f.info.type), X3D_ERR_TYPE, "the field does not hold nodes");
  const std::any value = f.author ? doc.doc().scene.authorFields->getValue(node, f.info.x3dName)
                                  : (f.info.get ? f.info.get(node) : std::any{});
  if (!value.has_value()) return {};
  if (f.info.type == x3d::core::X3DFieldType::SFNode) {
    auto one = std::any_cast<x3d::core::SFNode>(value);
    return one ? std::vector<std::shared_ptr<sdk::X3DNode>>{one} : std::vector<std::shared_ptr<sdk::X3DNode>>{};
  }
  return std::any_cast<x3d::core::MFNode>(value);
}

bool reachable(x3d_doc &doc, const sdk::X3DNode *node) {
  bool found = false;
  std::unordered_set<const sdk::X3DNode *> seen;
  auto visit = [&](const std::shared_ptr<sdk::X3DNode> &n) { found = found || n.get() == node; };
  for (const auto &root : doc.doc().scene.rootNodes)
    if (root && !found) x3d::authoring::detail::walkNodes(root, seen, visit);
  return found;
}

// Drop what a PROTO instance's body keeps outside the node graph: its peer
// nodes (§4.4.4.3) and its internal ROUTEs.
void retireBody(x3d_doc &doc, const std::shared_ptr<sdk::X3DNode> &primary) {
  auto &scene = doc.doc().scene;
  std::unordered_set<const sdk::X3DNode *> body, seen, peers;
  auto collect = [&](const std::shared_ptr<sdk::X3DNode> &n) { body.insert(n.get()); };
  x3d::authoring::detail::walkNodes(primary, seen, collect);
  for (const auto &placement : scene.protoPeerPlacements)
    if (placement.primary.lock() == primary)
      if (auto peer = placement.peer.lock()) {
        peers.insert(peer.get());
        x3d::authoring::detail::walkNodes(peer, seen, collect);
      }
  std::erase_if(scene.protoPeerPlacements, [&](const auto &p) { return p.primary.lock() == primary; });
  std::erase_if(scene.protoPeerNodes, [&](const auto &n) { return peers.count(n.get()) > 0; });
  std::erase_if(scene.resolvedProtoRoutes, [&](const runtime::ResolvedProtoRoute &r) {
    return body.count(r.from.get()) || body.count(r.to.get());
  });
}

// Rebuild a PROTO instance's body after an interface value changed, and put
// the new body where the old one was.
void reexpand(x3d_doc &doc, x3d_doc_node &handle, runtime::ProtoInstance instance) {
  auto &scene = doc.doc().scene;
  const auto old = handle.node;
  runtime::ExpandGuard guard;
  std::vector<runtime::ProtoWarning> warnings;
  const auto resolver = doc.pendingProtoResolver ? doc.pendingProtoResolver : x3d::codec::localFileProtoResolver;
  auto fresh = runtime::expandInstance(instance, scene, resolver, doc.baseDir, guard, warnings);
  if (!fresh)
    throw OwnedError{X3D_ERR_UNSUPPORTED, "PROTO " + instance.name + " could not be expanded" +
                                              (warnings.empty() ? "" : ": " + warnings.front().detail)};
  fresh->setDEF(old->getDEF());
  if (!doc.retired.erase(old.get())) retireBody(doc, old);
  // Every slot that held the old body now holds the new one.
  for (auto &root : scene.rootNodes)
    if (root == old) root = fresh;
  std::unordered_set<const sdk::X3DNode *> seen;
  auto swap = [&](const std::shared_ptr<sdk::X3DNode> &n) {
    for (const auto &f : n->fields()) {
      if (!holdsNodes(f.type) || !f.get || !f.set) continue;
      const std::any v = f.get(*n);
      if (f.type == x3d::core::X3DFieldType::SFNode) {
        if (std::any_cast<const x3d::core::SFNode &>(v) == old) f.set(*n, std::any(x3d::core::SFNode(fresh)));
      } else {
        auto list = std::any_cast<x3d::core::MFNode>(v);
        bool hit = false;
        for (auto &c : list)
          if (c == old) c = fresh, hit = true;
        if (hit) f.set(*n, std::any(std::move(list)));
      }
    }
  };
  for (const auto &root : scene.rootNodes)
    if (root && root != fresh) x3d::authoring::detail::walkNodes(root, seen, swap);
  if (const std::string def = old->getDEF(); !def.empty()) {
    auto it = scene.defs.find(def);
    if (it != scene.defs.end() && it->second == old) it->second = fresh;
  }
  for (auto &r : scene.routes) {
    if (r.from.lock() == old) r.from = fresh;
    if (r.to.lock() == old) r.to = fresh;
  }
  instance.expanded = true;
  scene.expandedSources.erase(old.get());
  scene.expandedSources[fresh.get()] = std::move(instance);
  if (!reachable(doc, fresh.get())) {
    retireBody(doc, fresh);
    doc.retired.insert(fresh.get());
  }
  auto owned = std::move(doc.handles[old.get()]);
  doc.handles.erase(old.get());
  handle.node = fresh;
  doc.handles[fresh.get()] = std::move(owned);
}

} // namespace

extern "C" {

x3d_status x3d_doc_create_node(x3d_doc *pointer, const char *type, x3d_doc_node **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    require(type && *type, X3D_ERR_ARGUMENT, "node type is empty");
    auto &builder = editorOf(doc);
    auto &scene = doc.doc().scene;
    std::shared_ptr<sdk::X3DNode> node;
    const auto proto = scene.findProto(type);
    std::shared_ptr<runtime::ExternProtoDeclaration> externProto;
    for (const auto &e : scene.externProtoDeclarations)
      if (e && e->name == type) externProto = e;
    if (proto || externProto) {
      runtime::ProtoInstance instance;
      instance.name = type;
      instance.declaration = proto;
      if (!proto) instance.externDeclaration = externProto;
      runtime::ExpandGuard guard;
      std::vector<runtime::ProtoWarning> warnings;
      const auto resolver = doc.pendingProtoResolver ? doc.pendingProtoResolver : x3d::codec::localFileProtoResolver;
      node = runtime::expandInstance(instance, scene, resolver, doc.baseDir, guard, warnings);
      if (!node)
        throw OwnedError{X3D_ERR_UNSUPPORTED, std::string("PROTO ") + type + " could not be expanded" +
                                                  (warnings.empty() ? "" : ": " + warnings.front().detail)};
      instance.expanded = true;
      scene.expandedSources[node.get()] = std::move(instance);
      retireBody(doc, node); // live once inserted
      doc.retired.insert(node.get());
    } else {
      node = edit([&] { return builder.create(type).shared(); });
    }
    result = handleFor(doc, node);
  });
}

x3d_status x3d_doc_find_def(x3d_doc *pointer, const char *def_name, x3d_doc_node **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    require(def_name && *def_name, X3D_ERR_ARGUMENT, "DEF name is empty");
    auto node = doc.doc().scene.resolve(def_name);
    require(bool(node), X3D_ERR_NOT_FOUND, "unknown DEF name");
    result = handleFor(doc, node);
  });
}

x3d_status x3d_doc_node_describe(x3d_doc *pointer, const x3d_doc_node *handle, x3d_doc_node_info *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &node = *checkedDocNode(doc, handle).node;
    const auto *instance = instanceOf(doc, node);
    result.type = viewOf(keep(doc, 0, instance ? instance->name : std::string(node.nodeTypeName())));
    result.def = viewOf(keep(doc, 1, node.getDEF()));
    result.proto_instance = instance != nullptr;
    result.in_scene = reachable(doc, &node);
  });
}

x3d_status x3d_doc_set_def(x3d_doc *pointer, x3d_doc_node *handle, const char *def_name) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &node = checkedDocNode(doc, handle);
    auto &builder = editorOf(doc);
    if (!def_name || !*def_name) edit([&] { builder.undefine(node.node); });
    else edit([&] { builder.define(node.node, def_name); });
  });
}

x3d_status x3d_doc_field_count(x3d_doc *pointer, const x3d_doc_node *handle, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &node = *checkedDocNode(doc, handle).node;
    if (const auto *instance = instanceOf(doc, node)) result = interfaceOf(*instance).size();
    else result = docFields(doc, node).size();
  });
}

x3d_status x3d_doc_field_desc(x3d_doc *pointer, const x3d_doc_node *handle, size_t index,
                              x3d_field_desc *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &node = *checkedDocNode(doc, handle).node;
    if (const auto *instance = instanceOf(doc, node)) {
      const auto &fields = interfaceOf(*instance);
      require(index < fields.size(), X3D_ERR_NOT_FOUND, "field index is out of range");
      keep(doc, 2, fields[index].name);
      result = {doc.scratch[2].c_str(), x3d::c_api::typeTag(fields[index].type), accessOf(fields[index].access)};
      return;
    }
    const auto fields = docFields(doc, node);
    require(index < fields.size(), X3D_ERR_NOT_FOUND, "field index is out of range");
    keep(doc, 2, fields[index].x3dName);
    result = {doc.scratch[2].c_str(), x3d::c_api::typeTag(fields[index]), accessOf(fields[index].access)};
  });
}

x3d_status x3d_doc_get_field_text(x3d_doc *pointer, const x3d_doc_node *handle, const char *field,
                                  x3d_buffer *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &node = *checkedDocNode(doc, handle).node;
    std::string text;
    if (const auto *instance = instanceOf(doc, node)) {
      const auto &f = interfaceField(*instance, field);
      require(!holdsNodes(f.type), X3D_ERR_TYPE, "the field holds nodes");
      const auto *given = runtime::proto_detail::instanceValue(*instance, f.name);
      const std::any &value = given && given->value.has_value() ? given->value : f.value;
      require(value.has_value(), X3D_ERR_NOT_READABLE, "the field holds no value");
      text = x3d::codec::formatValue(f.type, value);
    } else {
      const auto f = docField(doc, node, field);
      require(!holdsNodes(f.info.type), X3D_ERR_TYPE, "the field holds nodes; use x3d_doc_child");
      if (f.info.isEnum() && f.info.getEnumString) {
        text = f.info.getEnumString(node);
      } else {
        const std::any value = f.author ? doc.doc().scene.authorFields->getValue(node, f.info.x3dName)
                                        : (f.info.get ? f.info.get(node) : std::any{});
        require(value.has_value(), X3D_ERR_NOT_READABLE, "the field holds no value");
        text = x3d::codec::formatValue(f.info.type, value);
      }
    }
    auto *data = static_cast<char *>(std::malloc(text.size() + 1));
    if (!data) throw std::bad_alloc();
    std::memcpy(data, text.c_str(), text.size() + 1);
    result = {data, text.size()};
  });
}

x3d_status x3d_doc_set_field_text(x3d_doc *pointer, x3d_doc_node *handle, const char *field,
                                  const char *text) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &node = checkedDocNode(doc, handle);
    auto &builder = editorOf(doc);
    require(text != nullptr, X3D_ERR_ARGUMENT, "text is null");
    if (auto *instance = instanceOf(doc, *node.node)) {
      const auto &f = interfaceField(*instance, field);
      require(!holdsNodes(f.type), X3D_ERR_TYPE, "the field holds nodes");
      require(f.access == AccessType::InputOutput || f.access == AccessType::InitializeOnly,
              X3D_ERR_NOT_WRITABLE, "the field holds no value");
      auto copy = *instance;
      runtime::ProtoFieldValue value;
      value.name = f.name;
      value.value = parseText(f.type, f.name, text);
      runtime::proto_detail::setInstanceFieldValue(copy, std::move(value));
      reexpand(doc, node, std::move(copy));
      return;
    }
    const auto f = docField(doc, *node.node, field);
    require(!holdsNodes(f.info.type), X3D_ERR_TYPE, "the field holds nodes; use x3d_doc_insert");
    require(f.info.access == AccessType::InputOutput || f.info.access == AccessType::InitializeOnly,
            X3D_ERR_NOT_WRITABLE, "the field holds no value");
    if (f.author) {
      doc.doc().scene.authorFields->setValue(*node.node, f.info.x3dName,
                                             parseText(f.info.type, f.info.x3dName, text));
      return;
    }
    if (!f.info.isEnum()) parseText(f.info.type, f.info.x3dName, text); // report bad text as PARSE
    try {
      x3d::authoring::Node<sdk::X3DNode>(builder, node.node).set(f.info.x3dName, std::string(text));
    } catch (const std::invalid_argument &e) {
      throw OwnedError{f.info.isEnum() ? X3D_ERR_PARSE : X3D_ERR_ARGUMENT, e.what()};
    }
  });
}

x3d_status x3d_doc_child_count(x3d_doc *pointer, const x3d_doc_node *parent, const char *field,
                               size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    result = slotNodes(doc, parent, field).size();
  });
}

x3d_status x3d_doc_child(x3d_doc *pointer, const x3d_doc_node *parent, const char *field, size_t index,
                         x3d_doc_node **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto nodes = slotNodes(doc, parent, field);
    require(index < nodes.size() && nodes[index], X3D_ERR_NOT_FOUND, "no node at this index");
    result = handleFor(doc, nodes[index]);
  });
}

x3d_status x3d_doc_insert(x3d_doc *pointer, x3d_doc_node *parent, const char *field, size_t index,
                          x3d_doc_node *child) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &node = checkedDocNode(doc, child);
    auto &builder = editorOf(doc);
    std::shared_ptr<sdk::X3DNode> into;
    if (parent) {
      into = checkedDocNode(doc, parent).node;
      require(!instanceOf(doc, *into), X3D_ERR_UNSUPPORTED,
              "the node fields of a PROTO instance are not editable");
      if (field && *field && !runtime::findField(*into, field)) {
        const auto f = docField(doc, *into, field); // an author field, or NOT_FOUND
        require(holdsNodes(f.info.type), X3D_ERR_TYPE, "the field does not hold nodes");
        throw OwnedError{X3D_ERR_UNSUPPORTED, "inserting into an author-declared field is not supported"};
      }
    }
    if (const auto *instance = instanceOf(doc, *node.node); instance && instance->containerField != "children" &&
                                                            (!field || !*field) && into)
      field = instance->containerField.c_str();
    edit([&] { builder.insert(into, field ? field : "", index, node.node); });
    // A PROTO instance coming back into the scene gets a fresh body.
    std::vector<std::shared_ptr<sdk::X3DNode>> revive;
    std::unordered_set<const sdk::X3DNode *> seen;
    auto find = [&](const std::shared_ptr<sdk::X3DNode> &n) {
      if (doc.retired.count(n.get())) revive.push_back(n);
    };
    x3d::authoring::detail::walkNodes(node.node, seen, find);
    for (const auto &n : revive) {
      doc.retired.erase(n.get());
      reexpand(doc, *handleFor(doc, n), *instanceOf(doc, *n));
    }
  });
}

x3d_status x3d_doc_remove(x3d_doc *pointer, x3d_doc_node *parent, const char *field, size_t index) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &builder = editorOf(doc);
    std::shared_ptr<sdk::X3DNode> from;
    if (parent) {
      from = checkedDocNode(doc, parent).node;
      require(!instanceOf(doc, *from), X3D_ERR_UNSUPPORTED,
              "the node fields of a PROTO instance are not editable");
      require(field && *field, X3D_ERR_ARGUMENT, "field name is empty");
      if (!runtime::findField(*from, field)) {
        docField(doc, *from, field); // NOT_FOUND for an unknown field
        throw OwnedError{X3D_ERR_UNSUPPORTED, "removing from an author-declared field is not supported"};
      }
    }
    const auto taken = edit([&] { return builder.remove(from, field ? field : "", index); });
    // PROTO instances that left the scene stop running their bodies.
    std::unordered_set<const sdk::X3DNode *> seen, live;
    auto mark = [&](const std::shared_ptr<sdk::X3DNode> &n) { live.insert(n.get()); };
    for (const auto &root : doc.doc().scene.rootNodes)
      if (root) x3d::authoring::detail::walkNodes(root, live, mark);
    std::vector<std::shared_ptr<sdk::X3DNode>> gone;
    auto find = [&](const std::shared_ptr<sdk::X3DNode> &n) {
      if (instanceOf(doc, *n) && !doc.retired.count(n.get()) && !live.count(n.get())) gone.push_back(n);
    };
    if (taken) x3d::authoring::detail::walkNodes(taken, seen, find);
    for (const auto &n : gone) {
      retireBody(doc, n);
      doc.retired.insert(n.get());
    }
  });
}

x3d_status x3d_doc_route_count(x3d_doc *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(pointer).doc().scene.routes.size();
  });
}

x3d_status x3d_doc_route(x3d_doc *pointer, size_t index, x3d_route_info *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &routes = doc.doc().scene.routes;
    require(index < routes.size(), X3D_ERR_NOT_FOUND, "route index is out of range");
    const auto &r = routes[index];
    result.from_node = viewOf(keep(doc, 0, r.fromNode));
    result.from_field = viewOf(keep(doc, 1, r.fromField));
    result.to_node = viewOf(keep(doc, 2, r.toNode));
    result.to_field = viewOf(keep(doc, 3, r.toField));
  });
}

x3d_status x3d_doc_add_route(x3d_doc *pointer, x3d_doc_node *from, const char *from_field, x3d_doc_node *to,
                             const char *to_field) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &source = checkedDocNode(doc, from);
    auto &sink = checkedDocNode(doc, to);
    require(from_field && *from_field && to_field && *to_field, X3D_ERR_ARGUMENT, "field name is empty");
    auto &builder = editorOf(doc);
    // The builder's route() sees reflected fields only, so every endpoint is
    // checked here, then added unchecked.
    struct End {
      x3d::core::X3DFieldType type;
      AccessType access;
    };
    const auto describeEnd = [&](const sdk::X3DNode &node, const std::string &name) -> End {
      if (const auto *instance = instanceOf(doc, node)) {
        std::string bare = name;
        for (const auto &f : interfaceOf(*instance))
          if (f.name == name) return End{f.type, f.access};
        if (bare.rfind("set_", 0) == 0) bare = bare.substr(4);
        else if (bare.size() > 8 && bare.compare(bare.size() - 8, 8, "_changed") == 0)
          bare = bare.substr(0, bare.size() - 8);
        for (const auto &f : interfaceOf(*instance))
          if (f.name == bare && f.access == AccessType::InputOutput) return End{f.type, f.access};
        throw OwnedError{X3D_ERR_NOT_FOUND, "PROTO " + instance->name + " has no field '" + name + "'"};
      }
      if (const auto *f = x3d::authoring::detail::findRouteField(node, name)) return End{f->type, f->access};
      const auto f = docField(doc, node, name.c_str());
      return End{f.info.type, f.info.access};
    };
    const End s = describeEnd(*source.node, from_field), d = describeEnd(*sink.node, to_field);
    require(s.access == AccessType::OutputOnly || s.access == AccessType::InputOutput, X3D_ERR_ARGUMENT,
            "the source field is not an output");
    require(d.access == AccessType::InputOnly || d.access == AccessType::InputOutput, X3D_ERR_ARGUMENT,
            "the destination field is not an input");
    require(runtime::sameWireType(s.type, d.type), X3D_ERR_TYPE, "the fields have different types");
    edit([&] { builder.routeUnchecked(source.node, from_field, sink.node, to_field); });
  });
}

x3d_status x3d_doc_remove_route(x3d_doc *pointer, size_t index) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &builder = editorOf(doc);
    require(index < doc.doc().scene.routes.size(), X3D_ERR_NOT_FOUND, "route index is out of range");
    edit([&] { builder.unroute(index); });
  });
}

} // extern "C"
