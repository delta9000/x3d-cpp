// RenderedTextureSystem.hpp — §18.4.7 RenderedTexture (X3D 4.1) capture
// schedule and isActive. Each tick it decides, per RenderedTexture, whether the
// consumer draws the texture for this frame and whether it may save the image
// to `url`; SceneExtractor::renderedTextures() reads the decision.
//
//   * enabled FALSE: no draw, no output.
//   * singleFrame TRUE: one draw, then the last image is kept. Writing any field
//     of the node (other than isActive) draws once more and starts a new series.
//   * singleFrame FALSE: a draw every updateInterval seconds (0: every tick).
//   * update (§18.4.7 draft signature): ALWAYS draws every tick and
//     NEXT_FRAME_ONLY draws once and then sets update back to NONE; NONE
//     leaves the schedule to singleFrame and updateInterval.
//   * Output: each draw may be saved while `url` is not empty and fewer than
//     maxNumberFrames (0: unlimited) files have been saved in this series.
//     isActive is TRUE while output is in progress: from the first saved file
//     until the series ends (singleFrame TRUE: after its one file; otherwise at
//     the maxNumberFrames limit), `url` is emptied or the node is disabled.
#ifndef X3D_RUNTIME_RENDERED_TEXTURE_SYSTEM_HPP
#define X3D_RUNTIME_RENDERED_TEXTURE_SYSTEM_HPP

#include "X3DExecutionContext.hpp"
#include "NodeKind.hpp"
#include "X3DSystem.hpp"
#include "x3d/nodes/RenderedTexture.hpp"

#include <any>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>

namespace x3d::runtime {

class RenderedTextureSystem : public System {
public:
  // This tick's decision for one RenderedTexture.
  struct Capture {
    bool render = false; // draw the texture for this frame
    bool write = false;  // the consumer may save this frame's image
    int frame = 0;       // 1-based file number within the series (when write)
  };

  ~RenderedTextureSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!hasNodeKind(node, kKindRenderedTexture)) return;
    auto *texture = dynamic_cast<x3d::nodes::RenderedTexture *>(node);
    if (!texture) return;
    nodes_[texture] = State{};
    ctx.addFieldWriteListener(
        node, ctx.guardCallback(*this, [this, texture](const FieldAddress &a) {
          if (a.node != texture || a.field == "isActive") return;
          auto it = nodes_.find(texture);
          if (it == nodes_.end()) return;
          if (a.field == "update" && it->second.resettingUpdate) {
            it->second.resettingUpdate = false; // our own NEXT_FRAME_ONLY -> NONE
            return;
          }
          it->second.armed = true;
        }));
  }

  void detach(X3DNode *node, X3DExecutionContext &ctx) override {
    auto *texture = dynamic_cast<x3d::nodes::RenderedTexture *>(node);
    if (texture && nodes_.erase(texture)) ctx.removeFieldWriteListeners(node);
  }

  void update(double now, X3DExecutionContext &ctx) override {
    // A tick re-runs systems until its cascade drains (isActive is one such
    // event). Decide once per tick, and again for a node written during it.
    const bool again = decided_ && ctx.tickGeneration() == decidedGeneration_;
    decided_ = true;
    decidedGeneration_ = ctx.tickGeneration();
    for (auto &[texture, state] : nodes_) {
      if (again && !state.armed) continue;
      if (state.armed) {
        state.armed = false;
        state.drawn = false;
        state.saved = 0;
        state.lastDraw = -std::numeric_limits<double>::infinity();
      }
      Capture c;
      const bool enabled = texture->getEnabled();
      const bool single = texture->getSingleFrame();
      const bool hasUrl = !texture->getUrl().empty();
      const int limit = texture->getMaxNumberFrames();
      const std::string update = texture->getUpdate();
      if (enabled && (update == "ALWAYS" || update == "NEXT_FRAME_ONLY")) {
        c.render = true;
        state.lastDraw = now;
        state.drawn = true; // a later NONE keeps this image
        if (update == "NEXT_FRAME_ONLY") {
          state.resettingUpdate = true;
          (void)ctx.writePhysicalField(texture, "update", std::any(x3d::core::SFString{"NONE"}));
        }
        if (hasUrl && (limit <= 0 || state.saved < limit)) {
          c.write = true;
          c.frame = ++state.saved;
        }
      } else if (enabled) {
        if (single) {
          c.render = !state.drawn;
          state.drawn = true;
        } else {
          const double interval = texture->getUpdateInterval();
          c.render = !(interval > 0) || now - state.lastDraw >= interval;
          if (c.render) state.lastDraw = now;
        }
        if (c.render && hasUrl && (limit <= 0 || state.saved < limit)) {
          c.write = true;
          c.frame = ++state.saved;
        }
      }
      const bool active = enabled && hasUrl &&
                          (c.write || ((!single || update == "ALWAYS") && state.saved > 0 &&
                                       (limit <= 0 || state.saved < limit)));
      if (active != state.active) {
        state.active = active;
        ctx.postOutputEvent(texture, "isActive", std::any(SFBool{active}));
      }
      state.capture = c;
    }
  }

  // The decision of the last tick; no draw for an unknown node or before the
  // first tick.
  Capture capture(const X3DNode *texture) const {
    auto *key = const_cast<x3d::nodes::RenderedTexture *>(
        dynamic_cast<const x3d::nodes::RenderedTexture *>(texture));
    auto it = key ? nodes_.find(key) : nodes_.end();
    return it == nodes_.end() ? Capture{} : it->second.capture;
  }

private:
  struct State {
    bool armed = true;   // start a new series on the next tick
    bool drawn = false;  // singleFrame: the one draw has happened
    bool active = false; // the last isActive sent (initially FALSE)
    bool resettingUpdate = false; // NEXT_FRAME_ONLY reset write in flight
    int saved = 0;       // files offered in this series
    double lastDraw = -std::numeric_limits<double>::infinity();
    Capture capture;
  };
  std::unordered_map<x3d::nodes::RenderedTexture *, State> nodes_;
  bool decided_ = false;
  std::uint64_t decidedGeneration_ = 0;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_RENDERED_TEXTURE_SYSTEM_HPP
