---
title: Behaviour models
summary: The scenes the behaviour spec models drive for sensors, interpolators, binding, Scripts, physics, sound, DIS and volumes, and the inputs they leave open.
tags: [reference, testing, conformance, spec-models]
updated: 2026-12-25
related:
  - index.md
  - rules.md
  - ../scene-suite.md
---

# Behaviour models

A behaviour model predicts the events a node sends and the values it stores,
tick by tick, and `scripts/spec_oracle.py` compares them with what
`x3d_scene_run` reports. The harness, commands and report format are on
[Spec models](index.md). [Spec model rules](rules.md#behaviour-models) lists
every behaviour module with the scene it builds, its models and their rules;
this page adds the scenes that need more than a module summary and the inputs
no model generates.

## HAnim

`HAnimRig` follows a humanoid with two nested joints, a skeletal segment,
and a landmark outside the joint hierarchy. It compares the local
deformed bounds of a triangle, the world bounds after the pose, and the
positions of the segment and the landmark. A coordinate edit and two
overlapping displacers with signed weights exercise base-coordinate
changes during animation.

`HAnimMotion` checks frame count and indexed translation channels in two
named joints. It varies the node and humanoid enable flags, channel
masking, frame direction, looping, and stepping a paused motion with
`next` or `previous`. It checks the published elapsed time when a new
automatic frame is displayed. The standard defines the elapsed value
and leaves event frequency unspecified.

`HAnimSkin` compares every corner of a deformed skin: positions, normals and
tangents, for authored, indexed, binding-pose and generated normals.

`HAnimAttachment` compares the world position and bounds of a shape in an
HAnimSegment and of one in an HAnimSite inside it, under random humanoid and site
transforms, while both transforms and both child lists change.

`HAnimReference` adds the fields that describe a figure for tools: the reference
lists, joint limits, stiffness and `skeletalConfiguration` leave the figure as it
is, and a site draws its own mesh.

## Sound

`AudioClipTimeline` generates a single-channel uncompressed PCM wave at
8 kHz. It checks the unpitched duration event, pitch acceptance while
inactive and rejection during playback, finite and looping cycles, explicit
stop, and pause and resume transitions. `AudioGraphActivation` checks timed
oscillator activation and routing to a processor and terminal destination.
Both enable the offline audio backend in the runner. `AudioNodeTimeline` runs the
twelve other time-dependent audio nodes with random start, stop, pause and
resume times, set in the file and by events, and checks `isActive`, `isPaused`,
`elapsedTime` and the stored times. `AudioCounts` checks each `channelCount` and
the `bufferLength` and `bufferDuration` of an authored buffer.

The signal models compare the 64 rendered frames of a tick with samples computed
from the formulas of the W3C Web Audio API, to which the clause refers.

| Model | Checks |
|---|---|
| `BiquadFilterSignal` | The eight filter types, `detune`, a disabled filter |
| `ProcessorSignal` | Delay and its tail, WaveShaper, Convolver, Gain |
| `CompressorSignal` | Threshold, ratio, knee, attack, release and `reduction` |
| `OscillatorSignal` | Built-in and PeriodicWave waveforms, `detune`, a PeriodicWave put in at run time |
| `BufferPlayback` | Rate, `detune`, loop bounds and the end of the buffer |
| `BufferLoopChange` | `loop`, `loopStart` and `loopEnd` changed ahead of the playhead |
| `OversampledTone` | A harmonic above half the sample rate, folded back at `NONE` and removed at `2X` and `4X` |
| `ChannelSignal` | Speaker and discrete mixing, splitting, merging and selection |
| `DownmixSignal` | Quad and 5.1 mixed to stereo and mono at a destination, a processor and a merger |
| `ProcessorMixSignal` | The mixing of two inputs under each `channelCountMode` and `channelInterpretation`, at all seven processors |
| `DisabledNodeSignal` | The bypass of each disabled processor and ChannelSelector, and the silence of a disabled source |
| `StoppedProcessorSignal` | A processor's `stopTime`, its `tailTime` and the silence after it, at all seven processors |
| `AnalyserSignal` | The four data arrays: window, transform, decibels, smoothing, mono mix, a new `fftSize`, a stopped node |
| `SpatialSoundSignal`, `SoundSignal` | Distance curves, cones, the Sound ellipsoids and panning, for one to six channels, with an upright, pitched or rolled listener and with `location`, `direction` and the ellipsoids changed during the run |
| `DopplerSignal` | The pitch of a tone and of a ramp while the source, the listener or both move, level or up and down |
| `HrtfSignal` | The time between the ears, the sharper onset at the nearer ear, the level both settle on |

These models check what enters the audio graph, on constant signals.

| Model | Checks |
|---|---|
| `<Node>Children` | The `children` of an AudioDestination, StreamAudioDestination, Sound, SpatialSound and ChannelSplitter, replaced at run time |
| `LiveInput` | StreamAudioSource and MicrophoneSource devices, present or not, played into an AudioDestination and a StreamAudioDestination, with the gain and channel count of each, the `mediaDeviceID` of the destination and the `streamIdentifier` of source and destination |
| `MovieSound` | A Sound whose `source` changes from one MovieTexture to another, with the `gain` of each |
| `VoiceLimit` | Which emitters play by `priority` when there are more than the browser has voices for |
| `ListenerSwitch` | A ListenerPointSource switched on and off, and its `gain` |
| `AudioClipFile`, `BufferAudioSourceFile` | The file played after `url`, `load`, `gain` and `enabled` change, and the buffer's length and duration |

Five Sound scenes sample the audio graph with the same backend.
They check the focus-based Sound ellipsoid, the three SpatialSound distance
equations, the recommended one-voice priority algorithm, a ChannelSelector
feeding an enabled or disabled AudioDestination, and a panned 5.1 input. They exercise
basic gain and routing with stationary 8 kHz blocks. See [Scene suite](../scene-suite.md).

## Url media

| Models | Checks |
|---|---|
| `ImageTextureRefresh`, `ImageTexture3DRefresh`, `MovieTextureRefresh`, `AudioClipRefresh`, `BufferAudioSourceRefresh` | The ticks in which the node reads its file under `load`, `url`, `autoRefresh` and `autoRefreshTimeLimit`, and the next `url` entry when one is missing (§9.3.2) |
| `ImageTextureSizes`, `ImageTexture3DSizes` | `width`, `height`, `depth` and `colorDepth` of the loaded file |
| `InlineGeometryRefresh`, `ScriptReload` | The same for an InlineGeometry, and for a Script, whose program starts again with each file it reads |
| `RenderedOutput` | The image files a RenderedTexture with a `url` saves: when, how many and under which name |
| `MediaTimeline` | Start, stop, pause and resume of a looping MovieTexture and AudioClip |
| `MoviePicture` | The picture a movie shows while it plays forwards, backwards or at another speed, and after it ends; what it reports of itself (§18.4.2) |

The files are DDS images, PCM waves and the runner's own
[movie files](../scene-suite.md#runner-output).

## Statements and name scope

`ExternalPrototype` checks the observable field value of a loaded
`ExternProtoDeclare` by routing through its interface. A URL without a
fragment selects the library's first definition. A named fragment selects
that PROTO, and a missing first file falls through to the next URL
(§4.4.5.2–§4.4.5.3). The observation begins after three runner ticks under
the local loading reading. A value authored on the instance overrides the
implementation default.

`InlineLengthUnit` detects where a viewer-space pointer ray meets a box
inside an Inline. It checks translation in metres when no unit is
overridden and scales the translation by the Inline's own length conversion
factor when a UNIT is present (§4.3.6, §7.2.5.5).

`AnchorFragment` clicks a box inside an Anchor and checks the binding state
after the press and release. It checks an empty URL, a same-scene Viewpoint
fragment and a Viewpoint with the same DEF hidden inside a prototype
(§9.4.1, §4.4.7). The activation uses the runner's pointer and button input.
`AnchorLink` clicks an Anchor whose `url` leads out of the world and checks the
urls and the `parameter` the browser receives.

`GeoMetadataData` checks that a node which a GeoMetadata names in `data` is drawn
where the scene has it, and only there (§25.3.5).

The validation suite checks the PROFILE and COMPONENT declarations at the
document boundary (§7.2.5.2–§7.2.5.4).

## Grouping and views

`GroupingTree` builds a random tree of the eleven grouping node types, with boxes
as leaves. Events add, remove and replace children, set the Transform fields,
hide groups and choose children. It checks which boxes are drawn, their world
matrices, and the bounding boxes shown for `bboxDisplay` (§10.2.1–§10.4.4,
§23.4.1–§23.4.3).

The `<Node>Edits` models do the same for the children of CADAssembly, CADLayer,
CADPart, GeoLocation, GeoTransform, ScreenGroup, Viewport and LayoutLayer.

`ViewpointCamera` compares the camera the host is given with the bound
viewpoint: pose, `fieldOfView`, clipping distances and the offset the user
travelled, kept or reset by `retainUserOffsets` on the viewpoint or its
ViewpointGroup (§23.3.1, §23.4.4–§23.4.7). `ViewAllFraming` checks that
`viewAll` aims at the scene and holds its whole bounding box in view.
`GeoViewpointCamera` and `GeoViewpointFraming` do the same for a GeoViewpoint, in
random spatial reference frames, with the travel speed (§25.3.11).
`ViewpointJump` binds one viewpoint over another with `jump` TRUE or FALSE, and
unbinds it again. `ViewpointList` checks which viewpoints the list for the user
holds, by the `displayed`, `center` and `size` of nested ViewpointGroups.

`InlineRefresh` marks the content of an Inline and checks when `autoRefresh`
replaces it with a fresh copy, and that `autoRefreshTimeLimit` ends that
(§9.3.2). `LoadSensorEnabled` switches a LoadSensor on and off around loads.

## Rigid body physics

The models below run on the Jolt backend, 64 ticks a second, without gravity
unless the table says otherwise.

| Model | Checks |
|---|---|
| `HingeMotors` | A DoubleAxisHingeJoint motor brings its hinge's rate to the desired velocity, in the same sense, with body 1 a fixed body or the world |
| `MotorTorques` | A MotorJoint's torques on two spinning bodies: axis 1 fixed in the world, axis 2 carried by body 1, axis 3 by body 2 |
| `MassDensity` | The spin a torque gives a body whose `massDensityModel` is a Box, Sphere or Cone |
| `HingeLimitChange`, `SliderLimitChange` | A limit moved ahead of the body or past it, with `stopErrorCorrection` 0 and 1 |
| `BodyEdits` | A torque after a new `inertia` or `massDensityModel`, a body made free, a turn about a `centerOfMass` off the position |
| `Membership` | Bodies and SliderJoints put into the collection and taken out |
| `Suspension` | The anchor along `axis1` under a load, with `suspensionForce` 0 and above |
| `ColliderPlacement` | Where a solid in a CollidableShape in a CollidableOffset lies on a turned body, by what it touches |
| `ColliderSwitches` | `enabled` at each level from collidable to sensor, and `useGeometry` |
| `ContactValues` | Normal, position, depth and response parameters of the Contact a CollisionSensor sends, and the bodies and collidables it names, read by a Script |
| `BallBodies`, `SingleAxisHingeBodies`, `DoubleAxisHingeBodies`, `UniversalBodies`, `SliderBodies` | A joint given a new `body1` or `body2` while the scene runs |
| `BallPendulum`, `SingleAxisHingePendulum`, `UniversalPendulum`, `DoubleAxisHingePendulum` | A small body on a lever of 1 to 6 m swings under gravity as a compound pendulum, at the collection's default settings |
| `SliderStops`, `HingeStopChange` | `stopBounce` at a slider's stop; axis 1 limits of a DoubleAxisHingeJoint moved past the body, with `stop1ErrorCorrection` 0 and 1 |
| `SuspensionCorrection` | Of two suspensions under one load, the one with the larger `suspensionErrorCorrection` gives way less |
| `MotorStops`, `UniversalStops` | The stop fields of joints without angle limits change nothing |
| `FastSpin` | The turn of a fast body with `useFiniteRotation` on and off |
| `Sleep` | The speed and time thresholds that disable a slow body, set on the body or on the collection |
| `OverlapCorrection` | How far and how fast overlapping bodies are moved apart, under `errorCorrection` and `maxCorrectionSpeed` |
| `LateCollidable`, `ColliderLink` | A collidable added to or taken out of a running collision; the bounce a `collider` gives |

## DIS

The four PDU mode models drive each of the three network modes with both
intervals set to zero. They observe the stored flags and the events sent
on transitions (§28.2.3). Initialization is checked at the end of the
first tick. An unchanged flag may be published again. The models use no
network messages, so the sensor stays inactive.

`EspduPose` uses a pointer ray to verify the position of a box before and
after a local write to a standalone `EspduTransform.translation`
(§28.3.3).

The network models connect the runner to an in-process network, deliver PDUs as
a remote host would, and compare every PDU the scene sends.

| Model | Checks |
|---|---|
| `EntityWriter` | The PDUs of an EspduTransform that owns its entity: which, when, and every field |
| `EntityReader` | The fields and drawn position of a remote entity, with dead reckoning by algorithms 1 to 9 |
| `EntityArrivals` | The entities a DISEntityManager adds and removes, their models and places |
| `MappedModelRefresh` | When the file of a DISEntityTypeMapping is read, by its `load`, `url`, `autoRefresh` and `autoRefreshTimeLimit` |
| `ManagedEntity` | Every field of the node a DISEntityManager sends for a new entity, read by a Script |
| `LateReader` | A node that becomes a reader on an address and port that another node reads already |
| `GeocentricWriter`, `GeocentricReader`, `GeocentricArrivals` | The same with `geoCoords` in a random spatial reference frame (§25.2.3), written while a writer runs, and with managed entities anywhere on the globe |
| `TransmitterRadio`, `ReceiverRadio`, `SignalRadio` | Both directions of each radio PDU |
| `EntityChannelWriter`, `EntityChannelReader` and the same for `Receiver`, `Signal` and `Transmitter` | The address, port, relay and RTP header a node sends with and hears on, and `enabled`, while they change |
| `EntityPlacement`, `ReceiverPlacement`, `SignalPlacement`, `TransmitterPlacement` | Where the node is drawn, or the placement the host is given for a radio node, with and without `geoCoords` |

## Volume placement

`VolumePlacement`, `IsoSurfacePlacement` and `SegmentedPlacement`
compare the local box centred on the origin with the world bounds under a
scaled and translated parent. They repeat the observation after resizing,
hiding and restoring the node (§10.3.1, §41.2.2.1, §41.3.2).

## Shaders and lights

`ShaderEvents` lists a ComposedShader, a ProgramShader and a PackagedShader in one
Appearance. It checks which one the shape is drawn with, and `isSelected`,
`isValid` and the uniforms while `activate`, sources and author fields change
(§31.2.2.3, §31.3.2). `EnvironmentLightShadow` checks the shadow fields of an
EnvironmentLight as the host reads them.

`ParticleDrawing` compares the mesh of a ParticleSystem's sprites and geometries:
texture coordinates by age under `texCoordKey`, the material and `castShadow`.

## Not modelled

| Model | Left open |
|---|---|
| Linear and spline interpolators | Key and key value counts that do not correspond; a fraction in the same tick as a new key list |
| OrientationInterpolator | Key orientations within 0.2 rad of a half turn apart, which have no shortest path |
| Text | Natural glyph metrics, the vertical origin offset for horizontal minor FIRST, script- or language-specific shaping, and whether non-default lengths or maxExtent produce bounds events |
| Particles | The specific random samples, steady emission counts and timing, the exact expiry frame, and activity transition timing when a steady emitter is switched off. Sample predicates open when no particle is observable. |
| ColorInterpolator | Key colours with hues more than 0.4 of the circle apart |
| NormalInterpolator | Key normals more than about 143 degrees apart |
| EaseInEaseOut | Fractions outside the key range; fewer than two keys |
| Sequencers | The first fraction in the first interval; a fraction after `next` or `previous` that selects the same value |
| TimeSensor | `pauseTime` and `resumeTime` (in TimeSensorPause); `cycleInterval` changed while active; a `startTime` whose run is over when it is set; two inputs in one tick; the cycle outputs a sensor sends when it is activated in a later cycle (open) |
| Pointing sensors | Whether disabling a sensor under the pointer sends `isOver` FALSE; the over state of a sensor enabled under a still pointer until it moves; an event to the sensor in the tick of a pointer change; rays within 0.2% of a box edge; two presses or releases in one tick; geometry other than Box, or for TouchSensor also Sphere, Cone, Cylinder, IndexedFaceSet, triangle sets and ElevationGrid; smooth normals on a mesh; DEF/USE and tied sensors (in the scene suite) |
| TouchSensor | What disabling an active TouchSensor sends |
| Drag sensors | `trackPoint_changed` and the value at the press; a bearing that leaves the virtual geometry, grazes a sphere or cylinder within 5% of its radius, or lies within about 11 degrees of the tracking plane; whether `set_enabled` FALSE applies `autoOffset` |
| CylinderSensor | A press bearing within 0.02 rad of `diskAngle`; a press point or disk intersection within 0.05 of the axis; a press on the far side of its cylinder; a drag carried within 0.3 rad of a half turn |
| SphereSensor | A press point within 0.05 of the centre or on the far side of its sphere; a turn of more than about 162 degrees from the press point |
| Key device sensors | Enabling an enabled sensor; two inputs in one tick; several sensors enabled in the file; key auto-repeat |
| KeySensor | The release of a key pressed while the sensor was disabled; what the string terminator and deletion keys send |
| ProximitySensor | Whether disabling sends the pose; a line between two outside positions that crosses the box (it would enter and leave in one timestamp); a viewer within 0.02 of a face; viewer motion and an event to the sensor in one tick; DEF/USE instances, insertion and removal, LOOKAT and Viewpoint binds (in the scene suite) |
| GeoProximitySensor | As ProximitySensor; `rotateYUp`; an enclosing Transform; sensors without a GeoOrigin or more than a few metres from it |
| TransformSensor | A Box target partly in the box, or nearer to it than its rotated bounds reach (which bounds count is not stated); whether disabling sends the pose; targets other than a Transform holding a Box; DEF/USE sensors, insertion and removal |
| VisibilitySensor | A box neither well inside the view volume (its centre within 80% of half the field of view) nor wholly behind the viewer, since the view volume's width depends on the host's aspect ratio; near and far planes; DEF/USE sensors, insertion and removal |
| StringSensor | `isActive` for a terminator with no string begun, or for a character while `isActive` is already TRUE or after deletion emptied the string; deleting from an empty string; a string after its sensor was disabled, until a terminator |
| NURBS interpolators | Whether an order above 4 is refused; an order below 2, fewer control points than the order, a full-length knot vector that decreases or repeats a knot too often, more weights than control points; a `controlPoint` change at run time; a fraction in the same tick as a field change |
| NurbsOrientationInterpolator | A fraction on a knot where the curve is only C0, or where the derivative vanishes; the roll about the tangent |
| NurbsSurfaceInterpolator | `normal_changed` on a C0 knot line or where dS/du x dS/dv vanishes; `uDimension` x `vDimension` other than the number of control points |
| RigidBody | Time: each frame's interval or whole fixed steps that trail it (finding `CONF-RBP-STEP-CLOCK`); the velocity a fixed body reports; collisions, collidables and more than one body |
| Joints | Outputs in the first frame and in the frames around a stop's impact; which outputs come when `forceOutput` changes; how a body leaves a stop under `constantForceMix` above 0 (40% of cases set it to 0); motor outputs of a joint at rest; gravity, contacts, and `stopBounce` of joints other than SingleAxisHingeJoint and SliderJoint |
| MotorJoint, DoubleAxisHingeJoint motors | The angle and rate about an axis the torque does not turn (open); a body with unequal moments of inertia; torques on two axes at once; how far a suspension gives way; a motor against a stop or under `constantForceMix` above 0 |
| Binding stacks | Two inputs in one tick whose orders give different events; whether a node removed from the scene graph, which the host still references, stays in its stack; `bindTime` at load; content outside the LayerSet (layer 0) beside layers; Inline and PROTO candidates for the first bind |
| EventCascade | The value of an event whose orders differ (open, `order`); whether an input that comes after its node's outputs have sent their events changes the node's state (open, `drop-state`: the runtime's BooleanToggle flips and shows the new value, its ROUTEs keep the first); type-mismatched routes; routes added or deleted at run time; PROTO interface fields |
| ScriptEvents | `mustEvaluate` FALSE; Script outputs routed back into the script; shutdown(); `url` changes; Java scripts; two inputs whose orders give different values (open) |
| LodLevels | An empty `range`; distances within 10% of a range; nested LODs; viewer poses from a Viewpoint other than one at the origin |
| FlyNavigation | What a move does under EXAMINE, LOOKAT, EXPLORE, WALK or ANY (open); two axes at once; drags (yaw and pitch); terrain following; transitions between viewpoints |
| CollisionEvents | Whether an avatar resting against geometry still collides, and so when `isActive` FALSE comes (open); where the blocked avatar stops; contact within 0.15 of a step of the threshold; glancing contact at a box's edge; WALK; line and point geometry |
| ViewpointTransition | ANIMATE (open: browser-specific); `transitionComplete` at load (open); when a small sensor is entered during a LINEAR transition (open); unbinding back (the un-jump); transitions in a scaled frame; a bind during a transition |
| Metadata | MetadataSet values |
| GeoPositionInterpolator | `value_changed` under `rotateYUp` (open: the heading about +Y is not given); elevations above the WGS84 geoid; key values across the antimeridian or a UTM zone edge; points more than 2.5 degrees from the zone's central meridian; a UNIT statement for angles; `geoSystem` strings the clause does not list |
| Dampers | `tolerance` -1 (the browser chooses the end) and 0; a difference within 0.01% of the tolerance; `set_value` with `order` or `tau` 0; `set_destination` to the value already reached; `isActive` at a frame that ends one transition and starts another; whether the first frame of an initial transition sends `initialValue`; length changes in CoordinateDamper and TexCoordDamper2D |
| Chasers | A destination equal to the one set (open: whether a zero transition starts or prolongs one); `duration` 0; more than 1024 overlapping events; length changes in CoordinateChaser and TexCoordChaser2D |
| TimeSensorPause | Activation while the pause condition holds; a pause and a resume, an end of cycle and a pause, or a report and an input to the same field in one tick; `cycleTime` after a pause; `stopTime`, `enabled` and `cycleInterval` inputs |
| LinePickSensor | Whether an unchanged result is sent again (open); a segment end inside a box or within 0.1% of a face, a crossing within 0.1% of an edge; coplanar segments (in the scene suite); the points for sortOrder ANY; where a segment leaves a target under BOUNDS; several segments; targets other than Box and IndexedFaceSet |
| PointPickSensor | Whether an unchanged result is sent again (open); a point within 0.1% of a target face; the points for non-Box targets; non-uniform scale |
| PrimitivePickSensor, VolumePickSensor | A target sphere within 8% of its radius of touching a primitive, or a target vertex near a hull plane / edge overlap without a vertex inside (open); non-uniform scale; non-convex or non-manifold VolumePickSensor geometry |
| LinePickTargets, PointPickTargets, PrimitivePickTargets, VolumePickTargets | A target within 0.1% of a face or 8% of a sphere's radius of touching the picking geometry (open); which point of a target a PrimitivePickSensor measures to (every order the nearest point or the centre allows is accepted); `pickedGeometry` while disabled; rotated or scaled targets; targets other than Box, Sphere and Inline; a pick sensor or a PickableGroup inside a target |
| SensorLabels | An event to `metadata` that repeats the node already held |
| HAnimPose | `center` (finding `V41-HANIM-POSE-CENTER`) and `translation`; `loa`; two poses at once; FALSE to `commencePose`; a start time already past; what `isActive` sends for a zero transition (open) |
| HAnimMotionChannels | `frameIncrement` other than 0 and 1; two joints with one name; channel or joint lists changed at run time |
| LookatNavigation | The distance and roll the browser chooses; ANIMATE; scaled frames; GeoViewpoint; a click over a pointing sensor; the tick of the click (open) |
| PolylineParticles | A zero `direction`; `variation` above 0; the distribution of births along the line |
| TouchPrimitive | A face first met from behind; hits within 5% of the axis or on the texture seam; bearings nearly edge-on |
| GeoTouchSensor | `rotateYUp`; an enclosing Transform; geoid heights; points more than 2.5 degrees from the zone's meridian |
| PrototypeTree | Several outputs with an IS to one interface output; IMPORT in a body |
| AudioNodeTimeline | A stop while paused; activation while the pause condition holds; a transition and an input in one tick; a `stopTime` sent after the node stopped; what `enabled` does to the clock; AudioClip (in `AudioClipTimeline`) |
| SquadOrientationInterpolator | Unevenly spaced keys; turns above 1.2 rad between keys; `key` and `keyValue` changed at run time |
| HAnimAttachment | The joint limits and reference lists (in HAnimReference) |
| Sound signals | A Convolver or DynamicsCompressor with more than two channels (open); emitters of equal `priority`; HRTF colour: the head-shadow filter's curve and the pinna echoes; motion during HRTF; motion at or above the speed of sound; loop fields changed behind the playhead |
| Url refresh models | Whether a new `url` or `load` reads a file the browser still holds; from which load a changed `autoRefresh` counts; whether an edit restarts `autoRefreshTimeLimit` |
| MoviePicture | `isActive` of a movie that is not loaded (open); a `speed` changed while the movie is disabled; the sound (in MovieSound) |
| ContactResponse | SLIP and SPEED-2; bodies with off-diagonal inertia; removing a body while in contact |
| PrototypeNodes | Node-valued interface fields other than inputOutput; prototype instances as their values |
| ScriptValues, ScriptSceneServices, ScriptScenes | The function form of createX3DFromURL; imported and exported nodes; print |
| RenderedCapture | `singleFrame` that disagrees with `update`; saved files (in RenderedOutput); `depthMap` |
| HAnimSkin | Normals and tangents under a displacer (open); generated normals of a bent face (open); the palette a host skins with |
| GeoLodTiles | A viewer on the range itself; a GeoLOD without a GeoOrigin; `rootNode` and `rootUrl` together; nested GeoLODs |
| Entity models | `geoCoords` of a reader that change while it runs; attached parts; an entity silent for more than 5 and at most 15 seconds (open); two managers |
| Radio models | `whichGeometry`; `geoCoords` |
| SwitchChoice | A choice changed while the pointer rests on a box (whether isOver follows before the pointer moves is not stated); nested Switch nodes; a child USEd twice |
| GroupingTree | A node in two places at once; `whichChoice` or a child list set in the tick of another edit to the same list; a box shown for a group without drawable content or inside a hidden or zero-scaled group (open); the tightness of a computed box; a Billboard with the viewer on its axis; Billboard `axisOfRotation` 0 0 0 (in BillboardFacing) |
| ViewpointCamera | `jump` FALSE (in ViewpointTransition); the offset of a viewpoint that was unbound and is bound again (open); ViewpointGroup `center` and `size` (in ViewpointList); clipping distances no field gives (open) |
| ViewAllFraming | How tightly the box is framed; a window that is not square |
| InlineRefresh | An `autoRefreshTimeLimit` of 0; `autoRefresh` changed at run time; a refresh that fails |
| LoadSensorEnabled | `timeOut`, since the runner's files load at once; `isActive` around a switch (open) |

## Related

- [Spec models](index.md) and [Spec model rules](rules.md)
- [Scene suite](../scene-suite.md)
