// TextureProjectorSystem.hpp — §42.3.1 X3DTextureProjectorNode.aspectRatio.
// aspectRatio is an output: the width / height of the image the projector
// projects. For a PixelTexture that is its image field. An ImageTexture or
// MovieTexture reports its size through the X3D 4.1 width and height outputs
// once it loads (TextureOutputs.hpp: RuntimeSession sends them for the images
// the TextureResolver decodes, including a projector's, and a movie host
// calls reportTextureLoaded), so the ratio follows those fields. The event is
// sent when the System attaches and whenever the projector's texture, that
// PixelTexture's image or that texture's width or height changes to a
// different ratio. Nothing is sent before the size is known.
#ifndef X3D_RUNTIME_TEXTURE_PROJECTOR_SYSTEM_HPP
#define X3D_RUNTIME_TEXTURE_PROJECTOR_SYSTEM_HPP

#include "GeometryBounds.hpp"
#include "NodeKind.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"
#include "x3d/nodes/X3DTextureProjectorNode.hpp"

#include <any>
#include <unordered_map>

namespace x3d::runtime {

class TextureProjectorSystem : public System {
public:
  ~TextureProjectorSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!hasNodeKind(node, kKindTextureProjector)) return;
    projectors_[node] = 0.0f;
    report(node, ctx);
    ctx.addFieldWriteListener(
        node, ctx.guardCallback(*this, [this, node, &ctx](const FieldAddress &a) {
          if (a.node == node && a.field == "texture") report(node, ctx);
          else if ((a.field == "image" || a.field == "width" || a.field == "height") &&
                   a.node == texture(node))
            report(node, ctx);
        }));
  }

  void detach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (projectors_.erase(node)) ctx.removeFieldWriteListeners(node);
  }

  void update(double, X3DExecutionContext &) override {}

private:
  static const X3DNode *texture(const X3DNode *projector) {
    return geombounds::getNode(*projector, "texture").get();
  }

  void report(X3DNode *projector, X3DExecutionContext &ctx) {
    const X3DNode *t = texture(projector);
    if (!t) return;
    int width = 0, height = 0;
    if (t->nodeTypeName() == "PixelTexture") {
      const auto image = geombounds::getField<x3d::core::SFImage>(*t, "image", {});
      width = image.width;
      height = image.height;
    } else if (t->nodeTypeName() == "ImageTexture" || t->nodeTypeName() == "MovieTexture") {
      width = geombounds::getField<int>(*t, "width", 0);
      height = geombounds::getField<int>(*t, "height", 0);
    }
    if (width <= 0 || height <= 0) return;
    const float ratio = static_cast<float>(width) / static_cast<float>(height);
    float &last = projectors_[projector];
    if (ratio == last) return;
    last = ratio;
    ctx.postPhysicalEvent(projector, "aspectRatio", std::any(x3d::core::SFFloat(ratio)));
  }

  std::unordered_map<X3DNode *, float> projectors_; // last ratio sent (0: none).
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TEXTURE_PROJECTOR_SYSTEM_HPP
