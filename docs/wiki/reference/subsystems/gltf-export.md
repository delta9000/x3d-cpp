---
title: glTF export
summary: "writeGlb: how extracted render items become a binary glTF 2.0 file and what is left out."
tags: [subsystem, extract, gltf, export]
updated: 2027-01-01
related:
  - extract.md
  - cli-suite.md
---

# glTF export

The items come from the [Extraction pipeline](extract.md); the command-line
entry is `x3d extract -o out.glb` ([CLI suite](cli-suite.md)).

- `extract::writeGlb(extractor, snapshot.added, options, &report)` (also
  `sdk::writeGlb`) serializes render items to a GLB.
- It writes the render feed after PROTO and Inline expansion, Switch and LOD
  selection, and MeshBuilder tessellation. It also collects authored cameras
  and animation routes from the scene graph.
- `x3d extract in.x3d -o out.glb` is the CLI form.

## Limits

`GltfWriteOptions::maxBytes` (0, no cap, by default) caps the GLB: the binary
chunk is checked after each item and the finished file once, and going over
throws `ParseResourceLimitError` naming `maxBytes`. `GltfWriteOptions::budget`
(`x3d::Budget`) is checked per item, light and camera; a set cancel flag or a
passed deadline throws `OperationCancelled` (ADR-0099).

JSON numbers are written with `std::to_chars` (9 significant digits), so the
output does not depend on the process's `LC_NUMERIC` locale.

## Static scene

