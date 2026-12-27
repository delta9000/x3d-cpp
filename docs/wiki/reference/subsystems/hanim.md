---
title: H-Anim
summary: HAnim 2.0 skeleton validation, joint limits, motion and pose playback, and skin deformation.
tags: [subsystem, hanim, skinning, motion, extraction]
updated: 2026-12-25
related:
  - ../../explanation/decisions/0055-hanim-skinning-descriptor.md
  - extract.md
  - ../../tutorials/learn-x3d/11-characters.md
---

# H-Anim

X3D §26 delegates H-Anim semantics to ISO/IEC 19774. HAnimHumanoid and
HAnimJoint are transforms, so rigid Segment geometry follows the skeleton
through ordinary transform propagation. The skin descriptor is defined in
[ADR-0055](../../explanation/decisions/0055-hanim-skinning-descriptor.md).

## Standard names and levels of articulation

`sdk::standardJointNames()`, `standardSegmentNames()`, and
`standardSiteNames()` return read-only tables from the HAnim 2.0 Architecture
hierarchy and feature points. Each entry gives the canonical name, its parent
in the full hierarchy, and the first level of articulation (LOA) that includes
it. [ISO/IEC 19774-1](https://www.web3d.org/documents/specifications/19774/V2.0/Architecture/concepts.html#Hierarchy)

| Table | Entries | Standard name example |
|---|---:|---|
| Joint | 146 | `l_knee`, parent `l_hip`, first at LOA 1 |
| Segment | 146 | `l_calf`, parent `l_knee`, first at LOA 1 |
| Site | 118 feature points | `skull_vertex`, parent `skull`. Append `_pt`, `_tip`, or `_view` to form a Site name. |

`sdk::validateHAnim(humanoid)` returns typed `HAnimDiagnostic` entries. The
SDK checks the skeleton and the `joints`, `segments`, `sites`, and
`viewpoints` references. Each distinct joint object contributes its name once.
The validator checks each placement of a shared joint. It accepts a standard
name prefixed with the humanoid’s name and an underscore, such as
`Nancy_l_knee` for the humanoid `Nancy`. Name and placement diagnostics retain
the authored spelling.

| `loa` | Required joints in `skeleton` |
|---|---:|
| `-1` | Unspecified |
| `0` | 1 (`humanoid_root`) |
| `1` | 18 |
| `2` | 71 |
| `3` | 94 |
| `4` | 146 |

A required joint must be reachable through `skeleton`. A standard joint's
nearest joint ancestor must match the table. The expected ancestor skips
absent joints whose minimum LOA exceeds both the declared LOA and the child's
minimum LOA. Sites and Segments can lie between joint ancestors.

A name outside the tables is a warning; a duplicate joint name, an invalid LOA,
a missing required joint and an unexpected parent are errors. In X3D 3.x the
checks apply to humanoids that select HAnim 2.x explicitly. See
[Validation](validation.md#diagnostics).

## Joint rotation limits

Joint limits and stiffness are application hints (§26.3.3). Transform
propagation and skin poses apply the joint's `rotation` as written. A
host can use the SDK inverse-kinematics solver below to compute a
constrained rotation and write that result to the joint.

| Field | Behaviour |
|---|---|
| `llimit`, `ulimit` | Lower and upper bounds in radians, ordered X, Y, Z. Each empty array means a zero triplet. The IK solver treats a `0`..`0` pair as a free axis. An equal nonzero pair locks the axis at that angle. For other finite pairs with lower ≤ upper, the solver clamps to the nearest endpoint on the circle. |
| `limitOrientation` | Maps the limit frame into the joint frame. The IK solver decomposes the local rotation as `Rz · Ry · Rx`, applies the bounds, and converts back. A nonfinite frame leaves the authored rotation in effect. A pure Y rotation keeps its full signed angle. Other rotations use the principal Euler angles, with X set to zero at gimbal lock. |
| `stiffness` | Weights inverse kinematics. An empty array means a zero triplet. |

The next solver call reads changes to these fields. Authored angles use
the document's angle unit. Runtime writes use radians.

## Mass properties

`hanim::massProperties` combines HAnimSegment `mass`, `centerOfMass` and
`momentsOfInertia` (§26.3.4) for a list of segments and their world frames;
`hanim::humanoidMassProperties(ctx, humanoid)` does so for a humanoid's
`segments` list, each placed by its nearest transform ancestor. The result is
the total mass, the world centre of mass and the inertia tensor about it in
world axes (each segment's tensor rotated into world axes, plus the
parallel-axis term). Segments with a non-positive or non-finite mass are
skipped, and a `momentsOfInertia` without nine finite values counts as zero.
A host's physics or balance code reads these; the runtime does not simulate
humanoid dynamics.

## Inverse kinematics

`hanim::solveJointChainIK` (`runtime/hanim/HAnimIK.hpp`, in `x3d/sdk.hpp`) is
a cyclic coordinate descent solver the host calls when it wants a chain to
reach a point. It reads the joints and returns rotations; the host writes them
to each joint's `rotation`, root first.

| Input | Meaning |
|---|---|
| `chain` | HAnimJoints from the chain root to its tip, each the parent of the next. A non-joint entry is returned unchanged. |
| `effector` | The reaching point in the tip joint's frame, for example an HAnimSite's translation. |
| `parentWorld` | The world frame above the first joint. |
| `target` | The world point to reach. |
| `IkOptions` | `iterations` (sweeps, capped at 256) and `tolerance` (stop distance). |

The overload `solveJointChainIK(ctx, chain, effector, target, options)` takes
`parentWorld` from the scene: the first joint's first-path world transform
without its own local transform. The C ABI's `x3d_session_hanim_ik` calls it.

Each step turns one joint about its `center` towards the target. The step's
rotation vector, in the joint's `limitOrientation` frame, is scaled per axis
by `1 - stiffness` (each value clamped to 0..1; missing values are 0), so a
stiffness of 1 locks that axis and 0 leaves it free. `llimit`/`ulimit` then
clamp the result as above.

## Order within a tick

1. `HAnimMotionSystem`, `HAnimPoseSystem` and ROUTEs set joint `rotation` / `translation` (poses also `scale`).
2. Transforms propagate.
3. Extraction publishes the skin binding and pose version on `delta()` / `fullSnapshot()`.
4. A consumer skins: on the GPU from the descriptor, or on the CPU with
   `deformedMesh()`. Humanoid displacers apply to the bind mesh before
   skinning; Joint displacers apply after skinning.

Segment and Site displacers apply to their Segment's or Site's own mesh when it
is built, before placement.

## Binding and pose

`runtime/hanim/HAnimSkin.hpp` declares the skinning contract.
`HAnimSkinImpl.cpp` implements it, and `HAnimSkinImpl.hpp` declares the
deformation helpers used by mesh extraction.

`compileBinding()` builds an immutable `SkinBinding` for one HAnimHumanoid:

- Joint order. Palette order is `HAnimHumanoid.joints` with repeats removed,
  followed by any skeleton-reachable joint with skin weights that the list
  omits.
- Influences. All valid vertex influences are kept in CSR form (never
  capped at four), and those of one vertex add to 1. Malformed list lengths,
  indices and weight sums are recorded in `diagnostics`.
- Weight sums. A joint moves a vertex by the factor of its weight (19774-1
  §4.4), so what weights that add to less than 1 leave of a vertex stays at
  its bind position: a lone weight of 0.5 moves it half way. That share is a
  last influence of the rest entry, an identity matrix that `hasRest` adds
  after the joints' palette entries, so a GPU skinner needs no extra case.
  Weights that add to more than 1 are divided by their sum. A sum within 1e-5
  of 1 counts as 1. The standard gives no formula for either case.
- Bind pose. Authored `skinBindingCoords` / `skinBindingNormals` replace the
  skin source arrays; `Coordinate` and `CoordinateDouble` are both accepted.
  Geometry that uses `skinCoord` gets its points and generated normals from
  `skinBindingCoords` whether it appears directly in `skin` or inside a Shape.
  `jointBindingPositions` / `Rotations` / `Scales` replace each joint's own
  translation, rotation and scale in the binding pose (19774-1 §6.2), associated
  by position in the `joints` list; a single value applies to every joint. The
  joint keeps its `center` and `scaleOrientation`, and its bind matrix composes
  down the skeleton from its parents' bind matrices. Without these fields every
  inverse bind matrix is the identity: the v1 and BASIC rest pose.

`evaluatePose()` walks the skeleton and composes the same local matrices as
`TransformSystem`, excluding the humanoid's own transform, so everything stays
humanoid-local. The palette is `C_j · B_j⁻¹` per joint, then the rest entry if
the binding has one. Displacer weights are read at
evaluation time.

## Deformation

`deform()` is the reference CPU skinner and the single implementation of the
math:

- Every weighted source position is blended through the palette. An
  unweighted position keeps its bind value.
- Authored normals are blended by each palette matrix's inverse-transpose 3×3,
  then normalized.
- Joint displacements are added after skinning, rotated by the owning joint's
  3×3.
- A displacer whose weight is zero is skipped.
- The blend uses the compiler's four-float vector type on SSE, NEON and Wasm
  SIMD targets, and scalars elsewhere. Both add the same products in the same
  order, so the result is the same bit for bit.

The SDK never writes deformed values into `skinCoord.point`.

## Displacers

A Joint displacer is part of the binding. Its `weight` is pose state: a
weight change reports a pose update and does not recompile the binding.

- A Humanoid displacer (X3D 4.1 `HAnimHumanoid.displacers`) is part of the
  binding too, with `JointDisplacer::joint == kHumanoid`. Its offsets are in
  `skinCoord`'s own space and are added to the bind positions before skinning,
  so the joints carry them like a glTF morph target; glTF export writes them
  as morph targets unchanged.
- A Segment displacer offsets points of its Segment's own `coord`, in Segment
  coordinates. An X3D 4.1 Site displacer does the same with the Site's
  `coord` (`displaceCoordOwnerPoints` in `runtime/geometry/CoordDisplacers.hpp`).
- When the extractor builds a mesh under an HAnimSegment or HAnimSite, it
  passes the nearest enclosing one in `MeshBuildOptions::hanimCoordOwner`;
  only a geometry using that node's `coord` is displaced: the mesh builder
  calls `displaceCoordOwnerPoints(owner, coord, points)`.
- The authored Coordinate is not modified and no `point_changed` is emitted.
- A weight or displacement edit rebuilds only those meshes through
  `updatedGeometry`.
- Displaced meshes are cached per (geometry, Segment), and each placement
  finds its Segment from its own path.
- A geometry under two Segments that share one Coordinate therefore gets each
  Segment's displacement, and `delta()` and `fullSnapshot()` agree.
- Undisplaced geometry stays shared.
- Picks, avatar collision and pick sensors meet the displaced points of the
  placement they reach. Humanoid and Joint displacers belong to the skin, which
  picks do not deform.

## Sites

HAnimSite is a transform: its `translation`, `rotation`, `scale`,
`scaleOrientation` and `center` place its children, like HAnimJoint.

## Extraction

The skin is emitted once, from `HAnimHumanoid.skin`: Shapes, or geometry nodes
placed there directly (§26.3.2). The `joints`, `segments`, `sites` and
`viewpoints` fields are references and add no visual placements.

Each skin item carries `RenderItem::SkinDesc`:

- the shared `SkinBinding`;
- a pose version.

The shared `item.mesh` carries each expanded corner's `sourceCoordIndex` and
`sourceNormalIndex` remaps. CPU and GPU skinning read these arrays directly;
`SkinDesc` does not copy them per placement.

- Motion of a skeletal frame, including an HAnimSite above a joint, or a
  Joint-displacer weight change advances the version and lists the item in
  `RenderDelta::updatedSkinPose`.
- Pose-only changes retain the geometry ID, mesh, and binding, so a GPU
  consumer uploads only the palette.
- A negative or non-finite `skinCoordWeight` is reported as a binding
  diagnostic and its influence is left out.
- Binding edits recompile the binding: the humanoid's skin or binding fields,
  a joint's `skinCoordIndex`, `skinCoordWeight`, `center`, or
  `scaleOrientation`, a Joint-displacer's `coordIndex` or `displacements`, or
  the skeleton structure.
- CPU consumers call `SceneExtractor::deformedMesh(id)`.
- It evaluates the live pose, deforms the source coordinates and maps them to
  the expanded corners.
- Each corner's normal is its bind normal (the authored `skinNormal` /
  `skinBindingNormals` entry through the corner's normal index, else the
  normal the mesh builder generated for the bind pose; a geometry with a
  Normal node other than `skinNormal` keeps its own vectors) skinned through the
  palette's inverse transpose with the influences of the corner's source
  *coordinate*, so `normalIndex` may differ from `coordIndex`.
- On expanded meshes with one authored normal per coordinate and matching
  indices, the CPU blends each normal once alongside its position. For a
  cached mesh with generated normals, the extractor checks that all corners
  of each coordinate have bit-identical bind normals. If so, it stores those
  normals in source order with the mesh and uses the same pass. Rebuilding
  the mesh discards this mapping. Split normals still deform per corner.
- An authored X3D 4.1 `Tangent` is skinned the same way through the palette
  itself (tangents lie in the surface), keeping its `w` sign.
- The `cpu_raster` example draws skins this way.
- `poc_renderer` skins on the GPU with the same math.
- It uploads each skin item's per-corner (offset, count) ranges and its
  uncapped (joint, weight) influences once, as a vertex attribute and a buffer
  texture.
- On `updatedSkinPose` it evaluates the pose and replaces only the palette
  buffer; the vertex shaders blend positions and inverse-transpose normals.
- Only skins with Joint displacers use `deformedMesh()` instead, refreshing
  their mesh on pose updates.
- `SceneExtractor::skinStream(id)` and `skinFrame(id)` split what
  `deformedMesh()` computes into the part fixed by the mesh and binding (each
  corner's source and the normal it skins) and the part each pose changes
  (the palette, its inverse transpose, displacer offsets per source and the
  deformed sources). `SceneExtractor.hpp` states the formula; the C ABI
  reaches both as `x3d_session_item_skin` and `x3d_session_item_skin_pose`.
- The WebGPU renderer in `examples/web` and the native wgpu host in
  `examples/wgpu_host` skin on the GPU from them with the same `skin` shader
  module: a compute pass rewrites the positions and normals in the
  placement's vertex buffer at each pose, and only the pose arrays are
  uploaded per frame. A skin without bind positions falls back to
  `x3d_session_item_deformed_mesh`.

Both renderers flip the front face under a negative-determinant world
transform (`ccw` XOR reflection). Leif and Lily use `ccw=false` under the
humanoid scale `1 1 -1`.

## Motion

`attachStandardRuntime` registers `HAnimMotionSystem` to play each motion in
`HAnimHumanoid.motions`. The system is declared in
`runtime/hanim/HAnimMotionSystem.hpp` and implemented in `HAnimMotionSystem.cpp`.

Motions list. `HAnimHumanoid.motions` is `[in,out]`. When it changes, the
system re-syncs on the next tick: new motions start, removed ones stop, and
motions still referenced keep their playback state.

Gating. Playback needs both the humanoid's `motionsEnabled` entry and the
motion's `enabled` field; an absent `motionsEnabled` entry means enabled.

Channels. Joint names resolve against the humanoid's joints, including
those in the skeleton hierarchy. If distinct joints share a name, that
name's groups consume their frame values without binding a joint.
`HAnimMotionSystem::decode` reports the name in `Group::ambiguousJointName`.

- `channels` gives, for each name in `joints`, a count followed by that many
  transform names. Commas and spaces both separate tokens.
- An `IGNORED` group still consumes its values.
- `channelsEnabled` indexes the flattened channel list; absent entries mean
  enabled.
- `values` is indexed by frame, then group, then channel.
- The runtime reads `Xrotation`, `Yrotation`, and `Zrotation` in degrees.
  They compose in listed order into one
  axis-angle joint rotation, in radians.
- `Xposition`, `Yposition`, and `Zposition` set the named translation
  components. Other channel tokens consume a value without changing the joint.

Joint changes are posted through the event context, so ROUTEs and dirty
tracking see them before transform propagation.

Frame control.

- `frameDuration` sets the frame interval.
- `frameIncrement` sets direction and stride; zero pauses automatic advance.
- Live `frameIndex` writes clamp to the available frames before field readback
  and ROUTE delivery. Negative selections become zero. Motion with an omitted
  `frameIndex` begins at `startFrame`.
- `startFrame` and `endFrame` bound playback. An omitted `endFrame` tracks
  the last frame. An explicit zero sets the boundary at the first frame.
  With samples available, live endpoint writes and changes to the sample count
  keep both endpoints in range.
- A true `next` steps toward `endFrame`, and a true `previous` steps toward
  `startFrame`. Each wraps at its destination, including on descending ranges.
- Automatic playback stops at the boundary unless `loop` is true.

The motion derives `frameCount` from complete channel groups, including
when it is unattached. During playback it emits `cycleTime` and cumulative `elapsedTime`.
Each joint holds its pose for one frame interval. If a tick spans several
intervals, playback publishes the pose at that tick and the start time of
the most recent cycle it crossed.

The layout and frame rules are public statics that playback itself uses:
`decode` resolves `joints`/`channels` against a humanoid, `poseAt` gives the
joint values of one frame, `frameRange` the `[startFrame, endFrame]` range,
and `motionEnabled` the gating. [glTF export](gltf-export.md) reads motions
through them.

See the [BVH field mapping](asset-import.md#bvh) and the
[glTF identity properties](gltf-export.md#hanim-identity).

The channel and control rules follow the
[ISO/IEC 19774-2 v2.1 working draft §6.3–6.4](https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19774/ISO-IEC19774-2/ISO-IEC19774-2v2.1/ISO-IEC19774-2v2.1-WD/MotionDataAnimation/MotionNodes.html).
Euler units follow
[ISO/IEC 19774-2 §5.2.3–5.2.4](https://www.web3d.org/documents/specifications/19774-2/V2.0/MotionDataAnimation/AnimationUsingInterpolators.html).

## Poses

`HAnimPoseSystem` (`runtime/hanim/HAnimPoseSystem.hpp`, registered by
`attachStandardRuntime`) runs the X3D 4.1 HAnimPose nodes in an
HAnimHumanoid's `poses` and `children` fields (the 4.1 draft types both
`[HAnimPose]`; the extractor renders neither). A pose in both runs once. The draft standard defers
the field semantics to ISO/IEC 19774; the behaviour follows the object
model's field descriptions.

| Field | Behaviour |
|---|---|
| `children` | The pose's HAnimJoint tree. Each joint drives the skeleton joint with the same name (`HAnimMotionSystem::jointsByName`); a name two skeleton joints share drives neither. A pose joint sets `translation`, `rotation` and `scale`. |
| `commencePose` | TRUE starts a transition now. |
| `set_startTime` | Starts a transition at that time, or now when it has passed. |
| `transitionDuration` | A transition blends from each joint's values at its start to the pose (rotation by slerp) over this many seconds; 0 sets the pose at once. |
| `isActive` | TRUE when a transition starts, FALSE when it ends or stops. |
| `set_fraction` | SFFloat (a UOM erratum: the UOM says SFTime, the draft SFFloat). Blends from the joints' values when the first fraction arrived (0) to the pose (1); a TimeSensor's `fraction_changed` routes to it. |
| `resetAllJoints` | TRUE returns every skeleton joint to the binding pose: translation 0, rotation and scaleOrientation identity, scale 1. |
| `enabled` | FALSE ignores the inputs and stops a running transition. |
| `loa` | -1 applies every pose joint; otherwise only joints whose standard name's level of articulation is at most `loa`. The name may carry the humanoid's name as a prefix, as in `bob_l_knee`. |

Starting a pose (by any input) stops the other poses of the same humanoid.
When either list changes, the system re-syncs on the next tick.

These X3D 4.1 fields are typed and round-trip, and the runtime does not act on
them: `HAnimJoint.minAngle` and `maxAngle` (the draft calls them informational),
`HAnimSite.meshVertexIndex` and `HAnimSite.purpose`.

## Conformance

See the [findings register](https://github.com/delta9000/x3d-cpp/blob/main/docs/conformance/findings.yaml) for conformance status.

## Related

- [Extraction pipeline](extract.md)
- [Lesson 11: Characters with H-Anim](../../tutorials/learn-x3d/11-characters.md): a skinned walker and an editable humanoid in the browser
