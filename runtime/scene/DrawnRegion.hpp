// DrawnRegion.hpp — where a placement is drawn on the surface, and the ray a
// pointer has there. Content of a Viewport node, and of a node with a `viewport`
// field, is drawn with a projection of its own rectangle (ADR-0035), so one pointer
// position is another world ray in it. A LayoutLayer cuts its content to its layout
// rectangle (§36.4.3). namespace x3d::runtime.
#ifndef X3D_RUNTIME_DRAWN_REGION_HPP
#define X3D_RUNTIME_DRAWN_REGION_HPP

#include "LayoutFrames.hpp"
#include "Ray.hpp"
#include "RenderItemRefs.hpp"
#include "RenderItemView.hpp"

#include <optional>

namespace x3d::runtime {

/// In surface fractions, as RenderItem::viewport and RenderItem::clip.
struct DrawnRegion {
  extract::ViewportFractions layer; ///< the region of the layer it is in
  extract::ViewportFractions viewport, clip;

  /// Whether `n` can give its content another region.
  static bool changedBy(const nodes::X3DNode &n);
  /// Continue below `n`. `isLayer`: it is an entry of LayerSet.layers.
  void enter(const nodes::X3DNode &n, bool isLayer, int surfaceWidth, int surfaceHeight);
  /// The whole of a layer: an entry of LayerSet.layers, or null.
  static DrawnRegion ofLayer(const nodes::X3DNode *layer, int surfaceWidth, int surfaceHeight);
  static DrawnRegion of(const extract::PathKey &path, int surfaceWidth, int surfaceHeight);

  bool cut() const { return viewport != layer || !clip.full(); }
};

/// The picture position that a layer's pointer ray stands for.
class PointerSight {
public:
  /// Nothing when `ray` is not a line of sight of the camera, such as that of
  /// a tracked wand: it has no picture position.
  static std::optional<PointerSight> of(const extract::Picture &picture,
                                        const extract::ViewportFractions &layer, const Ray &ray);

  /// Whether it is in this part of the picture.
  bool within(const extract::ViewportFractions &viewport) const;
  /// Whether content of `region` can show at the position.
  bool shows(const DrawnRegion &region) const;
  /// The ray through the position in the projection of `region`, from the
  /// depth where the layer's ray starts. Nothing for an empty region.
  std::optional<Ray> through(const DrawnRegion &region) const;
  /// A distance along such a ray times this is the distance at which the
  /// layer's ray is as deep. Depth decides what is drawn in front.
  float perDistance(const Ray &through) const;

private:
  extract::Picture picture_;
  Ray ray_;
  bool inside(const extract::ViewportRegion &pixels) const;
  double x_ = 0, y_ = 0; // pixels from the lower left
  SFVec3f depth_;        // the direction of growing depth
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DRAWN_REGION_HPP