| X3D side | glTF side |
|---|---|
| One `RenderItem` | One node with the item's matrix, named after the nearest DEF on its path. A placement with shear (a rotation below a non-uniform scale) has no single glTF node, so it is written as two nodes that compose to it. Static grouping is flattened except where it defines a LocalFog scope |
| One `MeshData` per material | One mesh; DEF/USE placements share its accessors. Meshes and materials are named by the DEF of their geometry and material nodes |
| positions, normals, `texcoords` and further `texcoordSets`, per-vertex colours | `POSITION` (with min/max), `NORMAL` (normalized), `TEXCOORD_n` with `t` flipped to glTF's top-left origin (a TextureCoordinate4D divided at the vertices, so a fourth component that varies within a face does not project the image), `COLOR_0` (RGBA float, clamped to [0,1]) |
| An authored X3D 4.1 `Tangent` (`MeshData::tangents`) | `TANGENT` (VEC4: unit xyz, `w` ±1; a zero vector becomes +X). Written only beside `NORMAL`, on plain and skinned meshes. Without one, glTF viewers generate tangents (MikkTSpace); morph targets carry no tangent deltas |
| Triangles, Lines, Points | modes 4, 1, 0; `ccw=FALSE` triangles are turned round |
| X3D 4.1 GaussianSplats (`MeshData::splats`) | A point primitive with `KHR_gaussian_splatting` (ellipse kernel, the node's colour space) and its `SCALE`, `ROTATION`, `OPACITY` and spherical-harmonic attributes; `GltfWriteReport::splats` counts them ([Gaussian splats](extract-splats.md)) |
| `PhysicalMaterial` | `pbrMetallicRoughness` directly |
| `Material` | Approximation: diffuse → base colour, metallic 0, roughness `(2 / (128·shininess + 2))^¼`. Specular colour and ambient intensity are lost |
| `UnlitMaterial`, no material, lines/points without normals | `KHR_materials_unlit` with the emissive colour, decoded from sRGB to glTF's linear space, as are its vertex colours and colour animation ([ADR-0027](../../explanation/decisions/0027-reference-lighting-evaluator.md)) |
| `transparency` | base colour alpha |
| `Appearance.alphaMode` | `Mask` → MASK with its cutoff; `Blend` → BLEND; `Opaque` → glTF's default OPAQUE; `Auto` → BLEND when the base colour alpha or a ColorRGBA alpha is below 1, a colour texture can lower the alpha (`MaterialDesc::alphaTexture`), or `transparency` is animated |
| ColorRGBA | `COLOR_0` with its alpha, and base colour alpha 1 (the node replaces the material's alpha, §17.2.2.3); a Color node keeps the material's alpha |
| `solid=FALSE` or a two-sided material | `doubleSided` |
| Textures in the base colour/diffuse, normal, emissive, occlusion and metallic-roughness slots | The matching glTF texture property. On an unlit surface (an `Appearance` with a texture and no `Material`, or `UnlitMaterial.emissiveTexture`) the emissive texture is the `baseColorTexture`, since `KHR_materials_unlit` shows the base colour. Sampler wrap from the boundary modes (§18.4.9): `REPEAT` and `MIRRORED_REPEAT` keep their glTF values, the clamp modes become `CLAMP_TO_EDGE`. The TextureProperties magnification and minification filters become `magFilter` and `minFilter`; `DEFAULT` and `FASTEST` are left to the viewer |
| Texture images | The writer embeds the first PNG or JPEG that the host image reader can open in URL order. The CLI resolves files relative to the source document, confined to the input file's directory ([CLI](cli-suite.md)). PixelTexture and host-decoded 2D images can be embedded as PNG. When the resolver has selected pixels from a fallback list, those pixels take precedence. With no usable bytes, the first PNG or JPEG URL becomes an external image URI, with spaces and other characters a URI cannot hold percent-encoded. Identical embedded images share one buffer view |
| DirectionalLight, PointLight, SpotLight (`extractor.lights()`) | `KHR_lights_punctual` lights, each on a node with the world location and a rotation aiming −Z along the world direction. `radius` → `range`; `beamWidth`/`cutOffAngle` → inner/outer cone, with inner pulled inside outer and outer at most π/2. Between the cones X3D fades linearly with the angle and glTF on a steeper curve, so `x3d extract --report` lists a SpotLight with `beamWidth` below `cutOffAngle` as approximated. A PointLight or SpotLight with a `radius` of 0 lights nothing and is left out, unless an interpolator drives the radius |
| Viewpoint, OrthoViewpoint, GeoViewpoint | Cameras on nodes carrying the viewpoint's authored world pose, the bound one first in `cameras`. `description` (else DEF) → name, `nearDistance`/`farDistance` → `znear`/`zfar` where available. GeoViewpoint uses the geographic tangent frame defined by `geoSystem` and `geoOrigin`. Import restores it as a Cartesian Viewpoint |
| An HAnimHumanoid's skin (an item with a `skin` binding) | A glTF skin. The mesh holds the binding's bind-pose coordinates and normals (`skinBindingCoords`/`skinBindingNormals` when authored), with `JOINTS_n`/`WEIGHTS_n` carrying every influence, four per set. Joint 0 is a node with the humanoid's frame and an identity inverse bind, for vertices no joint weights and what is left of a vertex whose weights add to less than 1; the others are the palette joints as nodes, with the binding's B_j⁻¹ as inverse bind matrices. glTF's joint world × inverse bind is then the humanoid's world matrix times the runtime's palette D_j = C_j·B_j⁻¹, so the posed mesh equals `SceneExtractor::deformedMesh` |

`writeGlb(items, extras, ...)` takes lights, cameras, environment and
animations explicitly. `gltfExtrasFrom(extractor)` collects these values, and
the extractor overload does both.

Colour, metallic, roughness and alpha factors are clamped to [0,1], so an
out-of-range authored value still gives a valid file.

- Not written, each counted in `GltfWriteReport`: packed (binary) geometry
  items; MovieTexture, MultiTexture, cube, 3D and RenderedTexture textures, textures on
  generated texture coordinates and undecoded textures with no PNG/JPEG url
  (`droppedTextures`); specular, shininess and ambient textures and the
  lighting maps of an unlit surface (`unmappedTextureSlots`); back materials;
  author shaders.
- Not written: the items of a RenderedTexture's scene (`RenderItem.renderedTexture`
  set), which `writeGlb(extractor, ids)` skips.
- A normal map is written without a `TANGENT` attribute, so viewers derive the
  tangent space.
- A skinned item is written as a plain mesh with its stored coordinates
  (`staticSkins`) only when its corners do not map back to the humanoid's skin
  coordinates.
- EnvironmentLights are not exported.
- §41 volumes (`RenderItem.volume` set) have no glTF form and are skipped,
  counted in `GltfWriteReport::skippedVolumes`.
- §40 particle systems (`RenderItem.particles` set) change every tick and are
  skipped, counted in `GltfWriteReport::skippedParticles`.
- `GltfWriteReport::externalImageUrls` lists the image urls left as references.
- `GltfWriteReport::skippedRouteNodes` and `skippedChannelTargets` name the nodes
  behind the skipped animation counts.
- Sound, Scripts, sensors, Anchor links, physics, DIS, followers, NavigationInfo,
  ClipPlanes and metadata nodes have no glTF form. `writeGlb` does not count them;
  `x3d extract` names them in its [loss report](cli-suite.md#loss-report).

## Extras format

What glTF has no form for goes into `extras.x3d` objects: one on the scene for
the [environment](#environment-extras), and one on each node that holds
[LocalFog](#fog) or an [HAnim identity](#hanim-identity). Every such object has
the key `format`, the version of its keys and values, now 1. The `version` of an
HAnim identity is the humanoid's own and has nothing to do with it.

| `format` in an object | The importer |
|---|---|
| 1 | Reads it |
| Absent | Reads it as format 1. Files exported before the number have none |
| Anything else | Leaves the object out. One warning for the file, in `content` `extension`, says so. Meshes, materials, lights, cameras, animations and skins import as in any glTF |

[API stability](../api-stability.md#formats-and-protocols) says which changes
raise the number, which stands in `runtime/extract/GltfExtras.hpp`. Exported
files outlast the program that wrote them, so the importer goes on reading every
earlier format. A change that raises the number adds a row here:

| Format | Changed |
|---|---|
| 1 | The first numbered format |

## Environment extras

The active layer supplies the bound background and fog. Renderers can read
these values from `scenes[0].extras.x3d`. A scene can carry an environment
without meshes or cameras.

### Background

The built-in importer restores the type of the bound background. Each
gradient uses one more colour than angle. The angles increase or stay equal,
up to π for the sky and π/2 for the ground. A malformed gradient takes its
X3D default, black for the sky and empty for the ground.

| Key relative to `scenes[0].extras.x3d` | JSON type | Value |
|---|---|---|
| `background.type` | string | `Background` or `TextureBackground` |
| `background.skyColor`, `background.groundColor` | array of RGB triples | The authored colours in order |
| `background.skyAngle`, `background.groundAngle` | array of numbers | The authored angles in radians |
| `background.rotation` | array of four numbers | Optional world rotation as a unit quaternion `[x, y, z, w]`. Applies to the sky, ground, and all six faces. Defaults to identity |
| `background.transparency` | number | Gradient transparency, from 0 (opaque) to 1 (fully transparent). Panorama transparency comes from image alpha |
| `background.faces` | object | Present when at least one panorama face has an image. Keys are `front` (−Z), `back` (+Z), `left` (−X), `right` (+X), `top` (+Y), and `bottom` (−Y). Values are zero-based indices into the top-level `images` array |
| `clearColor` | RGB triple | Optional clear-colour hint equal to `background.skyColor[0]`. Use `background.transparency` separately for opacity |

Each face follows the image rules in the static scene table. A face with no
supported image is omitted. Import fills a Background's `*Url` fields with
the planned image URLs. For TextureBackground it fills the `*Texture` fields
with ImageTexture nodes.

### Fog

The writer records enabled LocalFog nodes in traversal order. It retains the
enclosing group placement even when the group has no geometry.

| Location | JSON type | Scope |
|---|---|---|
| `scenes[0].extras.x3d.fog` | fog object | Bound global Fog |
| `scenes[0].extras.x3d.localFogs` | array of fog objects | Root-level LocalFog nodes. The first takes precedence over Fog |
| `nodes[i].extras.x3d.localFogs` | array of fog objects | LocalFog nodes for this subtree. The nearest scope wins, and the last fog in that scope takes precedence |

Every fog object uses the same fields. A range of zero disables fog at
that scope.

| Key | JSON type | Value |
|---|---|---|
| `fogType` | string | `LINEAR` or `EXPONENTIAL` |
| `color` | RGB triple | Fog colour |
| `visibilityRange` | number | World-space range in metres. The runtime scales the authored range by the mean length of the world transform's three basis vectors |

The importer restores Fog and LocalFog nodes and converts world ranges to
the imported scope's local units. Panorama sampler fields, per-vertex
fog depths, and animation of environment fields have no mapping.

## HAnim identity

The node referenced by `skin.skeleton` is the humanoid's skin frame. Each
HAnim joint in the skin is named by `HAnimJoint.name`, with its DEF as
fallback. The frame node carries `extras.x3d.hanim`, beside any `localFogs`
of a LocalFog scope on the same node.

| Property of `extras.x3d.hanim` | JSON type | Value |
|---|---|---|
| `name` | string | `HAnimHumanoid.name` |
| `loa` | integer | `HAnimHumanoid.loa` |
| `version` | string | `HAnimHumanoid.version` |
| `jointNames` | object | glTF node indices as decimal string keys, mapped to the exported joint names |
| `info` | array of strings | Ordered entries from `HAnimHumanoid.info` |
| `skeletalConfiguration` | string | `HAnimHumanoid.skeletalConfiguration` |

The frame at `skin.joints[0]` holds unweighted vertices and what is left of a
vertex whose weights add to less than 1. The joint-name
map covers every remaining palette entry and can be empty. The importer
folds the frame into the humanoid when all skins sharing its joints agree on
that frame, and a vertex's weight on the frame becomes a `skinCoordWeight` sum
below 1. A missing or malformed marker or a nonidentity frame bind uses ordinary
glTF skin mapping.
When the optional `info` and `skeletalConfiguration` properties are absent,
their X3D defaults apply. LOA 5 and a HAnim version other than 2.0 give an
X3D 4.1 document.

A joint with a `center` or `scaleOrientation` takes two or three glTF nodes.
[Mesh import](asset-import.md) folds them back into one HAnimJoint with both
fields, and moves their animation onto it. Where the `center` or
`scaleOrientation` itself is animated, or the nodes hold other content, each
node becomes a joint of its own: X3D allows only a joint between two joints.
Those extra joints have no weights and are bound with their parent. A joint's
binding goes to the `jointBinding` fields, which stay empty when every joint
is bound without a transform. A sheared binding below a joint with an uneven
scale takes a joint of its own, named `…_bind`. Above a standard root joint it
lowers the `loa` that `--hanim` finds.

## Animation

A scene with no exportable animation keeps only the static hierarchy
described above.

| X3D side | glTF side |
|---|---|
| PositionInterpolator / OrientationInterpolator routed to a Transform's `translation`, `scale` or `rotation` | A glTF animation: the Transform is kept as a node (see below), the interpolator's `key`/`keyValue` become a `LINEAR` sampler (rotations as quaternions), and key times are `key × cycleInterval` of the TimeSensor routed to the interpolator's `set_fraction`. One animation per TimeSensor, named by its DEF |
| PositionInterpolator / OrientationInterpolator routed to a Viewpoint's or OrthoViewpoint's `position` / `orientation`, a PositionInterpolator routed to a PointLight's or SpotLight's `location`, or to a DirectionalLight's or SpotLight's `direction` | The camera or light node carries the authored value as its `translation`/`rotation` under the nodes for its ancestor Transforms. A direction becomes the rotation aiming −Z along it |
| OrientationInterpolator routed to `GeoViewpoint.orientation` | A `rotation` channel under the nodes for the geographic tangent frame and ancestor transforms. The tangent frame uses the export-time `position`. A ROUTE to geographic `position` is counted in `skippedAnimationRoutes` |
| PositionInterpolator / OrientationInterpolator routed to a Transform's `center` / `scaleOrientation` | Channels on the helper nodes (below): the `T+C` translation, the `SR` and `SR⁻¹` rotations and the tail translation |
| Color/ScalarInterpolator routed to a material, light or viewpoint property (table below) | `KHR_animation_pointer` channels on the glTF property, in the same animation |
| SplinePositionInterpolator, SplineScalarInterpolator, SquadOrientationInterpolator, and ColorInterpolator (X3D blends in HSV) | Sampled: each key interval is split into 8 `LINEAR` steps, valued by the runtime's own interpolation |
| NurbsPositionInterpolator, NurbsOrientationInterpolator | Sampled at 65 even fractions in [0, 1], each evaluated as the knot parameter the interpolator receives |
| GeoPositionInterpolator (`value_changed`, the local position) | Sampled 8 steps per key interval, since it interpolates in geographic coordinates and then projects |
| PositionInterpolator / OrientationInterpolator routed to an HAnimHumanoid, HAnimJoint, HAnimSite or CADPart | The same as for a Transform: these nodes have the Transform fields and composition. Rigid Segment geometry hangs from its joint's node, so it moves with the skin |
| HAnimMotion (enabled, in `HAnimHumanoid.motions`) | One animation per motion, named by its DEF (else its `name`), with `STEP` channels: each frame's joint translation and rotation (as playback posts them), `frameDuration` apart, from `frameIndex` through one pass of `[startFrame, endFrame]` by `frameIncrement`, one cycle when it loops. A last key holds the final frame for its full duration. A motion with `frameIncrement` 0 or no `frameDuration` is a single key |
| ScalarInterpolator routed to an HAnimDisplacer `weight` on an HAnimJoint | The skin's morph weights: each Joint displacer is a morph target (below), and every skinned mesh of the humanoid gets the channel |
| ScalarInterpolator routed to an HAnimDisplacer `weight` on an HAnimSegment or HAnimSite | Morph targets on each mesh the Segment or Site displaces (a geometry using its `coord`): one with no displacement, then one per displacer at weight 1, with weights `[1 − Σw, w₁ … wₙ]`. Positions are linear in the weights, so this is exact. As with coordinate morphs, a mesh takes one set of targets: the first TimeSensor driving a Segment's or Site's displacers is exported, and a geometry already morphed by a coordinate interpolator is skipped |
| CoordinateInterpolator, CoordinateInterpolator2D or NormalInterpolator routed to a node in a shape's geometry (a `Coordinate`, `TextureCoordinate` or `Normal`, or an MFVec3f/MFVec2f field of the geometry itself such as `Extrusion.spine` or `crossSection`) | Morph targets: the geometry is re-tessellated once per key (twice at a jump), each tessellation stored as `POSITION`/`NORMAL`/`TEXCOORD_n` differences from the exported mesh, and a `weights` channel steps one-hot through them. Every shape using the geometry gets the channel |
| PositionInterpolator2D or SplinePositionInterpolator2D routed to a `TextureTransform`'s `translation`, `center` or `scale`; ScalarInterpolator or SplineScalarInterpolator routed to its `rotation` (directly on the appearance or inside a MultiTextureTransform) | Morph targets on the geometry of every shape using it, with the transform baked into each target's `TEXCOORD_n` as the extractor bakes the static one. Sampled 8 steps per key interval, since texture coordinates are not linear in rotation or in several fields at once |

Animated properties (`KHR_animation_pointer`):

| X3D field | glTF property |
|---|---|
| `Material.diffuseColor`, `PhysicalMaterial.baseColor`, the `emissiveColor` of an unlit surface | `baseColorFactor` RGB |
| `transparency` (any material) | `baseColorFactor` alpha (1 − transparency); the material is written with `alphaMode` BLEND unless the Appearance says OPAQUE or MASK. Colour and transparency in one animation share one VEC4 channel |
| `emissiveColor` of a lit material | `emissiveFactor` (written even when black) |
| `PhysicalMaterial.metallic` / `roughness` | `metallicFactor` / `roughnessFactor` |
| `Material.shininess` | `roughnessFactor` through the static mapping, sampled 8 steps per interval |
| A light's `color` / `intensity`; a PointLight's or SpotLight's `radius` | `KHR_lights_punctual` `color` / `intensity` / `range` |
| `SpotLight.beamWidth` / `cutOffAngle` | `spot.innerConeAngle` and `spot.outerConeAngle`, clamped together so inner < outer ≤ π/2 |
| `Viewpoint.fieldOfView`, `GeoViewpoint.fieldOfView` | `perspective.yfov` |

- A material an animation drives is written as glTF materials of its own, so
  its channel moves no other shape. A colour channel aimed at a shape whose
  per-vertex colours replace the material colour is skipped and counted.
- Most viewers do not load `KHR_animation_pointer`; they show the static
  values, which are the values at export time. It is listed in
  `extensionsUsed`, not `extensionsRequired`.

- Each Transform that an animation targets becomes glTF nodes, once per
  placement (a USE'd Transform under two parents gives two node chains and two
  channels on one sampler).
- X3D composes `T·C·R·SR·S·SR⁻¹·C⁻¹` where glTF has only `T·R·S`, so the
  Transform is written as `{translation T+C, rotation R, scale S}` with a
  child `{translation −C}` when it has a `center`, or as three nodes `{T+C,
  R}` → `{rotation SR, scale S}` → `{translation SR⁻¹(−C), rotation SR⁻¹}`
  when it has a `scaleOrientation`.
- Translation keys have the centre added.
- The writer combines static Transforms above, between and below animated
  nodes. Each combined transform uses one `matrix` when possible. If the
  combination introduces shear, the writer splits it across two nodes
  whose product preserves the shape's `RenderItem::worldTransform` at export.
- A repeated `key` (an X3D jump) is nudged forward by one float step, because
  glTF sample times must strictly increase.
- Lights and viewpoints below an animated Transform move with it.
  Static content uses world-space transforms at the scene root or below an
  identity LocalFog scope node.
- An animated `center` or `scaleOrientation` gets its helper nodes even when
  it is zero at export time. Between samples, the tail translation
  `SR⁻¹(−C)` is linear while the true value turns with `SR`, so it is sampled
  8 steps per interval: exact at every sample, within about 1% of the
  Transform's size between them for a 1.2 radian sweep.
- When a field and the property it shares a glTF value with (a translation
  and a centre, a colour and a transparency, the two cone angles) are
  animated by different TimeSensors, each animation writes the shared value
  with the other field at its export-time value.
- Morph targets: between keys glTF blends the two neighbouring
  tessellations linearly, which equals X3D's interpolation for coordinates
  and texture coordinates. Normals are blended linearly where X3D
  interpolates them on the sphere, and normals the runtime generates from
  the coordinates are blended rather than regenerated, so shading between
  keys is approximate (exact at every key).
- glTF gives a mesh one set of morph targets, so when interpolators on two
  TimeSensors drive one geometry, the first TimeSensor's routes are exported
  and the others are counted in `skippedAnimationRoutes`. So are the routes
  to a geometry whose tessellation has a different vertex count at some key,
  since morph targets must match the mesh vertex for vertex.
- Joint displacers: X3D adds `weight · C_owner · displacement` after
  skinning, and glTF adds a morph target before it. The target is stored as
  `B_owner · displacement`, so a vertex the owning joint fully weights moves
  exactly. A vertex shared with other joints is exact in the bind pose and
  drifts as the joints weighting it turn apart; glTF has no post-skin offset
  to express it exactly.
- The viewer skins normals from the bind normals; the runtime uses the
  inverse transpose of each palette matrix, which differs only under
  non-uniform joint scale.
- Morph targets are raw tessellations; the writer bakes each placement's
  TextureTransform into their texture coordinates, so a coordinate
  animation keeps the shape's TextureTransform, and two placements of one
  geometry under different appearances get separate glTF meshes.
- A morphed mesh stores one full-size target per key (two at a jump; nine
  per interval for a TextureTransform), so the file grows with keys ×
  vertices.
- ROUTEs inside PROTO instances and loaded Inlines are exported with those of
  the scene, and a ROUTE to an interface field follows its `IS` connections.
- An interpolator with no ROUTE to its `set_fraction` is given one second.
- Not exported: NurbsSurfaceInterpolator (driven by a 2D fraction, not a
  TimeSensor); chains through other nodes (sequencers, Scripts,
  EaseInEaseOut, followers), including an interpolator that only such a node
  drives; and fields with no glTF property, such as
  `specularColor`, `ambientIntensity` and `attenuation`.
- An HAnimMotion that is disabled or has no complete frame is counted in
  `skippedMotions`.
- Dropped interpolator routes are counted in `skippedAnimationRoutes`, and a
  channel whose target was not written (a Transform with nothing exported
  under it, a material on no exported shape, a light that is off) in
  `skippedAnimationChannels`.
- A shape hidden by a zero scale is written only when an exported animation
  drives that `scale`. The animated node then holds the zero, and the nodes below
  it are placed as if each zero were 1. A zero scale on a GeoTransform or another
  geographic frame still drops the shape.
- glTF has no loop flag, so `TimeSensor.loop` is left to the viewer.

## Approximations

- X3D light `intensity` is a unitless factor and is written
  unchanged as glTF intensity (lux or candela), so absolute brightness will
  not match a physically based viewer; `ambientIntensity`, the `attenuation`
  coefficients and light scoping (`global=FALSE`) have no glTF equivalent and
  are dropped.
- X3D `fieldOfView` spans the smaller viewport dimension and is written as
  `yfov`, which is the same angle for a landscape viewport.
- An OrthoViewpoint's off-centre extent is centred.
- Colours of lit materials are copied as authored with no sRGB/linear conversion.
- `emissiveFactor` is the authored `emissiveColor`, so an `emissiveTexture`
  under the default black shows nothing, as in X3D.

## Related

- [Extraction pipeline](extract.md)
- [CLI suite](cli-suite.md)
