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
#include "FontMetrics.hpp"
#include "TextExtract.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"
#include "x3d/nodes/Text.hpp"

#include <any>
#include <string>
#include <unordered_map>
#include <utility>

namespace x3d::runtime {

class TextSystem : public System {
public:
  explicit TextSystem(extract::FontMetrics metrics = {}) : metrics_(std::move(metrics)) {}
  ~TextSystem() override { retireCallbacksBeforeDestruction(); }

  /// Use the FontMetrics the extractor draws with; every Text is laid out
  /// again and changed outputs are sent.
  void setFontMetrics(extract::FontMetrics metrics) {
    metrics_ = std::move(metrics);
    invalidate();
  }

  /// The host's fonts changed: lay every Text out again on the next tick and
  /// send the outputs that changed.
  void invalidate() {
    for (auto &entry : texts_) entry.second.recheck = true;
  }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!dynamic_cast<x3d::nodes::Text *>(node)) return;
    texts_[node].redraw = true;
    ctx.addFieldWriteListener(
        node, ctx.guardCallback(*this, [this, node](const FieldAddress &a) {
          auto found = texts_.find(node);
          if (found == texts_.end()) return;
          if (a.node == node) {
            if (a.field == "string" || a.field == "fontStyle" || a.field == "length" ||
                a.field == "maxExtent")
              found->second.redraw = true;
          } else if (a.node && a.node == fontStyleOf(*node)) {
            found->second.redraw = true;
          }
        }));
  }

  void detach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (texts_.erase(node)) ctx.removeFieldWriteListeners(node);
  }

  void update(double now, X3DExecutionContext &ctx) override {
    const bool newTick = !ticked_ || now != lastTick_;
    ticked_ = true;
    lastTick_ = now;
    for (auto &[node, state] : texts_) {
      // A Text whose glyphs were loading is laid out again once per tick.
      if (!state.redraw && !state.recheck && !(state.pending && newTick)) continue;
      const bool redraw = state.redraw;
      state.redraw = state.recheck = false;
      extract::TextLayoutResult layout;
      extract::text_detail::GlyphDependencies glyphs;
      (void)extract::buildTextMesh(*node, metrics_, &layout, &glyphs);
      state.pending = glyphs.pending;
      Outputs next;
      next.textBounds = SFVec2f{layout.textBoundsX, layout.textBoundsY};
      next.lineBounds.reserve(layout.lineBounds.size());
      for (const auto &b : layout.lineBounds) next.lineBounds.push_back(SFVec2f{b.width, b.height});
      next.origin = SFVec3f{layout.originX, layout.originY, layout.originZ};
      if (!redraw && state.sent && next == state.last) continue;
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
  std::unordered_map<X3DNode *, State> texts_;
  double lastTick_ = 0;
  bool ticked_ = false;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TEXT_SYSTEM_HPP
