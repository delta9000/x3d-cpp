---
title: Spec models
summary: How the executable clause readings under tests/spec_models generate cases, compare the runtime or a renderer with their predictions, and report the result.
tags: [reference, testing, conformance, spec-models]
updated: 2027-01-01
related:
  - behaviour.md
  - geometry.md
  - pixels.md
  - rules.md
  - ../scene-suite.md
  - ../gates.md
  - ../../how-to/add-a-spec-model.md
  - ../../explanation/decisions/0110-spec-models.md
  - ../../explanation/decisions/0027-reference-lighting-evaluator.md
  - ../examples/cpu-raster.md
---

# Spec models

A spec model is a Python class that states what one node does, written from
its clause of ISO/IEC 19775-1. It draws a random configuration and a random
input script, and predicts every event the node sends and every value it
stores, tick by tick. `scripts/spec_oracle.py` runs the generated scene in
`x3d_scene_run` and compares the runtime with the prediction
([ADR-0110](../../explanation/decisions/0110-spec-models.md)).

A [suite scene](../scene-suite.md) checks the inputs its author chose. A model
checks every input its generator can draw, so it reaches combinations nobody
wrote down.

| Family | Predicts | Checked against | Page |
|---|---|---|---|
| Behaviour | Events and stored values per tick | `x3d_scene_run` | [Behaviour models](behaviour.md) |
| Geometry | The triangles and per-corner values a host receives | The meshes `x3d_scene_run` dumps | [Geometry models](geometry.md) |
| Pixel | Pixel colours from a clause's equations | The image a renderer writes | [Pixel models](pixels.md) |

[Spec model rules](rules.md) is generated from the models on every wiki build:
each module, the models it holds, the nodes they check, and every rule with its
clause, kind and statement. To add a model, see
[Add a spec model](../../how-to/add-a-spec-model.md).

## Files

| File | Holds |
|---|---|
| `tests/spec_models/framework.py` | Field values, predictions, the comparison, shrinking, the self-check |
| `tests/spec_models/geometry.py` | Mesh predictions, the mesh comparison and its self-check |
| `tests/spec_models/pixels.py` | Images, the pixel comparison and shrinking |
| `tests/spec_models/x3dmath.py` | Vector, rotation and colour arithmetic the models share |
| `tests/spec_models/<area>.py` | One module per area, each with a `MODELS` list ([Spec model rules](rules.md) lists them) |
| `scripts/spec_oracle.py` | The commands below |
| `tests/test_spec_models.py`, `tests/_spec_model_*.py` | Behaviour model checks that need no build |
| `tests/test_spec_geometry.py` | Geometry model checks that need no build |
| `tests/test_spec_pixel_models.py`, `tests/_spec_pixel_*.py` | Pixel model checks that need no build |

## Commands

