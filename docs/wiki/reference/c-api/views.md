---
title: "C API: views and visibility"
summary: "Register host views, extract and pick per view, read per-placement visibility masks, and build reverse-Z, off-axis and fitted cameras through the C ABI."
tags: [reference, c-api, sdk, rendering]
updated: 2026-12-21
related:
  - index.md
  - render-feed.md
  - ../subsystems/system-viewdependent.md
  - ../../explanation/decisions/0118-multiview.md
  - ../../explanation/decisions/0123-placement-visibility.md
---

# C API: views and visibility

## Multiple views

`x3d_session_set_view_volumes(session, matrices16, count)` takes up to 16
consecutive column-major world-to-clip matrices of 16 floats each. Clip
coordinates use `-w <= x,y,z <= w`. The call copies the data and replaces the
stored volumes. A VisibilitySensor is visible when its world-space box may
intersect any supplied frustum. Matrices containing NaN or infinity are
ignored. A zero count clears the list and permits `NULL`. If the list has no
usable matrices, the sensor uses its layer's bound-viewpoint frustum. A count
above 16 or a positive count with `NULL` returns `X3D_ERR_ARGUMENT` and keeps
the previous volumes.

The runtime derives a position and up direction from each usable perspective
matrix. For a parallel projection or an explicit eye, use
`x3d_session_set_view_volumes_with_eyes(session, matrices16, eyes, count)`.
Each copied `x3d_view_eye` has world-space `position[3]` and `up[3]` arrays.
A missing array with positive count, a non-finite eye component or a zero up
vector returns `X3D_ERR_ARGUMENT` and preserves the previous list.

`x3d_session_set_view_volumes_ex(session, matrices16, eyes, pixels2, count, depth)`
accepts optional eyes and an optional array of `count` positive width-height
pairs (`int32_t`) for indexed layout and picking. Both arrays are copied.
Choose `X3D_CLIP_GL` or `X3D_CLIP_ZERO_TO_ONE` for signed or unsigned clip Z.
Reversed depth and infinite far work with either convention. Invalid sizes
or depth return `X3D_ERR_ARGUMENT` without changing the list.

Set the volumes before drawing multiple views. Requesting a second indexed
view with an empty list warns once per session on stderr because VisibilitySensor
falls back to the symmetric Viewpoint frustum. The runtime cannot detect a host
drawing one unindexed feed several times. Pivot pans and scene framing use the
[combined view extents](../subsystems/system-navigation.md#gestures-viewall-and-reset).

Pass a zero-based index to `x3d_session_snapshot_view(session, i, &delta)`,
`x3d_session_delta_view(session, i, &delta)` or
`x3d_session_pick_view(session, i, ray, hits, capacity, &count)`.
An ignored matrix leaves a gap at its original index. A missing index or
unavailable eye returns `X3D_ERR_ARGUMENT` and leaves the feed intact.
Each indexed draw and pick uses that eye for LOD and Billboard on the
navigation layer. The host projects the draw with its matrix. Unindexed
draws, picks and LOD events use the tracked viewer. VisibilitySensor
tests the union of frusta. See
[multiple views](../subsystems/system-viewdependent.md#multiple-views).

`x3d_session_pick_pixel(session, i, x, y, hits, capacity, &count)` uses
finite pixel coordinates measured from the lower left of view `i`. Its centre
is `(width / 2, height / 2)`. Without a per-view size the session surface
supplies the dimensions. Hit distance starts at the host near plane and
hits beyond a finite far plane are excluded. If an explicit eye has no
usable inverse projection, the bound camera supplies the ray. The call
uses the [usual hit buffer](sessions.md#selecting-placements) and leaves pointer state
unchanged. An explicit world ray remains unbounded.

There is one live feed. Read items before extracting the next view. A
change of view in a delta, including a return to the unindexed viewer,
removes the previous live set and adds the new one. An indexed pick leaves
the feed intact. Its item IDs refer to the last extraction.

## Placement visibility

`x3d_session_visible_items(session, matrices16, views, flags, width, height,
masks, capacity, count)` reads the last extraction. Pass 1 to 16 consecutive
column-major world-to-clip matrices. Flags zero selects depth 0 through w
for forward and reverse Z. `X3D_VISIBILITY_GL_DEPTH` selects −w through w
for matrices supplied to `x3d_session_set_view_volumes`. The calls are independent.
Pass viewport dimensions in pixels, or zero for unknown dimensions.

The required count includes dormant slots and can exceed the live count from
`x3d_session_item_count`. Pass null and zero capacity to
measure it. Short capacity returns `X3D_OK` with the required count and
leaves the buffer untouched. Otherwise bit i of `uint16_t masks[id]` is set
when view i may see that placement. Dormant slots are zero. Invalid pointers,
flags or view counts return `X3D_ERR_ARGUMENT`.

`x3d_reverse_projection` takes a camera and positive aspect. Perspective uses
an infinite far plane when `far_limited` is zero. Orthographic projection
preserves the extent centre and requires `far_plane > near_plane`.

`x3d_session_bounds` returns the union of the last extraction's world
placement boxes (`sceneWorldBounds`); a particle system counts its GEOMETRY
template, not its live particles. `x3d_session_visible_bounds` returns the
box of the geometry the last tick left visible (`visibleSceneBounds`): it
follows Switch, LOD and `visible`, ignores the camera, walks the scene on each
call and needs no extraction. Both set `empty` when nothing is there. `x3d_fit_camera` builds a perspective
camera that frames an `x3d_bounds` from a direction (`fitCamera`), for hosts
with no bound Viewpoint; `x3d_fit_clip_planes` sets a camera's near and far
planes around a box (`fitClipPlanes`). Bounds that are not finite or have
`min` above `max` are `X3D_ERR_ARGUMENT`.

`x3d_off_axis_projection` takes four world-space triples
(eye, lower left, lower right, upper left), near and far distances,
`far_limited` and `reverse_z`. It writes separate projection and view
matrices for a rectangular wall facing the eye. Both helpers use depth 0
through w. See [ADR-0123](../../explanation/decisions/0123-placement-visibility.md).

## Related

- [C API](index.md) and [Render feed](render-feed.md)
- [View-dependent behavior](../subsystems/system-viewdependent.md)
- [ADR-0118: Multiple views](../../explanation/decisions/0118-multiview.md) and [ADR-0123: Placement visibility](../../explanation/decisions/0123-placement-visibility.md)
