---
title: Spec models
summary: Executable readings of node clauses under tests/spec_models, the generated cases they check the runtime against, and what a run does and does not establish.
tags: [reference, testing, conformance, spec-models]
updated: 2026-12-08
related:
  - scene-suite.md
  - gates.md
  - ../how-to/add-a-spec-model.md
  - ../explanation/decisions/0110-spec-models.md
---

# Spec models

A spec model is a Python class that states what one node does, written from
its clause of ISO/IEC 19775-1. It draws a random configuration and a random
input script, and predicts every event the node sends and every value it
stores, tick by tick. `scripts/spec_oracle.py` runs the generated scene in
`x3d_scene_run` and compares the runtime with the prediction.

A [suite scene](scene-suite.md) checks the inputs its author chose. A model
checks every input its generator can draw, so it reaches combinations nobody
wrote down.

| File | Holds |
|---|---|
| `tests/spec_models/framework.py` | Field values, predictions, the comparison, shrinking, the self-check |
| `tests/spec_models/x3dmath.py` | Vector, rotation and colour arithmetic the models share |
| `tests/spec_models/interpolation.py` | Clause 19 models |
| `tests/spec_models/event_utilities.py` | Clause 30 models |
| `tests/spec_models/time.py` | The TimeSensor model, clause 8 |
| `tests/spec_models/pointing.py` | Clause 20 models, with the ray and Box arithmetic they share |
| `scripts/spec_oracle.py` | The commands below |
| `tests/test_spec_models.py` | Checks of the models and the comparison that need no build |

## Commands

| Command | Does | Needs a build |
|---|---|---|
| `spec_oracle.py run --runner BIN` | Checks 20 seeds of 25 cases for every model | Yes |
| `spec_oracle.py run --runner BIN --models A,B --seeds N --first S --batch K` | The chosen models, `N` seeds from seed `S`, `K` cases per seed | Yes |
| `spec_oracle.py run ... --report FILE` | Also writes the per-rule counts as JSON | Yes |
| `spec_oracle.py run ... --repro DIR` | Also writes the shrunk scene and scenario of each differing rule | Yes |
| `spec_oracle.py selfcheck --runner BIN` | Falsifies each rule's predictions and fails if the comparison still passes | Yes |
| `spec_oracle.py rules` | Lists every model's rules with their clauses | No |

`mise run models` builds the runner and runs `run` and `selfcheck`. CTest runs
them as `x3d_spec_models` and `x3d_spec_models_selfcheck`. `run` exits 1 when
any case differs.

## Cases

- A seed gives one scene: `--batch` instances of the node, one clock, one
  scenario. An instance can hold other nodes the model watches, such as the
  bodies and joints of a RigidBodyCollection. Case `i` of seed `s` is drawn from `Random("<Model>:<s>:<i>")`, so
  a seed names the same case on every machine.
- Inputs are events sent to the node's fields, or runner actions (pointer,
  button, key and viewer lines of `tools/scene_run.cpp`) made with
  `act(tick, text)`. `{name}` in an action stands for the instance's DEF name.
- A model with `solo = True` acts on the whole scene, so each of its cases runs
  in a scene of its own, named `<Model>-<seed>-<i>`.
- The clock is one of nine pairs of frame rate and start time. Start times
  include 0, 86400, 1e9 and 1.5e9, so a model sees both a scene-relative and a
  wall-clock time base. A run has 40 ticks. A model can set its own clocks
  and run length.
- Frame rates are powers of two and generated times lie on a 1/64 s grid, so
  every boundary comparison is exact in double arithmetic.
- Generated single-precision values are exactly representable, and are written
  with nine significant digits.

## Rules

Every prediction names the rule that decided it. A rule cites its clause and
has one of three kinds.

| Kind | Meaning | A difference means |
|---|---|---|
| `determined` | The clause text decides the outcome | The runtime or the model misreads the clause |
| `reading` | The text is ambiguous or incomplete and the rule states the reading taken | The runtime takes another reading |
| `open` | The clause leaves the outcome undefined | Nothing: the outcome is not compared |

A prediction for an output field in a tick takes one of four forms.

