---
title: "C API: render feed"
summary: "Read the meshes, materials, textures, lights, layers, shaders and Text glyphs that a renderer draws, through the C ABI."
tags: [reference, c-api, sdk, rendering]
updated: 2026-12-29
related:
  - index.md
  - views.md
  - ../subsystems/extract.md
  - ../subsystems/extract-deltas.md
  - ../subsystems/shaders.md
  - ../subsystems/system-font-metrics.md
---

# C API: render feed

## Render feed

`x3d_camera_data.far_limited`, from `x3d_session_camera`,
`x3d_session_layer_camera` and `x3d_session_rendered_texture_camera`, says
whether `far_plane` clips. Use the camera's own `near_plane` and check
`far_limited` before using `far_plane` as a clipping distance. A value of 1
means a positive Viewpoint `farDistance` or, in its absence, a positive
NavigationInfo `visibilityLimit`. Zero means unlimited even though `far_plane`
contains a finite hint. The [reference cameras](../../explanation/decisions/0119-reverse-z.md)
use an infinite perspective projection in this case.

| Function | Behavior |
|---|---|
| `x3d_session_snapshot` | Starts a fresh baseline for a [registered view](views.md#multiple-views) or the tracked viewer (`X3D_VIEW_NONE`) and returns all live placement IDs in `added`. |
| `x3d_session_delta` | Returns changes from the latest tick, for a view as above. The first call returns a baseline. Repeating the call with no changes returns an empty delta. A different view than the last replaces the live set. |
| `x3d_delta_view`, `x3d_delta_free` | Borrow the arrays and flags, or release the delta. |
| `x3d_session_write_glb` | Binary glTF 2.0 of the last extraction's live placements with their lights, cameras, background, fog and TimeSensor-driven animations (`writeGlb`). `x3d_glb_options` (NULL keeps the defaults) carries an `image_handler` asked for each texture url resolved against its base with `X3D_RESOURCE_KIND_TEXTURE` (PNG and JPEG are embedded, anything else stays a url reference), `cancel` and `timeout_seconds` (`X3D_ERR_CANCELLED`), `max_bytes` (`X3D_ERR_LIMIT`) and `generator`. Session calls from the `image_handler` return `X3D_ERR_BUSY`. Before the first extraction the file is valid and has no meshes. |
| `x3d_session_item_count` | Counts live placements in the last extraction. Before extraction, the count is zero. |
| `x3d_session_item_order` | Writes the live placement IDs in [scene order](../subsystems/extract-deltas.md#placement-identity) into a caller buffer and reports the total. Draw in this order: of coplanar surfaces the first one drawn shows, and blended surfaces at one distance are blended in it. Read it again after a delta with added IDs. Minor 7. |
| `x3d_session_item_path` | The nodes from a root to the Shape that the placement comes from ([steps](sessions.md#selecting-placements), minor 33). |
| `x3d_session_item_transform` | Copies a placement's column-major world matrix to 16 caller-supplied floats. |
| `x3d_session_item_mesh` | Acquires the placement's immutable local-space mesh, unpacking [external geometry](#external-geometry). |
| `x3d_session_item_normal_frames` | Borrows [normal map frames](#normal-map-frames) in triangle order (minor 32). |
| `x3d_session_item_normal_frame_key` | Identifies shared [normal map frames](#normal-map-frames) independently of storage (minor 32). |
| `x3d_session_item_normal_frame_range` | Writes a requested range of [normal map frames](#normal-map-frames) to caller storage (minor 32). |
| `x3d_session_item_deformed_mesh` | Acquires the placement's mesh after HAnim skin deformation; the base mesh for an unskinned placement. |
| `x3d_session_item_skin` | GPU skinning input fixed by a skin placement's mesh and binding: each vertex's binding source (`X3D_SKIN_KEEP` keeps the mesh value), the corner normals to skin, bind positions and the CSR (joint, weight) influences. `X3D_ERR_ARGUMENT` for a placement without a skin. The header states the formula that reproduces `x3d_session_item_deformed_mesh`. |
| `x3d_skin_view`, `x3d_skin_free` | Borrow the skin arrays, or release them. |
| `x3d_session_item_skin_pose` | The current pose, evaluated at the call: the palette (one matrix per joint, then an identity if weights that add to less than 1 leave part of a vertex at rest), its inverse transpose for normals, humanoid and joint displacer offsets per source (NULL without displacers) and the deformed source positions for bounds and shadow fits. |
| `x3d_skin_pose_view`, `x3d_skin_pose_free` | Borrow the pose arrays, or release them. |
| `x3d_mesh_view`, `x3d_mesh_free` | Borrow mesh arrays and topology, or release the mesh. |
| `x3d_mesh_texcoord_set_at` | Borrows texture coordinate set *n* (2 floats per vertex). |
| `x3d_mesh_texcoord_set3_at` | Borrows set *n*'s authored TextureCoordinate3D/4D (s, t, r), 3 floats per vertex (a 4D coordinate divided by q); `X3D_ERR_NOT_FOUND` without one. Set 0 is the primary stream, also when `texcoord_set_count` is 0. |
| `x3d_mesh_texcoord_weights_at` | Borrows the q that set *n*'s 2D and 3D coordinates are divided by, 1 float per vertex, for a TextureCoordinate4D whose q varies within a face (minor 30). Interpolate coordinate × q and q with perspective, then divide. `X3D_ERR_NOT_FOUND` for every other set, which needs no such step. |
| `x3d_session_item_material` | Copies the placement's material, its textures and its back material. |
| `x3d_material_view`, `x3d_material_texture_at`, `x3d_material_texture_stage_at`, `x3d_material_back`, `x3d_material_acoustic`, `x3d_material_free` | Borrow material parameters, a texture, a texture's stage, the back material, or the AcousticProperties, or release the copy. |
| `x3d_session_item_shader` | Copies the placement's §31 shader program, or `X3D_ERR_NOT_FOUND` when it draws with its material. |
| `x3d_shader_view`, `x3d_shader_stage_at`, `x3d_shader_field_at`, `x3d_shader_field_texture_at`, `x3d_shader_field_texture_stage_at`, `x3d_shader_free` | Borrow the program's language and counts, a stage's type and source, an author field's uniform value, a node field's texture or its stage, or release the copy. |
| `x3d_shader_translate`, `x3d_shader_stage_translate`, `x3d_shader_translation_view`, `x3d_shader_translation_attribute_at`, `x3d_shader_translation_sampler_at`, `x3d_shader_translation_texture`, `x3d_shader_translation_texture_stage`, `x3d_shader_translation_free` | Rewrite a program or one stage for a host without OpenGL's GLSL, borrow the result, or release it ([translated programs](#translated-programs), minor 9). |
| `x3d_session_shader_uniforms` | Writes a translated program's uniform buffer for one placement and view (minor 9). `X3D_ERR_ARGUMENT` when `capacity` is below its `uniform_bytes`. |
| `x3d_session_revalidate_shaders` | Checks every shader again on the next tick (minor 9). |
| `x3d_session_camera` | Copies the navigation layer's camera: view matrix, field of view, clip planes, and OrthoViewpoint extents. |
| `x3d_session_lights`, `x3d_lights_count`, `x3d_lights_at`, `x3d_lights_free` | Copy the extracted lights in world space, read one, or release the copy. `world_to_falloff` maps a world offset from a point or spot light into the frame its attenuation, radius and cone are measured in (column-major, no translation; identity for directional lights). |
| `x3d_session_item_lights` | Writes the indices of the lights that reach a placement into a caller buffer and reports the total, so a call with capacity 0 sizes the buffer. |
| `x3d_session_environment`, `x3d_environment_view`, `x3d_environment_face`, `x3d_environment_free` | Copy the bound Background (colours, angles, transparency, orientation and panorama faces), Fog, and NavigationInfo headlight, or release the copy. The arrays and faces belong to the environment handle: upload or copy them before `x3d_environment_free`. `background_orientation` turns background directions to world directions. |
| `x3d_session_item_info` | A placement's kind (mesh, particles, volume, splats), role (visual or collision proxy), layer ordinal, viewport, `castShadow`, far-cull hint, LocalFog index and up to six world clip planes, plus the members [below](#placement-facts). |
| `x3d_session_local_fog_count`, `x3d_session_local_fog_at` | The enabled LocalFogs that `x3d_item_info.local_fog` indexes: colour, type and world visibility range. |
| `x3d_session_layer_count`, `x3d_session_layer_at`, `x3d_session_layer_camera`, `x3d_session_layer_environment` | The layers to draw in LayerSet order: ordinal, viewport, pickable, active and headlight, each layer's camera, and its own Background, Fog and headlight. |
| `x3d_session_set_surface` | The drawing surface in pixels and the pixels in one point, which §36 Layout PIXEL units, ScreenGroup and ScreenFontStyle are measured against (default 800 x 600, 96/72). The next tick re-publishes the placements it moves. Sizes of 0 or above 65536 and negative or non-finite densities return `X3D_ERR_ARGUMENT`. |
| `x3d_session_projectors`, `x3d_projectors_count`, `x3d_projectors_at`, `x3d_projectors_texture`, `x3d_projectors_for_item`, `x3d_projectors_free` | TextureProjector and TextureProjectorParallel in world space with their view and projection matrices and texture, and the ones that reach a placement. |
| `x3d_session_environment_lights`, `x3d_environment_lights_count`, `x3d_environment_lights_at`, `x3d_environment_lights_texture`, `x3d_environment_lights_for_item`, `x3d_environment_lights_free` | EnvironmentLights: colour, intensities, 27 diffuse coefficients of irradiance (divide by π for the light a white surface reflects), origin, environment-to-world rotation, layer ordinal, render target, diffuse and specular textures, and the lights that reach a placement. |
| `x3d_session_projected_light_revisions` | Counters for the two lists above: one advances on any change, its `bindings` counter only when the number of lights, a texture, a scope, a layer or the presence of diffuse coefficients changes. Asking does not copy the images. |
| `x3d_environment_lights_texture_stage_at` | Read a ComposedCubeMapTexture face as `x3d_texture_data` from the light snapshot. As in `x3d_environment_lights_texture`, `which` selects diffuseTexture (`X3D_ENVIRONMENT_DIFFUSE`) or specularTexture (`X3D_ENVIRONMENT_SPECULAR`). Stages 0–5 are front, back, left, right, top and bottom. |
| `x3d_session_rendered_texture_count`, `x3d_session_rendered_texture_at`, `x3d_session_rendered_texture_camera`, `x3d_session_rendered_texture_environment` | RenderedTextures: target key, size, colour depth, depth map, whether to draw this frame, output urls and frame number, and the texture scene's camera, Background, Fog and headlight. |
| `x3d_session_generated_cube_maps`, `x3d_generated_cube_maps_count`, `x3d_generated_cube_maps_at`, `x3d_generated_cube_maps_users`, `x3d_generated_cube_maps_free` | GeneratedCubeMapTextures: target key, face size, `update` (`X3D_CUBE_MAP_*`), whether to draw this frame, the world origin to draw from and the placements to leave out. Draw the six faces along the world axes ([ADR-0108](../../explanation/decisions/0108-world-fixed-cube-maps.md)). |
| `x3d_session_bbox_display_count`, `x3d_session_bbox_display_at` | §10.3.1 `bboxDisplay` data for selected placements, including hidden content. Each entry carries the node, local box centre and size, local-to-world matrix, authored-size flag, layer and render target. Transform the eight corners and take their world-space minima and maxima to draw a world-aligned outline. |
| `x3d_session_pdu_visual_count`, `x3d_session_pdu_visual_at` | §28.4.4-6 radio PDU placements whose `whichGeometry` is not −1: node, world matrix, `whichGeometry` and bounding box. |
| `x3d_session_item_particles`, `x3d_particles_view`, `x3d_particles_free` | A particle placement's live particles: position, velocity, size, age, lifetime, and ramp colour and texture coordinates. |
| `x3d_session_item_particle_mesh` | The particles expanded to a mesh, with sprites facing the given camera axes. |
| `x3d_session_item_volume`, `x3d_volume_view`, `x3d_volume_texture_at`, `x3d_volume_style_at`, `x3d_volume_free` | A volume placement's data node, textures and render styles; nested Composed and Blended styles follow in the same table. |
| `x3d_session_item_splats`, `x3d_splats_view`, `x3d_splats_free` | A GaussianSplats placement's scales, rotations, opacities and spherical-harmonic coefficients, parallel to the mesh positions. `x3d_splat_data.linear_color` distinguishes linear RGB from sRGB, and `positions` repeats the centres (minor 4). |
| `x3d_splats_cut` | Merged splats to draw in place of a list of splat handles in one view, within a pixel threshold and a budget ([level of detail](../subsystems/extract-splats.md#level-of-detail)). The first cut of a payload builds its hierarchy, which the session then shares. It takes no session, so a render thread may call it during a tick. Minor 4. |
| `x3d_splats_parents`, `x3d_splats_lod_rows` | For a host that takes the cut on the GPU: the merged splats of a payload by node index, with `extents`, `reaches` and the order of the authored `leaves`, and the 24 floats per placement and view that the cut multiplies with their centres ([ADR-0121](../../explanation/decisions/0121-splat-lod.md#cut)). `examples/web/shaders/splats/cut.slang` is such a cut. Minor 5. |

Read a delta after each tick. Apply removals first because an ID can occur in
both `removed` and `added`. IDs may have gaps and can be reused on rebuild.
Use the live IDs from the snapshot and deltas for item lookup. After a
[scoped Inline batch](../subsystems/extract-deltas.md#scoped-structural-deltas),
keep the IDs and mesh identities of unaffected placements.

| Data | Read from |
|---|---|
| Items and their meshes, materials and other `x3d_session_item_*` data, `x3d_session_lights`, LocalFogs, bounds | The last extraction |
| Cameras, environments, layers, projectors, EnvironmentLights | The scene at the call, which is ahead of the items between a tick and the next extraction |

### Normal map frames

For a live placement, `x3d_session_item_normal_frames` returns an optional
borrowed stream and its triangle count. Copy it before changing or destroying
the session. Refresh it on geometry or material edits. Each group of four
floats holds `(a, b, orientation, 0)` for one indexed triangle in original
draw order. Use the current posed positions to form the tangent direction
`a * (P1 - P0) + b * (P2 - P0)`. Orthogonalize against the shading normal.
The orientation is the sign of the affine UV determinant before rounding
the transformed samples. Zero means the chart has no usable frame for
this triangle. Keep its geometric shading normal.

A zero triangle count means there is no eligible mapping. Keep the existing
coordinate path in that case. A **positive count with a null pointer** means
the coefficients are available on demand. Call
`x3d_session_item_normal_frame_range(session, id, first, count, out)` for
successive slices before mutating the session. Give it space for four floats
per triangle. The call writes exactly the requested number of triangles and
returns `X3D_ERR_ARGUMENT` on an invalid range or missing nonempty output.
Range reads also work on a cached stream.

Call `x3d_session_item_normal_frame_key(session, id, &key)` to compare
streams. Equal nonzero 64-bit keys identify identical coefficients within
one loaded library. Preserve all 64 bits. Zero indicates no stream. The
key follows the immutable source mesh and effective mapping, including
when a stream becomes resident. Poses reuse it. Refresh after material
or geometry changes and discard it on library reload. A borrowed address
can be reused and is unsuitable as a cache key.

The experimental cache retains up to 64 MiB of unique coefficient data per extractor. This excludes metadata,
host copies and GPU buffers. Shared placements can reuse a stream.
This accessor leaves authored tangents and packed mesh layouts unchanged.

Use the stream only for the texture coordinate set actually sampled. For
example, the WebGPU hosts upload sets 0 through 3. For a higher normal map
index their shared shader clamps sampling to set 3 and derives the frame
from that set's derivatives. The supplied stream still describes the
requested mapping and cannot be used for this fallback. The OpenGL example
uses the same rule for its eight sets.

The WebGPU examples stage uncached range uploads before applying a delta.
Keep the previous bindings alive until the reads succeed. On error, release
staged allocations. The browser requests a fresh snapshot on retry.
Oversized browser vertex bindings use triangle-aligned windows. Sparse
indices spanning those windows require extra storage to gather corners.
The browser still requires each complete input buffer to fit the device
buffer size limit.

### Placement facts

| `x3d_item_info` member | Meaning |
|---|---|
| `clip` | The LayoutLayer clip rectangle (§36.4.3) as left, right, bottom, top surface fractions, `0 1 0 1` outside a LayoutLayer with a Layout. A scissor: project into `viewport` and draw where both overlap. |
| `render_target` | 0 for a main-scene placement, or the `target` of the RenderedTexture whose scene holds it. |
| `mesh_source`, `mesh_version` | Placements with equal pairs carry the same mesh, so a host uploads one buffer for every USE. |
| `bounds` | The mesh's box in the item's local frame, without copying the mesh. A skinned placement gives its undeformed mesh's box, a particle system the particles of the last tick. |

### Changes, meshes and textures

A delta's change flags:

| Signal | When it is set |
|---|---|
| `updated_material`, `updated_skin_pose` | The listed placements have material or skin changes. Read them again with `x3d_session_item_material`, and `x3d_session_item_skin_pose` or `x3d_session_item_deformed_mesh`. |
| `truncated` | The walk stopped at the graph-walk or mesh-vertex budget, so the delta describes part of the scene ([ADR-0099](../../explanation/decisions/0099-parse-budgets-and-cancellation.md)). It still applies. |
| `replacement` | 0, or the `X3D_REPLACEMENT_*` [reason](../subsystems/extract-deltas.md#replacement-reasons) this delta removed and re-added every placement. |
| `background_changed`, `camera_changed`, `fog_changed` | A snapshot, or a change to the active layer's Background, camera or Fog. `fog_changed` also covers the LocalFog list. Read `x3d_session_layer_environment` and `x3d_session_layer_camera` of the other layers after each delta: no flag reports them. |
| `lights_changed` | A snapshot, or a changed light list. Read `x3d_session_lights` again, and `x3d_session_item_lights` of every live item: a light that comes or goes shifts the indices of the others. TextureProjector and EnvironmentLight nodes are not in it, so ask `x3d_session_projected_light_revisions` after each delta. |

| Mesh array | Contents |
|---|---|
| `positions`, `normals` | 3 floats per vertex. `normals` is NULL when the geometry has none. |
| `indices`, `topology`, `ccw`, `solid` | Triangle, line or point indices and the face rules. A line segment that starts at the last index of the one before it [continues its polyline](../subsystems/extract-topology.md#lines) and its line pattern. |
| `texcoords`, `texcoord_set_count` | Set 0, 2 floats per vertex, or NULL. A texture's `texcoord_set` names the set it samples: below `texcoord_set_count`, with a MultiTexture stage past the last set using the last one, or 0 when the mesh has none. |
| `colors`, `color_alpha` | RGBA per vertex, or NULL. Per-vertex colour replaces the material's diffuse or base colour. Its alpha replaces `1 - transparency` only when `color_alpha` is 1 (a ColorRGBA node, particles, splats); a Color node's fourth float is a filler 1. |
| `tangents` | X3D 4.1 `Tangent`: xyz and the bitangent sign per vertex, or NULL. |
| `glyph_mesh` | 1 for Text glyph quads. With a `glyph_handler` (see [Text glyphs](#text-glyphs)) their texture coordinates locate glyphs in the host atlas `glyph_atlas` names; without one they follow the SDK's monospace metrics (0.6 em advance) and carry zero texture coordinates. |
| `has_glyph_atlas`, `glyph_atlas`, `glyph_atlas_revision` | Set for a glyph mesh whose textured glyphs all come from one host atlas: the atlas and the revision the texture coordinates were built against. |
| `vertex_attribute_count` | §31.4.2 FloatVertexAttribute, Matrix3VertexAttribute and Matrix4VertexAttribute streams. `x3d_mesh_vertex_attribute_at` gives each one's `name`, `components` (1–4, 9 or 16) and `values` vertex by vertex, matrices column-major. |
| `fog_depths` | §24.4.3 FogCoordinate: one depth per vertex in [0, 1] that replaces the viewer-distance fog depth, or NULL. |

| Texture source | What the descriptor carries |
|---|---|
| `X3D_TEXTURE_SOURCE_URL`, `X3D_TEXTURE_SOURCE_MOVIE` | `urls` resolved against `base_url`, a directory that often has no slash at its end; add one before joining it as a URL. `rgba`, `width`, `height`, `depth` and `components` are set once the session's [texture decoder](#texture-decoding) decoded an image url; a MovieTexture's pictures come from its [movie](#movies), which `movie` names (minor 11). |
| `X3D_TEXTURE_SOURCE_PIXELS` | PixelTexture pixels as RGBA8 rows from the bottom. |
| `X3D_TEXTURE_SOURCE_MULTI` | A MultiTexture outside a material (a Background face, a projector): one stage per MultiTexture stage. A material's MultiTexture arrives as one texture per stage, each with its own source and `texcoord_set`. Each stage carries its `multi_mode`, `multi_source` and `multi_function` and the MultiTexture's `multi_color` and `multi_alpha`; a texture that is not a MultiTexture stage has `""` strings, white and 1. |
| `X3D_TEXTURE_SOURCE_CUBE` | ComposedCubeMapTexture faces as stages 0–5 and ImageCubeMapTexture as `urls`. For a material, sample along the world axes with the generator's direction, else `x3d_mesh_texcoord_set3_at`, else the world reflection vector, then `texture3d_matrix` ([ADR-0108](../../explanation/decisions/0108-world-fixed-cube-maps.md)). For an EnvironmentLight, transform world directions by the inverse of `environment_to_world`. |
| `X3D_TEXTURE_SOURCE_GENERATED_CUBE`, `X3D_TEXTURE_SOURCE_RENDERED` | The face or image size and a `target` key. The host draws the image (`x3d_session_generated_cube_maps`, `x3d_session_rendered_texture_at`); a generated cube is sampled as `X3D_TEXTURE_SOURCE_CUBE`. Placements inside a RenderedTexture's scene report that key as `x3d_item_info.render_target`. |
| `X3D_TEXTURE_SOURCE_3D` | PixelTexture3D voxels as RGBA8 with `depth` slices, ComposedTexture3D slices as stages (plus the composed volume in `rgba` once every slice is decoded, the only form a volume texture offers), or ImageTexture3D `urls`. |

Use `x3d_mesh_texcoord_set3_at` to read the authored 3D coordinates for the
selected stream. If that stream has no authored 3D coordinates,
`x3d_material_data.volume_box_default` distinguishes the geometry-box default
from `(s, t, 0)` on the selected 2D stream. Apply `texture3d_matrix` to
the resulting coordinates.

Draw each entry of the layer list with the items whose `x3d_item_info.layer`
equals its ordinal, inside the item's `viewport`, clearing depth between
layers. Items whose `x3d_item_info.render_target` is non-zero belong to a
RenderedTexture and are drawn only into it. Collision proxies appear only when
the session was created with `emit_collision_proxies`.

An EnvironmentLight's `x3d_environment_light_data.layer` matches
`x3d_layer_data.ordinal` and is 0 outside a LayerSet. Its `target` is 0 for
the main scene or matches `x3d_rendered_texture_data.target` for the
RenderedTexture whose scene holds the light. These fields identify the pass
for a generated cube map used by the light.

For a light's composed cube, `stage_count` is six even when a face is
absent. An absent face has no URLs or pixels. A stage outside `stage_count`
returns `X3D_ERR_NOT_FOUND`. Face views remain valid until
`x3d_environment_lights_free`.

`x3d_texture_data` also carries:

- the sampler: boundary modes, border colour, filters, mipmaps, anisotropy, and the border
  width, priority and compression hints;
- a TextureCoordinateGenerator mode with its parameters, and `generated_transform`, a
  column-major 3×3 matrix on `(s, t, 1)` for generated coordinates and point-sprite footprint
  coordinates;
- the 3D texture transform;
- `components`, the source image's channel count, which §41 volume normals and transfer
  functions depend on;
- `refresh_generation`, the source node's
  [autoRefresh](../subsystems/system-asset-io.md#autorefresh) count.

`x3d_material_data` carries LineProperties, PointProperties and FillProperties, and:

| Member | Meaning |
|---|---|
| `back_material_constraint_met` | The back material has the front's model and texture slots (§12.2.3) |
| `point_sprite` | 1 for a PointSet with both PointProperties and `Appearance.texture`, otherwise 0 |
| `alpha_mode` | `X3D_ALPHA_OPAQUE`, `X3D_ALPHA_MASK`, `X3D_ALPHA_BLEND` or `X3D_ALPHA_AUTO`. `AUTO` is the X3D default and lets the host choose. X3D 3 blends when `transparency` is above 0 and draws opaque otherwise |

`x3d_material_acoustic` returns the AcousticProperties coefficients, or
`X3D_ERR_NOT_FOUND` without one.

## Drawing one frame

Take one snapshot, then a delta after each tick, and keep your own record for each item ID:

```c
/* `first` is 1 for the first frame. frame_* are the host's own functions. */
x3d_status draw_frame(x3d_session *session, double seconds, int first)
{
    x3d_delta *delta = NULL;
    x3d_render_changes change;
    x3d_status status = x3d_session_tick(session, seconds);
    if (status) return status;
    status = first ? x3d_session_snapshot(session, X3D_VIEW_NONE, &delta)
                   : x3d_session_delta(session, X3D_VIEW_NONE, &delta);
    if (status) return status;
    status = x3d_delta_view(delta, &change, sizeof change);
    if (status) { x3d_delta_free(delta); return status; }

    size_t i;
    for (i = 0; i < change.removed.count; ++i)            /* before `added`: IDs are reused */
        frame_forget(change.removed.data[i]);
    for (i = 0; i < change.added.count; ++i)              /* mesh, material, matrix, info, lights */
        frame_add(session, change.added.data[i]);
    for (i = 0; i < change.updated_geometry.count; ++i)
        frame_read_mesh(session, change.updated_geometry.data[i]);
    for (i = 0; i < change.updated_skin_pose.count; ++i)
        frame_read_mesh(session, change.updated_skin_pose.data[i]);
    for (i = 0; i < change.updated_material.count; ++i)
        frame_read_material(session, change.updated_material.data[i]);
    for (i = 0; i < change.updated_transform.count; ++i)
        frame_read_matrix(session, change.updated_transform.data[i]);
    if (change.lights_changed) frame_read_lights(session); /* the list, and each item's indices */
    if (change.added.count || change.removed.count)
        frame_read_order(session);                         /* x3d_session_item_order */
    x3d_delta_free(delta);

    frame_draw(session);      /* camera and environment of each layer, then the items in order */
    return X3D_OK;
}
```

Draw the opaque items in the order of `x3d_session_item_order` with depth writes, then the blended
ones from back to front without. A delta that sets `replacement` needs no code of its own: every item
is in `removed` and again in `added`. `lights_changed` speaks only of the items there were: read the
lights of each added item with `x3d_session_item_lights` as you add it.

### Shading an item

The CPU renderer in `examples/cpu_raster` draws by these rules, and its `MaterialShader.hpp` is
the place to look for one that is not here. [Materials](../subsystems/materials.md) has each model
in full.

| Step | Rule |
|---|---|
| Base colour | `diffuse` (Phong), `base_color` (physical) or `emissive` (unlit). Per-vertex `colors` replace it. Then multiply by the texture in slot `X3D_TEXTURE_SLOT_DIFFUSE`, `X3D_TEXTURE_SLOT_BASE_COLOR` or, for unlit, `X3D_TEXTURE_SLOT_EMISSIVE`. `Appearance.texture` arrives in `X3D_TEXTURE_SLOT_BASE_COLOR` beside a material of any model, also a Phong one, and in `X3D_TEXTURE_SLOT_EMISSIVE` of a white unlit material without one |
| Lines and points | Without `normals` they are not lit: draw them in `emissive`, also with a Phong or physical material, or in their `colors` |
| Several stages | Refs of one slot with `multi_mode` set are MultiTexture stages: apply them in list order |
| Alpha | `1 - transparency`, or the vertex alpha when `color_alpha` is 1, times the alpha of that texture |
| `X3D_ALPHA_AUTO` | Blend when that alpha can be below 1, else draw opaque ([the test](../subsystems/materials.md#auto-alpha)) |
| `X3D_ALPHA_MASK` | Drop the fragment below `alpha_cutoff` and draw the rest opaque |
| Faces | `ccw` gives the front. When the 3×3 part of the item's matrix has a negative determinant, as under a Transform with one negative scale, the front is the other winding. `solid` 1 hides back faces |
| Normals | Transform by the inverse transpose of the 3×3 part, normalize, and turn the normal round on a back face. This holds for mirrored items too |
| `double_sided` | The Appearance has a back material or is a TwoSidedMaterial. Whether back faces show is `solid` alone |
| Colour space | Phong and unlit values, their textures and the Background are display values: no decoding, no encoding. The physical model is linear: decode its base and emissive textures from sRGB, and encode the result ([ADR-0027](../../explanation/decisions/0027-reference-lighting-evaluator.md)) |

Light a Phong item with each light that `x3d_session_item_lights` lists and, where the layer's
`headlight` is 1, with one more: directional along the camera's view, white, `intensity` 1,
`ambient_intensity` 0. With `N` the normal, `L` the direction to the light, `V` the direction to
the eye and `H` the normalized `L + V`:

```text
light  = attenuation * spot * color * ( ambient_intensity * material.ambient_intensity * base
                                      + intensity * max(dot(N, L), 0)             * base
                                      + intensity * pow(max(dot(N, H), 0), shininess * 128) * specular )
result = emissive + occlusion * sum(light)
```

| Factor | Value |
|---|---|
| `attenuation` | 1 for a directional light. Else, with `d` the length of the offset from `location` mapped by `world_to_falloff`: 0 beyond `radius`, and `1 / max(a[0] + a[1] d + a[2] d², 1)` within |
| `spot` | 1 but for a spot light. With `t` the angle between that offset and `direction`, both mapped: 1 below `beam_width`, 0 above `cut_off_angle`, and `(t - cut_off_angle) / (beam_width - cut_off_angle)` between |
| `occlusion` | `mix(1, red of the X3D_TEXTURE_SLOT_OCCLUSION texture, occlusion_strength)`, or 1 without one |

A physical item takes the same lights with `1 / pi` in its diffuse term:
`base * (1 - metallic) * 0.96 * (1 - (1 - dot(V, H))^5) / pi`, plus the GGX specular term.
Its ambient term is `ambient_intensity * base * (1 - metallic)`, without that factor.

An unlit item is its base colour alone. Fog comes last, for every model: with `d` the distance to
the eye and `v` the visibility range, the share of the item's own colour is `(v - d) / v` for
`X3D_FOG_LINEAR` and `exp(-d / (v - d))` for `X3D_FOG_EXPONENTIAL`, 0 from `v` on, and `v` 0 is no
fog. The range is that of the item's LocalFog when `x3d_item_info.local_fog` names one, else of the
layer's environment. A mesh with `fog_depths` gives the share of the fog colour itself.

## Shader programs

A placement with a supported, valid entry in `Appearance.shaders` (§31.2.2.3)
has a shader program; draw it with that program instead of the material.
`x3d_shader_data` gives the `language` ("GLSL") and the stage and field
counts. Each `x3d_shader_stage_data` has the part type
(`X3D_SHADER_STAGE_VERTEX`, `_FRAGMENT`, `_GEOMETRY`, `_TESS_CONTROL`,
`_TESS_EVALUATION`), its resolved `source` and `entry_point`. Each
`x3d_shader_field_data` has the author field's `name`, authored `type`,
`access` and `value` in its GLSL uniform form (Annex I Table I.3):

| Authored type | `value.type` |
|---|---|
| SFFloat, SFDouble, SFTime | `X3D_SFFLOAT` |
| SFInt32, SFBool, SFString, SFColor, SFColorRGBA, SFVec2f/3f/4f | The same type |
| SFVec2d/3d/4d | `X3D_SFVEC2F`/`3F`/`4F` |
| SFRotation (x, y, z, angle), SFQuaternion | `X3D_SFVEC4F` |
| SFMatrix3f/3d, SFMatrix4f/4d | `X3D_SFMATRIX3F`/`4F`, row by row; row *n* is column *n* of the GLSL matrix |
| An MF field | The MF tag of its SF element's form |
| SFImage, MFImage | `X3D_MFINT32`: width, height, components, then one packed int per pixel |
| MFString, SFNode, MFNode, or an SF field without a value yet | 0, with `count` 0 |

A node field's X3DTextureNodes, other nodes skipped, are read with
`x3d_shader_field_texture_at` and bind to `sampler2D`, `sampler3D`
(`X3D_TEXTURE_SOURCE_3D`) or `samplerCube` (`X3D_TEXTURE_SOURCE_CUBE`,
`X3D_TEXTURE_SOURCE_GENERATED_CUBE`) (Annex I Table I.2). The program's per-vertex
inputs are the mesh's vertex attribute streams, bound by name. Read the program
again when a uniform update or a linked program change lists the placement in
`updated_material`.

Part urls other than `data:` load through `resource_handler` as
`X3D_RESOURCE_KIND_SHADER`, resolved against the world's base, else from the
document's directory on the local file system. Set `shader_stage_compiler` to
compile a borrowed GLSL stage when its source arrives, including after a URL
edit. A URL edit keeps the current program active. A TRUE `activate` event
requests a link and replaces the program on success. The stage compilation
result also drives GLSL LoadSensor activity independently of program linking.

`shader_validator` checks the assembled program at initial selection and on
explicit activation. It can read the borrowed program with the `x3d_shader_*`
calls. Without one, the SDK requires one VERTEX and one FRAGMENT part and
rejects duplicate stage types.

| Answer | Effect |
|---|---|
| `X3D_SHADER_CHECK_VALID` | The program is used |
| `X3D_SHADER_CHECK_INVALID`, with an optional error | At first selection, `isValid` is FALSE and a later candidate can be selected. A failed replacement keeps the program linked before |
| `X3D_SHADER_CHECK_PENDING` (minor 9) | The compiler has no verdict yet. The next tick asks again; until then the scene hears nothing and the placement draws what it drew before |

After installing or replacing a compiler, call `x3d_session_revalidate_shaders`.
Both shader callbacks run on the thread inside the session call, and session
calls from either return `X3D_ERR_BUSY`.

### Translated programs

OpenGL hosts compile the stage sources as they are. For WebGPU, wgpu and Vulkan,
`x3d_shader_translate` rewrites the program as GLSL 4.50 in the Vulkan form
([what it covers](../subsystems/shaders.md#translation-for-webgpu-wgpu-and-vulkan)).
naga, glslang or Slang compile the result. Compile each stage on its own: the stages match by
location and binding, and OpenGL-style linking by name (`glslangValidator -l`) refuses them.

1. In `shader_validator`, translate the `x3d_shader` and compile the text.
   `x3d_shader_stage_translate` does the same for `shader_stage_compiler`.
   `X3D_ERR_UNSUPPORTED` means the program has no rewritten form;
   `x3d_last_error` has the reason for the author.
2. For each placement, read its program with `x3d_session_item_shader`, translate
   it and build a pipeline: `vertex` and `fragment` for triangles and lines,
   `point_vertex` for points, `glyph_vertex` and `glyph_fragment` for Text. The text depends only on the sources and the
   field names, so equal text can share a pipeline.
3. Bind each `x3d_shader_attribute_data` to the mesh stream of its name, else to
   its `stream`, else to zeros.
4. Bind the textures and samplers of set 1. `has_texture` 0 means white.
5. Before each draw, call `x3d_session_shader_uniforms` with the view's
   `x3d_shader_frame` and upload the bytes to the buffer at set 0.

A translation keeps no link to the `x3d_shader` it came from.

## Texture decoding

`x3d_session_options.texture_decoder(user, url, base_url, &pixels)` decodes
ImageTexture, ImageCubeMapTexture and ImageTexture3D urls, including their uses
as MultiTexture stages, cube faces and ComposedTexture3D slices. `url` is the
authored entry (possibly a `data:` URL) and `base_url` the authoring
document's directory; the host fetches and decodes. Without a decoder the
session decodes nothing and texture data carries urls only. `pixels.refresh` comes
set: the number `x3d_resource_reply_refresh` gives, for a decoder that caches (minor 10).

| Answer | Effect |
|---|---|
| `X3D_RESOURCE_STATUS_READY` | `pixels` holds RGBA8 rows from the bottom (`width * height * 4 * layers * depth` bytes, copied before the asking call returns), `layers` 6 for a cube-map image, `depth` slices for a volume and `components` 1 to 4 (0 unknown). The image reaches `x3d_texture_data`, the X3D 4.1 `width`, `height`, `depth` and `colorDepth` outputs, and LoadSensor |
| `X3D_RESOURCE_STATUS_PENDING` | Asked again on a later tick or extraction. A LoadSensor watching the texture stays active |
| `X3D_RESOURCE_STATUS_FAILED` | Not an image: the next url is tried, and a LoadSensor counts the url as failed |

An answer without pixels, with a zero size, with a layer count other than 1 or
6, or whose size overflows counts as FAILED. Decodes are memoized per url and
base until the next full snapshot. The decoder runs inside ticks and
extraction on the calling thread; session calls from it return
`X3D_ERR_BUSY`.

### Volume files

`x3d_voxels_decode(bytes, size, &voxels)` (minor 27) decodes the file of an ImageTexture3D that the
host fetched: NRRD, DICOM, `.vol` or a DDS volume. `x3d_voxels_view` gives its size, its
number of colour channels and RGBA8 voxels, x fastest, then y, then z, from the corner at texture
coordinate (0, 0, 0). The view lasts until `x3d_voxels_free`. The calls take no session and can run
on any thread. Any other file is `X3D_ERR_PARSE`.

## Movies

A library built with `X3D_CPP_BUILD_PLMPEG` (`X3D_FEATURE_MOVIES`) decodes MPEG-1
movies with MP2 sound, from minor 11. The host fetches the files, chooses the thread that
decodes, and draws the pictures:

1. After each tick, read the scene's MovieTextures with
   `x3d_session_movie_count` and `x3d_session_movie_at`: urls, refresh
   generation, and the time to show, which already accounts for `speed`, loops and pauses.
2. For a new node, other urls or another generation, fetch the first url that
   `x3d_movie_open` accepts. This can run on any thread.
3. Pass the movie to `x3d_session_set_movie`. The next tick sends
   `duration_changed`, `width`, `height`, `colorDepth` and `hasSound`, and
   [`x3d_session_render_audio`](services.md#audio) includes its sound where the scene plays it.
4. Call `x3d_movie_frame_at` with the time to show and upload the picture when
   `time` in the answer changed. Textures whose `x3d_texture_data.movie` equals
   the entry's `key` show it.
5. Release the movie with `x3d_movie_free`. The session keeps the sound it was given.

One thread at a time uses a movie, and another gets `X3D_ERR_BUSY`.
`x3d_movie_view` and `x3d_session_set_movie` may run at any time.
`x3d_movie_frame_at` decodes every picture between the last one and the one
asked for, or from the nearest intra picture before it, so keep it off the thread that ticks.

A host with a decoder of its own calls `x3d_session_report_movie(session, movie,
&report)` instead of `x3d_session_set_movie`, and mixes the sound itself.
`x3d_material_texture_node(material, session, index, stage)` names the node behind a
texture (stage `SIZE_MAX` for the texture itself).

| `x3d_movie_report` field | Output |
|---|---|
| `width`, `height`, `components` | `width`, `height`, `colorDepth` (§18.4.5; 0 width sends none, 0 components with a size sends 3) |
| `duration` | `duration_changed` when positive; 0 or -1 sends nothing |
| `has_sound` | `hasSound` |

## Text glyphs

`x3d_session_options.glyph_handler(user, request, &metrics)` gives Text the
host's fonts ([ADR-0025](../../explanation/decisions/0025-fontmetrics-second-backend-swap-test.md)).
The runtime asks for one code point of a resolved `family` (`SERIF`, `SANS`,
`TYPEWRITER` or a named family; a family probe asks for `A`), a `style` and
the FontStyle `language`. `scope` (minor 28) numbers the file that holds the
Text, for the [fonts of the scene](#fonts-of-the-scene). It runs inside ticks and extraction, on the
calling thread; session calls from it return `X3D_ERR_BUSY`.

| Return | Effect |
|---|---|
| `X3D_GLYPH_READY` | The glyph lays out with `metrics`, in em units: `advance_em`, an optional box (`has_glyph_box`, `bearing_x`, `size_x`, `size_y`, `top`), `ascent` and `descent`, and with `has_atlas_uv` the `u0`, `v0`, `u1`, `v1` rectangle of atlas `atlas`. A non-finite value, a negative ascent or size, or a positive descent counts as FAILED. |
| `X3D_GLYPH_PENDING` | The glyph has no quad yet and is asked for again on a later tick. |
| `X3D_GLYPH_FAILED` | The font lacks the glyph. |

A Text whose textured glyphs come from more than one atlas gets no quads.
`x3d_mesh_data.glyph_atlas` and `glyph_atlas_revision` name a glyph mesh's
atlas and the revision its texture coordinates were built against. After drawing new glyphs into an
atlas, call `x3d_session_invalidate_glyphs`: the next delta lists the Text
placements using it in `updated_geometry`, even without a tick. When the set of
fonts changes, call `x3d_session_invalidate_text`: the next delta asks for every
glyph again, FAILED ones included, and lays out every Text.

### Shaped lines

`x3d_session_options.text_handler(user, request, &line)` (minor 12) lays out a
whole line, for a host that shapes: kerning, ligatures, letters that join or
change places, and lines of mixed direction. It is the C form of the SDK's
`FontShaper` (`runtime/geometry/FontMetrics.hpp`). `glyph_handler` is still needed: it
chooses the family and lays out every line that `text_handler` returns 0 for.

| Member | Meaning |
|---|---|
| `request->text` | The line, valid UTF-8, with its size |
| `family`, `style`, `language`, `scope` | As in `x3d_glyph_request` |
| `horizontal`, `left_to_right`, `top_to_bottom` | The FontStyle fields |
| `line->advance_em` | Length of the line |
| `line->ascent`, `descent` | How far it reaches above and below the baseline, or right and left of a vertical line's axis |
| `line->quads` | Each glyph's rectangle from the start of the line, and its place in `line->atlas`. Copied when the call returns |
| `line->pending` | 1 asks again on a later tick |

Lengths are in em units with y up. A horizontal line runs along −x when
`left_to_right` is 0, a vertical one down or, when `top_to_bottom` is 0, up.
A line with a value that is not finite or a negative length goes to `glyph_handler`.

### Fonts of the scene

`x3d_session_font_library_count` and `x3d_session_font_library_at` (minor 12) list each
[FontLibrary](../subsystems/system-font-metrics.md#fontlibrary-x3d-41) whose `load` is
TRUE, as of the last snapshot or delta. `_count` takes the list that `_at` reads, and the
text lasts until the next tick, live edit or `_count`.

| Member | Meaning |
|---|---|
| `family` | The name Text uses |
| `urls`, `base_url` | Where the host finds the files |
| `refresh_generation` | Counts the times the files must be read again |
| `scopes` (minor 28) | The files whose Text can use the font |

The host loads the files, serves their families through its handlers, and calls
`x3d_session_invalidate_text`. For `glyph_handler`:

- While a file loads, answer `X3D_GLYPH_PENDING` for its family.
- Serve a family only to a request whose `scope` is among the library's `scopes`, and answer
  `X3D_GLYPH_FAILED` to others, so an Inline does not see the fonts of the scene it is in.
- No library replaces the fonts of `SERIF`, `SANS` and `TYPEWRITER` (4.1 draft §15.2.2.2).

## External geometry

`x3d_load_options.extensions` expands the SDK's extension EXTERNPROTOs
([ADR-0001](../../explanation/decisions/0001-ext-firewall.md)): an
`urn:x3d-cpp-gen:ext:ExternalGeometry` instance becomes a native
`ExternalGeometry` node, in the document, its Inline documents, and the
Inlines its session loads later. Without a resource handler, those documents
load from the local file system under the base directory. A library built
without `X3D_CPP_BUILD_EXT` returns `X3D_ERR_UNSUPPORTED`.

The session decodes geometry it does not tessellate itself once per node and
shares the mesh among the node's placements. That covers `ExternalGeometry`
and, with or without extensions, an instance of an EXTERNPROTO the loader
could not resolve, such as a host's own binary geometry declaration.

| `external_geometry` handler | Decoding |
|---|---|
| NULL | Binary STL for `ExternalGeometry`, from `.stl` url entries in authored order, through `resource_handler` as `X3D_RESOURCE_KIND_EXTERNAL_GEOMETRY` or from local files. Needs the ext layer. |
| Set | `x3d_external_geometry_handler(user, request, &mesh)` receives the node, its type name (the PROTO name for an unresolved instance), `base_url` (the directory of the document that holds it, an Inline's own directory inside an Inline), and the MFString `url` and SFString `contentType` field or fieldValue, verbatim. Session calls from it return `X3D_ERR_BUSY`. |

| Handler answer | Effect |
|---|---|
| `X3D_RESOURCE_STATUS_READY` | The adapter copies the `x3d_packed_mesh` slabs immediately after the callback returns. A layout whose views overrun their slabs, disagree on `vertex_count`, use an unsupported component count or type, or index past `vertex_count` is a malformed failure and draws nothing. |
| `X3D_RESOURCE_STATUS_PENDING` | Nothing is drawn. The delta after each later tick asks again, and the answer that turns READY adds the placements. |
| `X3D_RESOURCE_STATUS_FAILED` | Nothing is drawn until a field edit of the node asks again. |

`x3d_packed_mesh` follows glTF accessor layout: eight attribute slots
(`X3D_PACKED_POSITION` to `X3D_PACKED_WEIGHTS`), each a little-endian slab with
`byte_offset`, `byte_stride` (0 for tightly packed), `component_type` (the glTF
constants `X3D_COMPONENT_BYTE` to `X3D_COMPONENT_FLOAT`), `components` and
`normalized`, plus optional `X3D_COMPONENT_USHORT` or `_UINT` indices. `x3d_session_item_mesh` and `x3d_session_item_deformed_mesh` unpack a
packed placement into the usual float arrays:

| Packed slot | Mesh array |
|---|---|
| Position, normal, tangent | `positions`, `normals`, `tangents`, with normalized integers decoded |
| Texcoord 0 and 1 | `texcoords` and `texcoord_set_count`: 1 with texcoord 0, 2 with both. Texcoord 1 alone is not a set. `x3d_session_item_material` clamps texture channels to this count. |
| Colour | `colors`; `color_alpha` is 1 only for a four-component view. A three-component view gets alpha 1. |
| Indices | `indices`, the trivial run for a non-indexed slab |
| Joints, weights | Not exposed. Packed placements are not skinned. |

### Host document adaptation

A C host can adapt a private XML element such as X3DOM or InstantReality
`BinaryGeometry` using the existing [resource handler](documents.md#resource-handler)
and packed mesh callback ([ADR-0130](../../explanation/decisions/0130-host-geometry-adaptation.md)).
Build with `X3D_CPP_BUILD_EXT=ON` and check `X3D_FEATURE_EXTENSIONS`.

| Boundary | Host action |
|---|---|
| Main document | Read and adapt the XML before `x3d_doc_load_memory`. Set `base_dir`, `extensions = 1`, `resource_handler` and `resource_user`. File loading uses local I/O and bypasses this byte transform. |
| Fetched documents | Install the handler on both load and session options. On READY for `X3D_RESOURCE_KIND_INLINE` or `X3D_RESOURCE_KIND_EXTERNPROTO`, adapt X3D XML before passing the bytes to `x3d_resource_reply_data`. Preserve PENDING and FAILED. Other content, including binary buffers, passes through unchanged. Cache the adapted bytes for repeated requests. |
| Geometry | Set `x3d_session_options.external_geometry` and `external_geometry_user`. Check the request type, content type and key. Look up the descriptor and resolve its original buffer names against `request->base_url` with the host's confined byte reader. This can be the directory of a fetched PROTO or an Inline. Return READY, PENDING or FAILED as above. |

Store the original attributes, including buffer types, strides, counts
and winding, under a unique key in a per-world table. Preserve DEF and
USE. Add the declaration once before use in each adapted scene, choosing
a fresh local name if the author already used it. This example uses a
host-defined content type and key.

```xml
<ExternProtoDeclare name="ExternalGeometry" url='"urn:x3d-cpp-gen:ext:ExternalGeometry"'>
  <field name="url" type="MFString" accessType="initializeOnly"/>
  <field name="bboxCenter" type="SFVec3f" accessType="initializeOnly"/>
  <field name="bboxSize" type="SFVec3f" accessType="initializeOnly"/>
  <field name="contentType" type="SFString" accessType="initializeOnly"/>
</ExternProtoDeclare>
<Shape>
  <ProtoInstance name="ExternalGeometry" containerField="geometry" DEF="Tri">
    <fieldValue name="url" value='"urn:example:mesh:0"'/>
    <fieldValue name="contentType" value="model/x-binary-geometry"/>
  </ProtoInstance>
</Shape>
```

Initialize both option structures to zero and set each `struct_size`.
Keep the table and callback state alive through session destruction.
Treat every descriptor and key as untrusted. Bound the source and
rewritten bytes, validate offsets and sizes, and enforce the same path
policy on every buffer read. The callback owns its slabs and must keep
them readable after it returns until the library copies them. Storage
valid until the next callback or the end of the enclosing C call suffices.

The [C host fixture](https://github.com/delta9000/x3d-cpp/blob/main/adapters/c_api/tests/c_api_feed_external_test.cpp)
uses a single Float32 triangle. The host supplies the XML parser and
decoder. The library retains its built-in CAVE declarations.

## Related

- [C API](index.md) and [Views and visibility](views.md)
- [Extraction pipeline](../subsystems/extract.md) and [Extraction delta contracts](../subsystems/extract-deltas.md)
- [Shaders](../subsystems/shaders.md) and [Font metrics](../subsystems/system-font-metrics.md)
