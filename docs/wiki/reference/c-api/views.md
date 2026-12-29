---
title: "C API: views and visibility"
summary: "Register host views, extract and pick per view, read per-placement visibility masks, and build reverse-Z, off-axis and fitted cameras through the C ABI."
tags: [reference, c-api, sdk, rendering]
updated: 2026-12-29
related:
  - index.md
  - render-feed.md
  - ../subsystems/system-viewdependent.md
  - ../../explanation/decisions/0118-multiview.md
  - ../../explanation/decisions/0123-placement-visibility.md
---

# C API: views and visibility

## Multiple views

`x3d_session_set_views(session, views, count)` registers up to 16 views, one
for each eye, wall or viewport the host draws. The call copies them and
replaces the stored list. Count zero clears it and permits `NULL`.

| `x3d_view` member | Meaning |
|---|---|
| `struct_size` | `sizeof(x3d_view)`, equal across the array, which the library steps by that size |
| `world_to_clip` | Column-major matrix. Reversed depth and an infinite far plane work with either depth range |
| `clip_depth` | `X3D_CLIP_GL` (depth -w to w) or `X3D_CLIP_ZERO_TO_ONE` (0 to w) |
| `has_eye`, `eye` | The viewer's world `position` and `up`. Without one, the runtime derives them from a perspective matrix. A parallel projection has no centre, so give its eye |
| `width`, `height` | The view's size in pixels for its layouts, pixel picks and visibility; 0 x 0 when unknown |

| Input | Result |
|---|---|
| More than 16 views, `NULL` with a positive count, an unknown `clip_depth`, a non-finite eye component, a zero `up`, or a size with one zero side | `X3D_ERR_ARGUMENT`; the previous list stays |
| A matrix containing NaN or infinity | The view is ignored and keeps its index |

A VisibilitySensor is visible when its world-space box may intersect any
registered frustum. With no usable view, it uses its layer's bound-viewpoint
frustum. Pivot pans and scene framing use the
[combined view extents](../subsystems/system-navigation.md#gestures-viewall-and-reset).

`x3d_session_snapshot`, `x3d_session_delta` and `x3d_session_pick` take the
zero-based index of a registered view, or `X3D_VIEW_NONE` for the tracked
viewer. With an index, LOD and Billboard on the navigation layer follow that
view's eye. The host projects the draw with its own matrix. LOD events always
follow the tracked viewer. An index that names no usable view, or a view without
an eye, returns `X3D_ERR_ARGUMENT` and leaves the feed intact. See
[multiple views](../subsystems/system-viewdependent.md#multiple-views).

Register the views before drawing several of them. The runtime cannot detect a
host that draws one `X3D_VIEW_NONE` feed several times with its own cameras.

A pixel pick (`X3D_PICK_PIXEL`) uses finite coordinates measured from the
lower left of the view. The centre is `(width / 2, height / 2)`. For a view
without a size the session surface supplies the dimensions. Hit distance
starts at the host near plane and hits beyond a finite far plane are excluded.
If an explicit eye has no usable inverse projection, the bound camera supplies
the ray. A ray pick remains unbounded. Results use the
[usual hit buffer](sessions.md#selecting-placements).

There is one live feed. Read items before extracting the next view. A
change of view in a delta, including a return to `X3D_VIEW_NONE`,
removes the previous live set and adds the new one. A pick leaves
the feed intact. Its item IDs refer to the last extraction.

## Placement visibility

`x3d_session_visible_items(session, views, view_count, masks, capacity, &count)`
tests the last extraction against 1 to 16 `x3d_view` records. They need not be
the registered ones, and their eyes are unused. A view without a size keeps
every point, line and splat placement, whose extent depends on pixels.

The required count includes dormant slots and can exceed the live count from
`x3d_session_item_count`. Pass null and zero capacity to
measure it. Short capacity returns `X3D_OK` with the required count and
leaves the buffer untouched. Otherwise bit i of `uint16_t masks[id]` is set
when view i may see that placement. Dormant slots are zero. Invalid pointers,
views or view counts return `X3D_ERR_ARGUMENT`.

`x3d_reverse_projection` takes a camera with its size and a positive aspect. Perspective uses
an infinite far plane when `far_limited` is zero. Orthographic projection
preserves the extent centre and requires `far_plane > near_plane`.

| Call | Returns |
|---|---|
| `x3d_session_bounds` | The union of the last extraction's world placement boxes (`sceneWorldBounds`). A particle system counts its GEOMETRY template, not its live particles |
| `x3d_session_visible_bounds` | The box of the geometry the last tick left visible (`visibleSceneBounds`). It follows Switch, LOD and `visible`, ignores the camera, walks the scene on each call and needs no extraction |
| `x3d_fit_camera` | A perspective camera that frames an `x3d_bounds` from a direction (`fitCamera`), for hosts with no bound Viewpoint |
| `x3d_fit_clip_planes` | A camera's near and far planes set around a box (`fitClipPlanes`) |

The first two set `empty` when nothing is there. Bounds that are not finite or have `min` above `max`
are `X3D_ERR_ARGUMENT`.

`x3d_off_axis_projection` takes four world-space triples
(eye, lower left, lower right, upper left), near and far distances,
`far_limited` and `reverse_z`. It writes separate projection and view
matrices for a rectangular wall facing the eye. Both helpers use depth 0
through w. See [ADR-0123](../../explanation/decisions/0123-placement-visibility.md).

## Related

- [C API](index.md) and [Render feed](render-feed.md)
- [View-dependent behavior](../subsystems/system-viewdependent.md)
- [ADR-0118: Multiple views](../../explanation/decisions/0118-multiview.md) and [ADR-0123: Placement visibility](../../explanation/decisions/0123-placement-visibility.md)
