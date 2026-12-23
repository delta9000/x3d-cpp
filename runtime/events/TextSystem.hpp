// TextSystem.hpp — §15.4.2 Text outputs origin, lineBounds and textBounds.
//
// The outputs are generated when the text is drawn and redrawn: when the Text
// first attaches and whenever its string, fontStyle, length or maxExtent
// field, or a field of its FontStyle, changes. Each redraw sends all three
// events at the timestamp of the change, so ROUTEs from them run in the same
// tick (§4.4.8.3). The layout is the one the extractor draws with
// (buildTextMesh with the same FontMetrics). When the host's fonts change
// (FontMetrics replaced, SceneExtractor::invalidateText or invalidateGlyphs)
// or a glyph the layout used was still loading, every affected Text is laid
// out again and the outputs that changed are sent.
#ifndef X3D_RUNTIME_TEXT_SYSTEM_HPP
#define X3D_RUNTIME_TEXT_SYSTEM_HPP

#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "NodeKind.hpp"
#include "FontMetrics.hpp"
#include "TextExtract.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/X3DFontStyleNode.hpp"

#include <algorithm>
#include <any>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

class TextSystem : public System {
public:
  explicit TextSystem(extract::FontMetrics metrics = {}) : metrics_(std::move(metrics)) {}
  ~TextSystem() override { retireCallbacksBeforeDestruction(); }

  /// Use the FontMetrics the extractor draws with; every Text is laid out
  /// again and changed outputs are sent.
  void setFontMetrics(extract::FontMetrics metrics, extract::FontShaper shaper = {}) {
    metrics_ = std::move(metrics);
    shaper_ = std::move(shaper);
    invalidate();
  }

  /// The host's fonts changed: lay every Text out again on the next tick and
  /// send the outputs that changed.
  void invalidate() {
    for (auto &entry : texts_) entry.second.recheck = true;
  }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!hasNodeKind(node, kKindText)) return;
    if (texts_.try_emplace(node).second) order_.push_back(node);
    texts_[node].redraw = true;
    ctx.addNodeFieldWriteListener(
        node, ctx.guardCallback(*this, [this, node](const FieldAddress &a) {
          auto found = texts_.find(node);
          if (found == texts_.end()) return;
          if (a.field == "string" || a.field == "fontStyle" || a.field == "length" ||
              a.field == "maxExtent")
            found->second.redraw = true;
        }));
    // One listener for every FontStyle, matched to the Texts that use it in
    // update(): a scene-wide listener per Text would make every field write
    // cost the number of Texts.
    if (std::exchange(styleListener_, true)) return;
    ctx.addFieldWriteListener(ctx.guardCallback(*this, [this](const FieldAddress &a) {
      if (hasNodeKind(a.node, kKindPickMeshSource) && // cheap; true of every font style
          dynamic_cast<const x3d::nodes::X3DFontStyleNode *>(a.node))
        writtenStyles_.insert(a.node);
    }));
  }

  void detach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!texts_.erase(node)) return;
    order_.erase(std::remove(order_.begin(), order_.end(), node), order_.end());
    ctx.removeFieldWriteListeners(node);
  }

  void update(double now, X3DExecutionContext &ctx) override {
    const bool newTick = !ticked_ || now != lastTick_;
    ticked_ = true;
    lastTick_ = now;
    const auto writtenStyles = std::exchange(writtenStyles_, {});
    // In the order the nodes were attached, so the order of the events does
    // not depend on where the nodes are in memory.
    for (X3DNode *node : order_) {
      State &state = texts_.at(node);
      if (!writtenStyles.empty() && writtenStyles.contains(fontStyleOf(*node))) state.redraw = true;
      // A Text whose glyphs were loading is laid out again once per tick.
      if (!state.redraw && !state.recheck && !(state.pending && newTick)) continue;
      const bool redraw = state.redraw;
      state.redraw = state.recheck = false;
      extract::TextLayoutResult layout;
      extract::text_detail::GlyphDependencies glyphs;
      (void)extract::buildTextMesh(*node, metrics_, &layout, &glyphs, shaper_);
      state.pending = glyphs.pending;
      Outputs next;
      next.textBounds = SFVec2f{layout.textBoundsX, layout.textBoundsY};
      next.lineBounds.reserve(layout.lineBounds.size());
      for (const auto &b : layout.lineBounds) next.lineBounds.push_back(SFVec2f{b.width, b.height});
      next.origin = SFVec3f{layout.originX, layout.originY, layout.originZ};
      if (!redraw && state.sent && next == state.last) {
        ctx.markBoundsChanged(node); // the glyphs drawn can differ all the same
        continue;
      }
      state.last = next;
      state.sent = true;
      ctx.postOutputEvent(node, "origin", std::any(next.origin));
      ctx.postOutputEvent(node, "lineBounds", std::any(next.lineBounds));
      ctx.postOutputEvent(node, "textBounds", std::any(next.textBounds));
    }
  }

private:
  struct Outputs {
    SFVec2f textBounds{0, 0};
    MFVec2f lineBounds;
    SFVec3f origin{0, 0, 0};
    bool operator==(const Outputs &) const = default;
  };
  struct State {
    bool redraw = false;  // a field change: send all three outputs
    bool recheck = false; // fonts changed: send the outputs that changed
    bool pending = false; // a glyph was still loading
    bool sent = false;
    Outputs last;
  };

  static const X3DNode *fontStyleOf(const X3DNode &text) {
    return geombounds::getNode(text, "fontStyle").get();
  }

  extract::FontMetrics metrics_;
  extract::FontShaper shaper_;
  std::unordered_map<X3DNode *, State> texts_;
  std::vector<X3DNode *> order_; // texts_' keys, in attach order
  std::unordered_set<const X3DNode *> writtenStyles_; // since the last update(); compared, not read
  bool styleListener_ = false;
  double lastTick_ = 0;
  bool ticked_ = false;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TEXT_SYSTEM_HPP
