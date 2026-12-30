// PointerState.hpp — consumer→runtime input holder for the pointing-device seam.
// Holds the current world-space ray, primary-button state, and pointer-present
// flag. A monotonic `revision` counter is bumped by every setter so the
// PointingSensorSystem can cheaply detect "changed since last tick" without
// comparing field values.
// Pure data + setters; no logic. (input seam, spec §4.1/§6.)
#ifndef X3D_RUNTIME_POINTER_STATE_HPP
#define X3D_RUNTIME_POINTER_STATE_HPP

#include "Ray.hpp"

#include <cstddef>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace x3d::nodes { class X3DNode; }
namespace x3d::runtime::extract { struct Picture; }

namespace x3d::runtime {

/**
 * @brief Holds the current pointer input snapshot for one frame.
 * @details Owned by X3DExecutionContext. The consumer calls the context's
 *          setPointer / setPointerButton / setPointerPresent between ticks;
 *          each call bumps `revision` so the PointingSensorSystem can
 *          skip ticks where nothing changed (§20.4.4 — isOver events are only
 *          generated when the pointer moves). Every button change is also
 *          queued in `edges` with the pointer of that moment, so a press and a
 *          release between two ticks both reach the sensors.
 */
struct PointerState {
    /// Current world-space bearing supplied by the consumer (renderer). Used for
    /// picking / pointing-device sensors — not for navigation drag (the ray moves
    /// with the camera, so it can't be a stable drag reference; see screenX/Y).
    Ray ray{};

    /// Normalized cursor position in the viewport, supplied by the consumer:
    /// x rightward, y upward, nominally [0,1] across the view. This is the
    /// camera-independent signal NavigationSystem uses for `EXAMINE`/`FLY` drag, so a
    /// drag produces the same rotation regardless of scene scale and a still
    /// cursor never self-navigates as the camera turns.
    float screenX = 0.0f;
    float screenY = 0.0f;

    /// True while the primary pointer button is depressed.
    bool buttonDown = false;

    /// True while the pointer is inside the view / active input region.
    bool present = false;

    /// Held modifier keys (kModifierShift / kModifierCtrl / kModifierAlt in
    /// NavigationMode.hpp). EXPLORE navigation reads them (§23.4.4).
    unsigned modifiers = 0;

    /// §35 layered scenes: one world-space ray per layer under the cursor, in
    /// render order (bottom layer first). Each layer has its own camera, so the
    /// same screen point is a different world ray in each; the host builds them
    /// from SceneExtractor::layers() (see extract::cameraRay). Empty = `ray` is
    /// the only ray and is tested against every rendered, pickable layer.
    struct LayerRay {
        const x3d::nodes::X3DNode *layer = nullptr; // null = layer 0
        Ray ray{};
        // World distance from the ray origin to the far plane. Zero keeps the
        // bearing for an ongoing drag outside the viewport, without a hit.
        float pickDistance = std::numeric_limits<float>::infinity();
        // The picture the ray points into: a Viewport node in the layer needs
        // it to find the ray in its own part of the picture. A size of 0 is the
        // context's surface. The context fills in what its own camera shows
        // when the ray is set.
        std::shared_ptr<const extract::Picture> picture{};
    };
    std::vector<LayerRay> layerRays;

    /// The picture that `ray` points into, by the camera of `pictured`. Set with
    /// the ray, as LayerRay::picture.
    std::shared_ptr<const extract::Picture> picture{};
    const x3d::nodes::X3DNode *pictured = nullptr;

    /// The layer rays go with `ray`, so the next setRay drops them. Those a host
    /// sets itself stay until it sets others.
    bool layerRaysOfRay = false;

    /// The ray for `layer`: its entry in layerRays, else `ray`.
    const Ray &rayFor(const x3d::nodes::X3DNode *layer) const {
        const LayerRay *entry = entryFor(layer);
        return entry ? entry->ray : ray;
    }

    /// The picture that ray points into, if known.
    const extract::Picture *pictureFor(const x3d::nodes::X3DNode *layer) const {
        if (const LayerRay *entry = entryFor(layer)) return entry->picture.get();
        return layer == pictured ? picture.get() : nullptr;
    }

    /// Its entry, or null.
    const LayerRay *entryFor(const x3d::nodes::X3DNode *layer) const {
        for (const auto &lr : layerRays)
            if (lr.layer == layer) return &lr;
        return nullptr;
    }

    /// Monotonic counter; bumped by every setter call.
    unsigned long revision = 0;

    /// Bumped only by setRay and setLayerRays: a change of the bearing.
    /// §20.4 sends hit and drag outputs for each movement, not for a press or
    /// release where the pointer stands still.
    unsigned long motion = 0;

    /// Button changes not yet seen by a tick, oldest first. Each entry is this
    /// state right after the change (with no edges of its own). Each tick takes
    /// the oldest entry as the state its systems see, so a press and a release
    /// between two ticks arrive in two ticks, at the pointer of their moment.
    std::vector<PointerState> edges;
    static constexpr std::size_t kMaxEdges = 64;

    // Setters — each bumps revision.
    void setRay(const Ray &r) {
        ray = r;
        picture.reset();
        pictured = nullptr;
        if (std::exchange(layerRaysOfRay, false)) layerRays.clear();
        ++revision;
        ++motion;
    }

    void setLayerRays(std::vector<LayerRay> rays, bool ofRay = false) {
        layerRays = std::move(rays);
        layerRaysOfRay = ofRay;
        ++revision;
        ++motion;
    }

    void setButtonDown(bool down) {
        const bool changed = down != buttonDown;
        buttonDown = down;
        ++revision;
        if (!changed) return;
        // A host that floods presses between ticks loses the oldest pair, so
        // the list stays bounded and presses still alternate with releases.
        if (edges.size() >= kMaxEdges) edges.erase(edges.begin(), edges.begin() + 2);
        std::vector<PointerState> kept = std::move(edges);
        edges.clear();
        PointerState snapshot = *this;
        edges = std::move(kept);
        edges.push_back(std::move(snapshot));
    }

    void setPresent(bool p) {
        present = p;
        ++revision;
    }

    void setScreen(float x, float y) {
        screenX = x;
        screenY = y;
        ++revision;
    }

    void setModifiers(unsigned m) {
        modifiers = m;
        ++revision;
    }
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_POINTER_STATE_HPP
