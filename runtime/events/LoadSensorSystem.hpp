// LoadSensorSystem.hpp
// §9.4.3 Networking — LoadSensor as a live X3DNetworkSensorNode. A time-driven
// System observes each LoadSensor's watched X3DUrlObject children per tick,
// resolving their load state through the injected extract::AssetResolver seam,
// and emits isActive / isLoaded / loadTime / progress per the spec. Per-sensor
// state lives here in a map, never on the node (the node model stays pure data).
// IO-free: the system is pure over the seam and ships no concrete backend. The
// default resolver is the null stub (Failed); an app injects a real backend —
// e.g. the CLI wires io::file::makeFileResolver (path-confined local files; ADR-0038),
// which stays out of the public SDK headers.
// Design: x3d-cpp@db23737:docs/superpowers/specs/2026-07-17-loadsensor-design.md.
#ifndef X3D_RUNTIME_LOAD_SENSOR_SYSTEM_HPP
#define X3D_RUNTIME_LOAD_SENSOR_SYSTEM_HPP

#include "AssetResolver.hpp"
#include "TextureResolver.hpp"
#include "CoreTypes.hpp"
#include "OrderedNodeMap.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include <any>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace x3d::nodes { class LoadSensor; }

namespace x3d::runtime {

class Scene;

// Per-child resolution status the system tracks across ticks.
enum class ChildStatus { NotStarted, Loading, Ready, Failed };

// A headed embedder's per-child ruling. `watch=false` drops the child from the
// watch set entirely; `vacuousReady=true` treats it as instantly loaded without
// any resolver call (e.g. an Anchor whose target is an in-scene DEF). `kind`
// selects the AssetResolver intent branch.
struct ChildLoadPlan {
  bool watch = true;
  bool vacuousReady = false;
  extract::AssetKind kind = extract::AssetKind::Inline;
};
using ChildLoadPolicy = std::function<ChildLoadPlan(X3DNode *child, const Scene &)>;

// Whether a texture child's image decodes, for a session that decodes
// textures: Ready, Pending (ask again on a later tick) or Failed (the bytes are
// not an image; try the next url). nullopt: the session does not decode, so
// arriving bytes count as loaded.
using TextureDecodeProbe = std::function<std::optional<extract::TextureResolveStatus>(
    const std::shared_ptr<X3DNode> &texture, const std::string &url)>;

// Annex I.3.3 separates source loading from readiness for shader activity.
struct ShaderLoadReport {
  ChildStatus source;
  bool compiled;
  std::uint64_t refreshGeneration;
};

class LoadSensorSystem : public System {
public:
  explicit LoadSensorSystem(extract::AssetResolver resolver = nullptr,
                            extract::AssetResolverWithBase resolverWithBase = {},
                            std::string baseUrl = {});

  void setScene(const Scene *s);
  void setChildLoadPolicy(ChildLoadPolicy p);
  void setShaderLoadProbe(std::function<std::optional<ShaderLoadReport>(const X3DNode *)> probe);
  /// §9.4.3 isLoaded means the content is usable: with a probe, a texture
  /// child loads when its image decodes, not when its bytes arrive.
  void setTextureDecodeProbe(TextureDecodeProbe probe);
  /// §9.4.3: with a probe, an Inline or InlineGeometry child follows its own
  /// load, so a file that arrived but is not usable X3D has failed. nullopt
  /// leaves the child to the asset resolver.
  void setInlineLoadProbe(std::function<std::optional<ChildStatus>(const X3DNode *)> probe);
  void setSensorHook(std::function<void(X3DNode *, bool, double)> h);
  void setChildStateHook(std::function<void(X3DNode *, X3DNode *, ChildStatus)> h);

  void attach(X3DNode *node, X3DExecutionContext &) override;
  void detach(X3DNode *node, X3DExecutionContext &) override;
  void update(double now, X3DExecutionContext &ctx) override;
  void endTick(double now, X3DExecutionContext &ctx) override;

private:
  void evaluate(double now, X3DExecutionContext &ctx, bool afterShaderStaging);

  struct ChildState {
    ChildStatus status = ChildStatus::NotStarted;
    std::size_t candidate = 0;       // next MFString index to try
    MFString lastUrl;
    bool lastLoad = true;
    std::weak_ptr<Scene> content;
    bool preseeded = false;          // parse-time expanded Inline (already Ready)
    std::uint64_t shaderRefreshGeneration = 0;
  };
  struct SensorState {
    std::unordered_map<X3DNode *, ChildState> children;
    bool active = false;
    bool terminal = false;           // burst emitted; idle until a watched-child reset
    bool everEvaluated = false;      // set by the first evaluation
    double activatedAt = 0.0;
    float lastProgress = -1.0f;
    std::uint64_t lastGen = 0;       // tick this sensor was last processed
    std::optional<double> shaderPendingSince;
  };

  template <typename T>
  void emit(X3DExecutionContext &ctx, X3DNode *n, const char *field, T v) {
    ctx.postPhysicalEvent(n, field, std::any(v));
  }

  // Transition a child's status, firing the childHook on change only.
  void setChildStatus(ChildState &cs, X3DNode *child,
                      x3d::nodes::LoadSensor *sensor, ChildStatus s);

  extract::AssetResolver resolver_;
  extract::AssetResolverWithBase resolverWithBase_;
  std::string baseUrl_;
  const Scene *scene_ = nullptr;
  ChildLoadPolicy policy_;
  std::function<std::optional<ShaderLoadReport>(const X3DNode *)> shaderLoadProbe_;
  TextureDecodeProbe textureDecodeProbe_;
  std::function<std::optional<ChildStatus>(const X3DNode *)> inlineLoadProbe_;
  std::function<void(X3DNode *, bool, double)> sensorHook_;
  std::function<void(X3DNode *, X3DNode *, ChildStatus)> childHook_;
  OrderedNodeMap<x3d::nodes::LoadSensor, SensorState> state_;
  std::unordered_set<std::string> readyMemo_; // ADR-0045: memo Ready only.
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_LOAD_SENSOR_SYSTEM_HPP
