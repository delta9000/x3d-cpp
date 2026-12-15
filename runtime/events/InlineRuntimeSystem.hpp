#ifndef X3D_RUNTIME_INLINE_RUNTIME_SYSTEM_HPP
#define X3D_RUNTIME_INLINE_RUNTIME_SYSTEM_HPP

#include "InlineExpand.hpp" // InlineResolver and wireInlineImports
#include "X3DSystem.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace x3d::nodes { class GeoLOD; }

namespace x3d::runtime {

struct BridgeResult;

namespace detail {
void forEachInlineGeometry(const Scene &scene,
                           const std::function<void(X3DNode *, const std::shared_ptr<X3DNode> &)> &visit);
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
    visitTiles(std::cref(visit));
  }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &ctx) override;
  void update(double now, X3DExecutionContext &ctx) override;

  /// ROUTEs bound by runtime Inline loads since the last call: those added and
  /// those rejected (indices into Scene::routes).
  BridgeResult takeLateRoutes();

private:
  struct State;
  struct Tile;
  struct GeoLodState;
  struct Loaded;
  struct GeometryPlacement;

  void visitTiles(const std::function<void(X3DNode *, Scene &)> &visit) const;
  void expandSite(const std::shared_ptr<X3DNode> &node, const auto &expanded);
  void loadTile(Tile &state, const std::vector<std::string> &urls, const char *field,
                const x3d::nodes::GeoLOD &lod, const Scene &source,
                const std::string &base, std::uint64_t generation);
  void retireTile(Tile &tile, X3DExecutionContext &ctx);
  void showGeoLod(x3d::nodes::GeoLOD *lod, GeoLodState &state, int level,
                  X3DExecutionContext &ctx);
  void updateGeoLod(X3DNode *node, GeoLodState &state, X3DExecutionContext &ctx);
  std::uint64_t urlWrites(const X3DNode *n) const;
  GeometryPlacement geometryPlacement(const X3DNode *target) const;
  void unload(X3DNode *inlineNode, X3DExecutionContext &ctx);

  Scene &scene_;
  InlineResolver resolver_;
  std::string baseUrl_;
  std::unique_ptr<State> state_;
};

} // namespace x3d::runtime

#endif