| Command | Does | Needs a build |
|---|---|---|
| `spec_oracle.py run --runner BIN` | Checks 20 seeds of 25 cases for every behaviour and geometry model in `x3d_scene_run` | Yes |
| `spec_oracle.py run --renderer BIN` | Checks 20 seeds of 25 cases for every pixel model against a renderer | Yes |
| `spec_oracle.py run ... --models A,B --seeds N --first S --batch K` | The chosen models, `N` seeds from seed `S`, `K` cases per seed | Yes |
| `spec_oracle.py run ... --requires physics` | Only the models that need that runner backend; fails if the runner lacks it | Yes |
| `spec_oracle.py run ... --jobs J` | Runs `J` seeds of every model family at a time, and `selfcheck` checks `J` models at a time (default: the processor count, at most 8); the result does not depend on `J` | Yes |
| `spec_oracle.py run --renderer BIN --tolerance STEPS` | Compares pixels at `STEPS` 8-bit steps in place of 1.02 ([Pixel models](pixels.md#comparison)); also on `selfcheck` | Yes |
| `spec_oracle.py run ... --report FILE` | Also writes the per-rule counts as JSON | Yes |
| `spec_oracle.py run ... --repro DIR` | Also writes the shrunk scene (and scenario) of each difference | Yes |
| `spec_oracle.py selfcheck --runner BIN` / `--renderer BIN` | Falsifies each rule's predictions and fails if the comparison still passes | Yes |
| `spec_oracle.py rules` | Lists every model's rules with their clauses | No |

The `--runner` program declares the
[runner format version](../scene-suite.md#runner-format-version) it speaks. A run stops
with one error when the models need another.

`--runner` and `--renderer` can be given together; each family of models runs
when its program is given. `run` exits 1 when any case differs.

| Task or CTest name | Runs |
|---|---|
| `mise run models` | Builds the runner and runs `run` and `selfcheck` |
| `x3d_spec_models_run_N`, `x3d_spec_models_selfcheck_N` | One shard of the behaviour and geometry models each, all seeds in one worker |
| `mise run cpuraster` | Builds the CPU rasterizer and runs the pixel models as `x3d_cpuraster_spec_pixels` and `x3d_cpuraster_spec_pixels_selfcheck` |
| `scripts/validate-examples.sh` | Both of those, and the pixel models against the GL renderer as `x3d_poc_spec_pixels_gl` and `x3d_poc_spec_texture_pixels_gl` |

A model whose `requires` names a backend the runner was built without
(`physics`, `scriptEngine`) is skipped: the run prints `skip <Model>: <reason>`
and the totals count it. With `--requires` such a model fails the run.

## Cases

- A seed gives one scene: `--batch` instances of the node, one clock, one
  scenario. An instance can hold other nodes the model watches, such as the
  bodies and joints of a RigidBodyCollection. Case `i` of seed `s` is drawn
  from `Random("<Model>:<s>:<i>")`, so a seed names the same case on every
  machine.
- Inputs are events sent to the node's fields, or runner actions (pointer,
  button, key, viewer and navigation lines of `tools/scene_run_single.cpp`) made with
  `act(tick, text)`. `{name}` in an action stands for the instance's DEF name.
  A model with `navigation = True` has the runner install SDK navigation, so
  that `nav-move F R U` and `nav-key N down|up` travel under the bound
  NavigationInfo.
- A model whose scene loads other files (Inline, LoadSensor, shader parts)
  returns them from `files(name)`, each named after the instance
  (`<name>-...`). A scene with such files runs in a folder of its own, and
  `--repro` writes a difference's scene, scenario and files, as left after
  shrinking, into `<Model>-<rule>-<seed>-<i>/`.
- A model with `solo = True` acts on the whole scene, so each of its cases runs
  in a scene of its own, named `<Model>-<seed>-<i>`. Up to eight of those
  runner processes run at once.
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
| `may` | An event with an allowed value, or none. A sent event is checked under the rule; one with another value differs as "expected X or no event" |
| `open` | Not compared |

An output field with no prediction in a tick must stay silent (§4.4.8.3, the
harness's own `silent` rule). Stored and initial values are compared when the
model predicts them.

Values compare within a relative tolerance of 2e-5 unless the model states
another, or within an absolute bound (`Want.atol`: one number, or one per
component of a vector) that replaces it. Times compare within 8 ulp, or the
larger bound (ProximitySensor's interpolated enter and exit times). Strings
compare exactly. Rotations compare as rotation matrices, since axis-angle is
not unique.

Behaviour models can request render-feed and mesh snapshots at selected
ticks, and check a placement, a bounding box shown for `bboxDisplay` or the
camera in them. Each frame predicate names the placement and the rule that decides an
observed property. A predicate can leave the observation open, for example
when a steady particle emitter has no samples and its clause gives no
minimum birth rate.

## What a run reports

```text
ok   TimeSensor: 31961 predictions checked (5232 under a stated reading), 45994 silent ticks confirmed, 36649 left open by the clause, 0 of 500 cases differ
```

| Count | Is |
|---|---|
| Predictions checked | Events and values a `determined` or `reading` rule decided, each counted once, including `may` events that were sent |
| Under a stated reading | Those that depend on a `reading` rule |
| Silent ticks confirmed | Output fields that had to stay silent for a tick and did |
| Left open | Predictions of presence `open`, and `may` events that were not sent |
| Cases differ | Instances with at least one difference |

A geometry model's line has no silent ticks; a pixel model's line counts
pixels ([Pixel models](pixels.md#comparison)).

The fields a model decides (`covers`) are listed per node in the
[node reference](../nodes/index.md): each node page names the models beside the
field, and the index counts the fields under a model, the fields a scene reads
or sends, and the fields with neither.

For each differing rule the run isolates the first failing instance, deletes
input events while the same rule still differs, and prints what remains. A rule
of kind `determined` or `reading` that no generated case reached is listed as
`never reached`.

The self-check changes each rule's predicted values, `may` events included, and
demands an event where a rule forbids one. A rule whose falsified predictions
still pass cannot fail, and the self-check reports it. A rule that only allows
events (`may`) is reported as unable to fail when no generated case sent one.

## Limits

- A model shares the runner with the scene suite, so the
  [runner's limits](../scene-suite.md#limits) apply.
- A model drives its node with input events and runner actions. ROUTE
  fan-in, PROTO interfaces and Script writes reach the node through other
  paths, which the scene suite covers.
- Agreement shows the runtime matches the model on the generated cases. A
  model that misreads its clause in the same way as the runtime agrees with
  it. The spec-model pytest suites check values computed by hand, and the
  scene suite has its own assertions.
- A pixel model checks the renderer it is given, together with the extraction
  that renderer draws from. Agreement of the CPU rasterizer says nothing about
  another renderer until the pixel models run against it.

## Related

- [Behaviour models](behaviour.md), [Geometry models](geometry.md),
  [Pixel models](pixels.md) and the generated [Spec model rules](rules.md)
- [Scene suite](../scene-suite.md) and [Gate system](../gates.md)
- [Add a spec model](../../how-to/add-a-spec-model.md)
- [ADR-0110: Spec models](../../explanation/decisions/0110-spec-models.md) and
  [ADR-0027: Reference lighting evaluator](../../explanation/decisions/0027-reference-lighting-evaluator.md)
- [CPU rasterizer](../examples/cpu-raster.md)
