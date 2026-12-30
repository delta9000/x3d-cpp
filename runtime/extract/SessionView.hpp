// SessionView.hpp — see and press a scene without a window: the camera for a
// named Viewpoint, a given eye or a framed node, and the pointer bearing that
// presses a picture position or a node. A picture and a press of the same view and
// size share their cameras and viewports. The press follows the runtime's picking,
// which takes back faces, clipped geometry and the content of a Viewport node as if
// nothing were cut away.
#ifndef X3D_RUNTIME_EXTRACT_SESSION_VIEW_HPP
#define X3D_RUNTIME_EXTRACT_SESSION_VIEW_HPP

#include "PickSystem.hpp"
#include "PointerState.hpp"
#include "RenderItemView.hpp"
#include "X3DSceneBridge.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime {

class RuntimeSession;

/// Where to look from. At most one member is set; none is the current view.
struct ViewRequest {
  struct Eye {
    SFVec3f from, to; ///< world coordinates
  };
  const X3DNode *viewpoint = nullptr; ///< the view this Viewpoint gives, without binding it
  const X3DNode *frame = nullptr;     ///< back away until this node fills the view
  std::optional<Eye> eye{};
  bool whole = false; ///< frame everything the layer shows, from the front, a little to the right and above
};

/// The camera of the navigation layer. The other layers keep their own.
struct SessionView {
  extract::CameraDesc camera;
  const X3DNode *viewpoint = nullptr; ///< the Viewpoint whose view this is, or null
};

/// The view that `request` asks for, as of the last tick. Throws
/// std::invalid_argument when it names a node outside the navigation layer's
/// Viewpoints, frames what the navigation layer does not show, or looks from its own target.
SessionView sessionView(RuntimeSession &session, const ViewRequest &request = {});

/// The Viewpoint of the navigation layer that `name` stands for: its DEF name,
/// its description, or its number in X3DExecutionContext::viewpoints() counted
/// from 1. Throws std::invalid_argument, naming the ones there are.
const X3DNode *findViewpoint(RuntimeSession &session, std::string_view name);

/// The pointer at a position of a picture. `x` runs from 0 at the left edge to
/// 1 at the right, `y` from 0 at the top to 1 at the bottom.
struct PointerBearing {
  float x = 0, y = 0;
  bool present = false; ///< over the viewport of at least one layer
  Ray ray{};            ///< in the navigation layer
  std::vector<PointerState::LayerRay> rays;
  float screenX = 0, screenY = 0; ///< for X3DExecutionContext::setPointerScreen
};

PointerBearing pointerAt(RuntimeSession &session, const SessionView &view, float x, float y,
                         int width, int height);
/// Puts the pointer there. A press follows with setPointerButton.
void setPointer(X3DExecutionContext &ctx, const PointerBearing &bearing);
void setPointer(PointerState &state, const PointerBearing &bearing);

/// What a press would meet, and why one cannot reach the node asked for.
struct PointerAim {
  enum class Problem {
    None,
    Disabled,    ///< the sensor's `enabled` is FALSE
    NotShown,    ///< no visible geometry belongs to the node
    NotPickable, ///< it stands in a Layer whose `pickable` is FALSE
    OutOfView,   ///< its geometry is behind the camera or beyond the edges
    Covered,     ///< `blocker` is in front of it wherever it was tried
    OtherSensor, ///< `blocker`, a sensor or Anchor nearer the geometry, takes the press
    Missed,      ///< in view, and no position tried presses it; `blocker`, if set, was in the way of some
  };
  Problem problem = Problem::None;
  PointerBearing bearing;
  PickResult pick;            ///< the surface under the pointer, when there is one
  InteractionTargets targets; ///< the sensors that take the press; an Anchor only if it would activate
  const X3DNode *blocker = nullptr;
};

/// What a press at a picture position meets.
PointerAim aimAtPoint(RuntimeSession &session, const SessionView &view, float x, float y,
                      int width, int height);

/// Looks for a position where a press reaches `node`: for a TouchSensor or a
/// drag sensor, geometry it senses; for an Anchor, its content; for anything
/// else, geometry at or below the node. Changes nothing in the session.
PointerAim aimAtNode(RuntimeSession &session, const SessionView &view, const X3DNode *node,
                     int width, int height);

/// The sentence for `aim.problem`, with nodes named by `nameOf`. Empty for None.
std::string describeProblem(const PointerAim &aim, const std::string &target,
                            const std::function<std::string(const X3DNode *)> &nameOf);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EXTRACT_SESSION_VIEW_HPP
