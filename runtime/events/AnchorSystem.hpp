// AnchorSystem.hpp — Anchor activation (ISO/IEC 19775-1 §9.4.1).
// An Anchor's children are pointer-sensitive: a click (button press and release
// over the same Anchor's geometry) activates it. Its url is tried in order:
//   * "#Name"  — bind the Viewpoint DEF'd Name in this scene (the in-scene case);
//   * anything else — handed to the embedder's activation handler, which loads a
//     replacement world, opens a separate window (§9.4.1 cases b/c, steered by
//     `parameter`, e.g. "target=_blank"), or ignores it. The runtime is headless,
//     so with no handler installed a non-fragment url does nothing.
// A pointing-device sensor that grabbed the pointer this tick wins (§20.2.1);
// while a press on an Anchor is held the Anchor owns the pointer, so navigation
// does not also drag or `LOOKAT` on the same click.
#ifndef X3D_RUNTIME_ANCHOR_SYSTEM_HPP
#define X3D_RUNTIME_ANCHOR_SYSTEM_HPP

#include "AssetResolver.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/Anchor.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"

#include <any>
#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::runtime {
using namespace x3d::core;

/// The innermost Anchor on the pick path. Returns null if the pick has none.
inline X3DNode *resolveAnchor(const PickResult &pick) {
  if (!pick.hit) return nullptr;
  for (auto it = pick.path.rbegin(); it != pick.path.rend(); ++it)
    if (dynamic_cast<const x3d::nodes::Anchor *>(*it))
      return const_cast<X3DNode *>(*it);
  return nullptr;
}

/// An activation handed to the host when ordered URL processing reaches an
/// external target. The node is borrowed for the duration of the callback.
struct AnchorActivation {
  X3DNode *anchor = nullptr;
  MFString url; // Complete authored list, in order.
  MFString parameter;
  std::string baseUrl; // Directory of the document that authored the Anchor.
  std::string description;
  // One descriptor per authored entry, including empty entries and fragments.
  std::vector<extract::ResourceRequest> requests;
};

using AnchorActivationHandler = std::function<void(const AnchorActivation &)>;

class AnchorSystem : public System {
public:
  /// Legacy callback for an external activation (§9.4.1).
  using AnchorHandler = std::function<void(X3DNode *anchor, const MFString &url,
                                           const MFString &parameter)>;
  static AnchorActivationHandler adaptAnchorHandler(AnchorHandler handler) {
    if (!handler) return {};
    return [handler = std::move(handler)](const AnchorActivation &activation) {
      handler(activation.anchor, activation.url, activation.parameter);
    };
  }

  void setAnchorHandler(AnchorHandler handler) {
    setAnchorActivationHandler(adaptAnchorHandler(std::move(handler)));
  }

  void setAnchorActivationHandler(AnchorActivationHandler handler) {
    handler_ = std::move(handler);
  }

  /// Look up the source directory for an Anchor when it activates.
  void setBaseUrlResolver(std::function<std::string(const X3DNode &)> resolver) {
    baseUrlResolver_ = std::move(resolver);
  }

  /// In-scene fragment misses recorded during activation, in occurrence order.
  const std::vector<extract::ResourceDiagnostic> &resourceDiagnostics() const {
    return resourceDiagnostics_;
  }

  // Inventory: Anchors present (else the per-click pick is skipped) and the
  // scene's viewpoints by DEF name, for "#Name" urls.
  void attach(X3DNode *node, X3DExecutionContext & /*ctx*/) override {
    if (dynamic_cast<x3d::nodes::Anchor *>(node)) ++anchors_;
    if (x3d::nodes::X3DInterfaceRegistry::nodeImplements(
            node, x3d::nodes::InterfaceId::X3DViewpointNode) &&
        !node->getDEF().empty())
      viewpointsByDef_.emplace(node->getDEF(), node);
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (dynamic_cast<x3d::nodes::Anchor *>(node) && anchors_) --anchors_;
    if (pressed_ == node) pressed_ = nullptr;
    for (auto it = viewpointsByDef_.begin(); it != viewpointsByDef_.end();)
      if (it->second == node) it = viewpointsByDef_.erase(it); else ++it;
  }

  void update(double /*now*/, X3DExecutionContext &ctx) override {
    const PointerState &ps = ctx.pointerState();
    const bool down = ps.present && ps.buttonDown;
    const bool pressEdge = down && !wasDown_;
    const bool releaseEdge = !down && wasDown_;
    wasDown_ = down;
    if (anchors_ == 0) return;

    if (pressEdge) {
      pressed_ = ctx.pointerConsumedBySensor() || ctx.pointerReservedForNavigation()
                     ? nullptr
                     : resolveAnchor(ctx.pickPointer());
    }
    if (pressed_ && down) ctx.setPointerConsumedBySensor(true); // hold the pointer
    if (releaseEdge && pressed_) {
      X3DNode *a = pressed_;
      pressed_ = nullptr;
      if (ps.present && resolveAnchor(ctx.pickPointer()) == a) activate(a, ctx);
    }
  }

private:
  void activate(X3DNode *node, X3DExecutionContext &ctx) {
    auto *a = dynamic_cast<x3d::nodes::Anchor *>(node);
    if (!a) return;
    const std::string baseUrl =
        baseUrlResolver_ ? baseUrlResolver_(*node) : std::string{};
    const MFString &urls = a->getUrl();
    for (const std::string &url : urls) {
      if (url.size() > 1 && url[0] == '#') {
        auto it = viewpointsByDef_.find(url.substr(1));
        if (it == viewpointsByDef_.end()) {
          resourceDiagnostics_.push_back(
              {extract::ResourceDiagnostic::Reason::Unresolved, baseUrl, url,
               "Anchor", node->getDEF(), "url"});
          continue;
        }
        ctx.postEvent(it->second, "set_bind", std::any(SFBool{true}));
        return;
      }
      if (url.empty()) continue;
      if (handler_) {
        AnchorActivation activation{node, urls, a->getParameter(), baseUrl,
                                    a->getDescription(), {}};
        activation.requests.reserve(urls.size());
        for (std::size_t i = 0; i < urls.size(); ++i) {
          activation.requests.push_back(
              {urls[i], baseUrl, extract::AssetKind::Anchor, node, "url", i,
               urls.size()});
        }
        handler_(activation);
      }
      return;
    }
  }

  AnchorActivationHandler handler_;
  std::function<std::string(const X3DNode &)> baseUrlResolver_;
  std::vector<extract::ResourceDiagnostic> resourceDiagnostics_;
  std::unordered_map<std::string, X3DNode *> viewpointsByDef_;
  std::size_t anchors_ = 0;
  X3DNode *pressed_ = nullptr;
  bool wasDown_ = false;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_ANCHOR_SYSTEM_HPP
