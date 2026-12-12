// AnchorSystem.hpp — Anchor activation (ISO/IEC 19775-1 §9.4.1).
// An Anchor's children are pointer-sensitive: a click (button press and release
// over the same Anchor's geometry) activates it. Its url is tried in order:
//   * "#Name"  — bind the Viewpoint DEF'd Name in this scene (the in-scene case);
//   * non-empty external targets — offered to the embedder, which can replace
//     the world or open a separate window (§9.4.1 cases b/c, steered by
//     `parameter`, e.g. "target=_blank"). Unhandled targets fall through.
// A pointing-device sensor that grabbed the pointer this tick wins (§20.2.1);
// while a press on an Anchor is held the Anchor owns the pointer, so navigation
// does not also drag or `LOOKAT` on the same click.
#ifndef X3D_RUNTIME_ANCHOR_SYSTEM_HPP
#define X3D_RUNTIME_ANCHOR_SYSTEM_HPP

#include "AssetResolver.hpp"
#include "NodeKind.hpp"
#include "PickSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/Anchor.hpp"
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

class Scene;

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
  // In the candidate callback, check a parsed X3D world before scheduling
  // navigation. A rejected world makes the SDK try the next candidate.
  // Borrowed for this callback only. The whole-list legacy callback omits it.
  std::function<bool(const Scene &)> checkWorld;
};

using AnchorActivationHandler = std::function<void(const AnchorActivation &)>;

/// Offer one external URL. Ready accepts it and ends traversal, Failed
/// advances to the next entry, and Pending retries this entry on a later tick.
/// The activation and request are borrowed for the duration of the call.
using AnchorCandidateHandler = std::function<extract::AssetStatus(
    const AnchorActivation &, const extract::ResourceRequest &)>;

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

  void setAnchorCandidateHandler(AnchorCandidateHandler handler) {
    pending_.reset();
    candidateHandler_ = std::move(handler);
  }

  /// Look up the source directory for an Anchor when it activates.
  void setBaseUrlResolver(std::function<std::string(const X3DNode &)> resolver) {
    baseUrlResolver_ = std::move(resolver);
  }

  void setWorldCompatibility(std::function<bool(const std::shared_ptr<X3DNode> &,
                                               const Scene &)> check) {
    worldCompatible_ = std::move(check);
  }

  /// In-scene fragment misses and incompatible worlds, in occurrence order.
  const std::vector<extract::ResourceDiagnostic> &resourceDiagnostics() const {
    return resourceDiagnostics_;
  }

  // Skip the per-click pick in scenes without Anchors.
  void attach(X3DNode *node, X3DExecutionContext & /*ctx*/) override {
    if (hasNodeKind(node, kKindAnchor)) ++anchors_;
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (dynamic_cast<x3d::nodes::Anchor *>(node) && anchors_) --anchors_;
    if (pressed_ == node) pressed_ = nullptr;
    if (pending_ && pending_->activation.anchor == node) pending_.reset();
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
      if (ps.present && resolveAnchor(ctx.pickPointer()) == a) {
        pending_.reset();
        activate(a, ctx);
        return;
      }
    }
    if (pending_) {
      auto pending = std::move(*pending_);
      pending_.reset();
      if (const auto anchor = ctx.sceneNodeRef(pending.activation.anchor))
        tryCandidates(std::move(pending.activation), pending.index, ctx);
    }
  }

private:
  struct PendingActivation {
    AnchorActivation activation;
    std::size_t index;
  };

  void activate(X3DNode *node, X3DExecutionContext &ctx) {
    const auto *anchor = dynamic_cast<const x3d::nodes::Anchor *>(node);
    if (!anchor) return;
    AnchorActivation activation{
        node, anchor->getUrl(), anchor->getParameter(),
        baseUrlResolver_ ? baseUrlResolver_(*node) : std::string{},
        anchor->getDescription(), {}, {}};
    activation.requests.reserve(activation.url.size());
    for (std::size_t i = 0; i < activation.url.size(); ++i) {
      activation.requests.push_back(
          {activation.url[i], activation.baseUrl, extract::AssetKind::Anchor,
           node, "url", i, activation.url.size()});
    }
    tryCandidates(std::move(activation), 0, ctx);
  }

  void tryCandidates(AnchorActivation activation, std::size_t start,
                     X3DExecutionContext &ctx) {
    X3DNode *node = activation.anchor;
    // Keep the source alive if a host callback removes it from the scene.
    const auto anchor = ctx.sceneNodeRef(node);
    for (std::size_t i = start; i < activation.requests.size(); ++i) {
      const auto &request = activation.requests[i];
      const auto &url = activation.url[i];
      if (url.size() > 1 && url[0] == '#') {
        if (ctx.bindViewpointFragment(node, url)) return;
        resourceDiagnostics_.push_back(
            {extract::ResourceDiagnostic::Reason::Unresolved, activation.baseUrl, url,
             "Anchor", node->getDEF(), "url"});
        continue;
      }
      if (url.empty()) continue;
      if (candidateHandler_) {
        bool compatible = true;
        activation.checkWorld = [&](const Scene &model) {
          if (compatible && worldCompatible_ && !worldCompatible_(anchor, model)) {
            compatible = false;
            resourceDiagnostics_.push_back(
                {extract::ResourceDiagnostic::Reason::CapabilityMismatch,
                 activation.baseUrl, url, "Anchor", node->getDEF(), "url"});
          }
          return compatible;
        };
        const auto status = candidateHandler_(activation, request);
        activation.checkWorld = {};
        if (compatible && status == extract::AssetStatus::Ready) return;
        if (anchor && !ctx.sceneNodeRef(node)) return;
        if (compatible && status == extract::AssetStatus::Pending) {
          if (anchor) pending_ = PendingActivation{std::move(activation), i};
          return;
        }
      } else if (handler_) {
        handler_(activation);
        return;
      }
    }
  }

  AnchorActivationHandler handler_;
  AnchorCandidateHandler candidateHandler_;
  std::optional<PendingActivation> pending_;
  std::function<std::string(const X3DNode &)> baseUrlResolver_;
  std::function<bool(const std::shared_ptr<X3DNode> &, const Scene &)> worldCompatible_;
  std::vector<extract::ResourceDiagnostic> resourceDiagnostics_;
  std::size_t anchors_ = 0;
  X3DNode *pressed_ = nullptr;
  bool wasDown_ = false;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_ANCHOR_SYSTEM_HPP
