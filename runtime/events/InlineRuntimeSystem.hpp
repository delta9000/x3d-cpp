#ifndef X3D_RUNTIME_INLINE_RUNTIME_SYSTEM_HPP
#define X3D_RUNTIME_INLINE_RUNTIME_SYSTEM_HPP

#include "CoreTypes.hpp"
#include "DynamicField.hpp"
#include "InlineExpand.hpp" // InlineResolver and wireInlineImports
#include "LoadSensorSystem.hpp" // ChildStatus
#include "OrderedNodeMap.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DSystem.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::nodes { class GeoLOD; }

namespace x3d::runtime {

namespace detail {
// Substitution leaves the original InlineGeometry outside the live graph.
// Visit each original at the position of its mounted geometry.
inline void forEachInlineGeometry(const Scene &scene, const auto &visit) {
  if (scene.expandedInlines.empty()) return;
  forEachNode(scene, [&](X3DNode *geometry) {
    if (auto it = scene.expandedInlines.find(geometry); it != scene.expandedInlines.end())
      visit(geometry, it->second);
  });
}
} // namespace detail

// §9.4.2: load=`FALSE` removes the content; a changed URL replaces it. The
// same holds for an X3D 4.1 InlineGeometry, whose loaded geometry node stands
// in its Shape's geometry slot while loaded. A §9.3.2 autoRefresh
// (UrlRefreshSystem) unloads the content and loads the url again.
class InlineRuntimeSystem : public System {
public:
  InlineRuntimeSystem(Scene &scene, InlineResolver resolver, std::string baseUrl);
  ~InlineRuntimeSystem() override;

  // Each active URL-loaded GeoLOD tile retains a separate authored scene.
  void visitActiveGeoLodTiles(const auto &visit) const {
    const auto emit = [&](const auto &tile) {
      if (tile.group && tile.scene) visit(tile.group.get(), *tile.scene);
    };
    for (const auto &[node, state] : geoLods_) {
      for (const auto &tile : state.shown()) emit(tile);
    }
  }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &ctx) override;
  void update(double now, X3DExecutionContext &ctx) override;

  /// How the load of the current url stands for an Inline or InlineGeometry this
  /// system runs; nullopt for any other node.
  std::optional<ChildStatus> loadStatus(const X3DNode *node) const;

  /// ROUTEs bound by runtime Inline loads since the last call: those added and
  /// those rejected (indices into Scene::routes).
  BridgeResult takeLateRoutes();

private:
  struct Tile {
    std::shared_ptr<Scene> scene;
    std::shared_ptr<X3DNode> group;
    std::optional<Scene::InlineFallbackCursor> fallback;
    std::set<std::pair<std::string, std::string>> reportedRejections;
    std::uint64_t lastAttempt = 0;
    // What a displayed tile adds to the lists of the live Scene, kept here
    // while the tile is hidden.
    std::vector<SFNode> peers;
    std::vector<Scene::ProtoPeerPlacement> placements;
    std::vector<ResolvedProtoRoute> routes;
  };
  struct GeoLodState {
    std::string baseUrl;
    Tile root;
    Tile children[4];
    int displayed = -1;

    std::span<const Tile> shown() const {
      if (displayed == 0) return {&root, 1};
      return displayed == 1 ? std::span<const Tile>(children) : std::span<const Tile>();
    }
  };
  // A released tile. It keeps its nodes until every system has let go of them.
  struct Released {
    Tile tile;
    std::vector<std::shared_ptr<Scene>> inlineScenes;
    std::vector<std::weak_ptr<X3DNode>> nodes; // whose author fields go
  };

  struct Loaded {
    SFNode original;
    SFNode geometry; // selected node in a substituted InlineGeometry slot
    std::vector<std::weak_ptr<X3DNode>> parents; // placements of the substituted geometry
    MFString url;
    std::uint64_t generation = 0; // UrlRefreshSystem::generation at load
    bool smooth = true;           // InlineGeometry.smooth at load (§9.4.3)
    std::uint64_t urlWrites = 0;  // urlWrites() at load
    // How often the document the geometry came from names it; counted once it has left.
    std::optional<long> documentUses = std::nullopt;
  };
  struct GeometryPlacement;

  void expandSite(const SFNode &node, const auto &expanded);
  void loadTile(Tile &state, const MFString &urls, const char *field,
                const x3d::nodes::GeoLOD &lod, const std::string &base, X3DExecutionContext &ctx);
  const Scene &tileSource(const SFNode &lod) const;
  std::unordered_set<const X3DNode *> tileContent(const Tile &tile, const X3DExecutionContext &ctx) const;
  void addToScene(Tile &tile);
  void takeFromScene(Tile &tile, const X3DExecutionContext &ctx);
  void releaseTile(Tile &tile, X3DExecutionContext &ctx);
  void finishReleases(X3DExecutionContext &ctx);
  void releaseRemoved(X3DExecutionContext &ctx);
  bool geometryInUse(Loaded &entry) const;
  void enrollInlineGeometry(X3DExecutionContext &ctx);
  void showGeoLod(x3d::nodes::GeoLOD *lod, GeoLodState &state, int level,
                  X3DExecutionContext &ctx);
  void updateGeoLod(X3DNode *node, GeoLodState &state, X3DExecutionContext &ctx);
  std::uint64_t urlWrites(const X3DNode *n) const;
  GeometryPlacement geometryPlacement(const X3DNode *target) const;
  void unload(X3DNode *inlineNode, X3DExecutionContext &ctx);

  Scene &scene_;
  BridgeResult lateRoutes_;
  InlineResolver resolver_;
  std::string baseUrl_;
  std::vector<X3DNode *> inlines_;
  std::unordered_set<X3DNode *> seen_;
  struct Attempt {
    MFString url;
    std::uint64_t urlWrites = 0; // urlWrites() then
    bool operator==(const Attempt &) const = default;
  };
  std::unordered_map<X3DNode *, Attempt> attempted_;
  std::unordered_map<X3DNode *, std::uint64_t> urlWrites_; // url events received
  std::uint64_t lastPoll_ = ~std::uint64_t{0}; // tick of the last pending poll
  OrderedNodeMap<X3DNode, Loaded> loaded_;
  // Inlines (and InlineGeometry originals whose geometry left) that left the
  // scene with their content, and the scene topology
  // for which that content was last found in use.
  std::unordered_map<X3DNode *, std::uint64_t> removed_;
  OrderedNodeMap<X3DNode, GeoLodState> geoLods_;
  std::vector<Tile> departed_; // displayed tiles of GeoLODs that left the scene
  std::vector<Released> released_;
};

} // namespace x3d::runtime

#endif