| Presence | Compared as |
|---|---|
| `must` | An event with one of the allowed values |
| `never` | No event |
| `may` | An event with an allowed value, or none |
| `open` | Not compared |

An output field with no prediction in a tick must stay silent (§4.4.8.3, the
harness's own `silent` rule). Stored and initial values are compared when the
model predicts them.

Values compare within a relative tolerance of 2e-5 unless the model states
another. Times compare within 8 ulp. Rotations compare as rotation matrices,
since axis-angle is not unique.

## What a run reports

```text
ok   TimeSensor: 31961 predictions checked (5232 under a stated reading), 45994 silent ticks confirmed, 36649 left open by the clause, 0 of 500 cases differ
```

| Count | Is |
|---|---|
| Predictions checked | Events and values a `determined` or `reading` rule decided, each counted once |
| Under a stated reading | Those that depend on a `reading` rule |
| Silent ticks confirmed | Output fields that had to stay silent for a tick and did |
| Left open | Predictions of presence `may` or `open` |
| Cases differ | Instances with at least one difference |

For each differing rule the run isolates the first failing instance, deletes
input events while the same rule still differs, and prints what remains. A rule
of kind `determined` or `reading` that no generated case reached is listed as
`never reached`.

The self-check changes each rule's predicted values, and demands an event where
a rule forbids one. A rule whose falsified predictions still pass cannot fail,
and the self-check reports it.

## Models

| Module | Nodes | Clauses |
|---|---|---|
| `interpolation.py` | ScalarInterpolator, PositionInterpolator, PositionInterpolator2D, CoordinateInterpolator, CoordinateInterpolator2D, NormalInterpolator, OrientationInterpolator, ColorInterpolator | §19.2.2, §19.3.1, §19.4 |
| `interpolation.py` | SplineScalarInterpolator, SplinePositionInterpolator, SplinePositionInterpolator2D | §19.2.4 |
| `interpolation.py` | EaseInEaseOut | §19.4.4 |
| `event_utilities.py` | BooleanFilter, BooleanToggle, BooleanTrigger, IntegerTrigger, TimeTrigger, BooleanSequencer, IntegerSequencer | §30.2.4, §30.3.1, §30.4 |
| `time.py` | TimeSensor | §8.2.4, §8.4.1 |
| `pointing.py` | TouchSensor, beside a Box in nested Transforms, with an unsensed Box that can block the bearing | §20.2, §20.4.4, §13.3.1 |
| `pointing.py` | PlaneSensor, CylinderSensor, SphereSensor, in the same scenes | §20.2.2, §20.4.1, §20.4.2, §20.4.3 |
| `nurbs.py` | NurbsPositionInterpolator, NurbsOrientationInterpolator, NurbsSurfaceInterpolator | §27.2.3, §27.3.2, §27.4.5, §27.4.7, §27.4.9 |

### Readings

| Model | Rule | Reading |
|---|---|---|
| Spline interpolators | `closed` | A closed spline wraps the lengths of the key intervals round its ends, not the key values |
| Spline interpolators | `clamp-low`, `clamp-high` | A fraction outside the keys gives the nearest end value, as §19.2.2 states for linear interpolators |
| EaseInEaseOut | `domain` | The eased fraction of a key interval is mapped back onto that interval (finding `INTERP-EASE-DOMAIN`) |
| Sequencers | `past-last-repeated` | A fraction past a repeated last key selects the last key value (finding `SEQ-PAST-REPEATED-LAST-KEY`) |
| Sequencers | `last-repeated` | A fraction equal to a repeated last key selects the first or the last value given for it |
| TimeSensor | `enable` | Enabling at run time decides activity as a read from a file does |
| TimeSensor | `elapsed` | `elapsedTime` counts from `startTime` or from the tick that first reached it |
| Pointing sensors | `hover-held` | While the button is held after a press that activated no sensor, an enabled sensor still sends `isOver` and hit events (finding `PDS-HOVER-WHILE-HELD`) |
| Pointing sensors | `pointer-first` | A move and a button change in one tick act in that order (finding `PDS-MOVE-BEFORE-BUTTON`) |
| Drag sensors | `over` | `isOver` follows the bearing as the TouchSensor clause defines it |
| Drag sensors | `unmoved-release` | A release after no movement leaves `offset` as it was or sets it to the value a movement back to the press point would send |
| PlaneSensor, CylinderSensor | `axis-frame` | With an `axisRotation`, the outputs and `offset` are in the sensor's own coordinate system (finding `CS-AXIS-FRAME`) |
| CylinderSensor | `disk-plane` | The disk lies through the press point (finding `CS-DISK-PLANE`) |
| CylinderSensor | `cylinder-axis` | The cylinder's axis is the local sensor Y axis, not the parent's |
| CylinderSensor | `offset-angle` | `offset` holds the last angle, or the same angle a full turn away when it is past a half turn |
| NURBS interpolators | `weights` | `controlPoint` holds homogeneous coordinates, the weight times the point (finding `NRB-4`) |
| NURBS interpolators | `default-knots` | A missing or wrong-length knot vector is the clamped uniform vector on [0,1] or the unclamped one i/(n+order-1) (finding `NURBS-DEFAULT-KNOTS`) |
| NURBS interpolators | `clamp` | A fraction outside the knot domain evaluates at the nearer end (finding `NURBS-FRACTION-OUTSIDE-DOMAIN`) |
| NurbsOrientationInterpolator | `tangent` | The rotation turns +Z onto the unit tangent; the roll about it is not compared (finding `NURBS-ORIENT-AXIS`) |

### Not modelled

| Model | Left open |
|---|---|
| Linear and spline interpolators | Key and key value counts that do not correspond; a fraction in the same tick as a new key list |
| OrientationInterpolator | Key orientations within 0.2 rad of a half turn apart, which have no shortest path |
| ColorInterpolator | Key colours with hues more than 0.4 of the circle apart |
| NormalInterpolator | Key normals more than about 143 degrees apart |
| EaseInEaseOut | Fractions outside the key range; fewer than two keys |
| Sequencers | The first fraction in the first interval; a fraction after `next` or `previous` that selects the same value |
| TimeSensor | `pauseTime` and `resumeTime`; `cycleInterval` changed while active; a `startTime` whose run is over when it is set; two inputs in one tick; the X3D 4.1 cycle outputs |
| Pointing sensors | Whether disabling a sensor under the pointer sends `isOver` FALSE; the over state of a sensor enabled under a still pointer until it moves; an event to the sensor in the tick of a pointer change; rays within 0.2% of a box edge; two presses or releases in one tick; geometry other than Box; DEF/USE and tied sensors (in the scene suite) |
| TouchSensor | What disabling an active TouchSensor sends |
| Drag sensors | `trackPoint_changed` and the value at the press; a bearing that leaves the virtual geometry, grazes a sphere or cylinder within 5% of its radius, or lies within about 11 degrees of the tracking plane; whether `set_enabled` FALSE applies `autoOffset` |
| CylinderSensor | A press bearing within 0.02 rad of `diskAngle`; a press point or disk intersection within 0.05 of the axis; a press on the far side of its cylinder; a drag carried within 0.3 rad of a half turn |
| SphereSensor | A press point within 0.05 of the centre or on the far side of its sphere; a turn of more than about 162 degrees from the press point |
| NURBS interpolators | Whether an order above 4 is refused; an order below 2, fewer control points than the order, a full-length knot vector that decreases or repeats a knot too often, more weights than control points; a `controlPoint` change at run time; a fraction in the same tick as a field change |
| NurbsOrientationInterpolator | A fraction on a knot where the curve is only C0, or where the derivative vanishes; the roll about the tangent |
| NurbsSurfaceInterpolator | `normal_changed` on a C0 knot line or where dS/du x dS/dv vanishes; `uDimension` x `vDimension` other than the number of control points |

## Limits

- A model shares the runner with the scene suite, so the
  [runner's limits](scene-suite.md#limits) apply.
- A model drives its node with input events and runner actions. ROUTE
  fan-in, PROTO interfaces and Script writes reach the node through other
  paths, which the scene suite covers.
- Agreement shows the runtime matches the model on the generated cases. A
  model that misreads its clause in the same way as the runtime agrees with
  it; the hand-computed values in `tests/test_spec_models.py` and the scene
  suite's assertions are independent of both.
