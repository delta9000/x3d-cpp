---
title: Add a spec model
summary: Write an executable reading of a node's clause, run it against the runtime and settle each difference.
tags: [how-to, testing, conformance, spec-models]
updated: 2026-12-23
related:
  - ../reference/spec-models/index.md
  - add-a-scene-to-the-suite.md
  - add-a-pixel-model.md
  - ../explanation/decisions/0110-spec-models.md
---

# Add a spec model

A model states what one node does for any input
([ADR-0110](../explanation/decisions/0110-spec-models.md)). Rule kinds, counts
and commands are in [Spec models](../reference/spec-models/index.md). To test one
clause with fixed inputs, [add a scene](add-a-scene-to-the-suite.md) instead; to
test what a renderer draws, [add a pixel model](add-a-pixel-model.md).

## Write the model

Have the clause text open. Write the model without reading what the runtime
does: its source, the subsystem pages, the ADRs, `docs/conformance/`, the node
reference or `CHANGELOG.md`. A model written with the runtime's answer in view
repeats it.

1. Add a class deriving from `Model` to the module of its component under
   `tests/spec_models/`, and list it in that module's `MODELS`.
   `tests/spec_models/__init__.py` finds a new module by itself.
2. Declare `node`, `outputs` (event fields and their types), `stored` (fields
   whose value the model predicts) and `covers` (the fields whose behaviour
   the model decides). A model that needs other nodes around the one it tests
   names its outer element's type in `root` and each inner node's type in
   `parts`; a field `Sub.field` is then the field of the node DEF'd
   `<name>_Sub`, in `outputs`, `stored`, `covers` and sends alike. A Script
   part's author fields go in `script_fields` (`{Sub: {field: (type, access)}}`).
   A model of the event model itself sets `node = "ROUTE"`. `ticks` and
   `clocks` replace the default run length and clocks.
3. Write one `Rule` for each statement of the clause the model uses: its
   clause number, one sentence, and its kind. A statement the clause leaves
   undefined is a rule of kind `open`. An ambiguous statement is a rule of
   kind `reading` whose sentence says which reading the model takes.
4. Write `configure(rng)`. Draw the field values and append the input events
   to `self.sends`: a `Send` to a field, or `act(tick, text)` for a pointer,
   button, key, viewer or navigation action (navigation also needs
   `navigation = True`). A model with actions sets `solo = True`,
   since they act on every node in the scene. `dis = True` connects the scene to
   an in-process DIS network: `dis_network.py` shows how to deliver PDUs and read
   the ones sent. Reach the edges on purpose: empty lists, repeated keys,
   values exactly on a boundary, an input the clause says is ignored, a start
   time before the clock's `t0`. Keep times on the 1/64 s grid and single
   values exactly representable.
5. Write `xml(name)`, the node's element with `DEF="name"`.
6. Write `predict(sends)`. Walk the ticks and call `emit` for each event and
   `store` for each stored value, naming the rule that decides it. Emit with
   presence `NEVER` where a rule says no event is sent, `MAY` where the clause
   allows an event or none (a sent one must carry the value), and `OPEN` where
   the clause decides nothing. Give a `MAY`-only rule cases where the event is
   sent, or the self-check reports it cannot fail. A time the runtime derives
   from single-precision values, such as an interpolated crossing time, takes
   an absolute tolerance: `exact(t, atol=...)`. `predict` must not change the
   model, because shrinking calls it again with fewer sends.
7. Add a check with values worked out by hand from the clause's formula to
   the matching `tests/_spec_model_*.py` module. Import the test in
   `tests/test_spec_models.py` for pytest collection.

```sh
uv run pytest tests/test_spec_models.py
```

### A geometry model

A model of a geometry node predicts a mesh, not events
([Geometry models](../reference/spec-models/geometry.md)).

1. Derive from `MeshModel` in `tests/spec_models/geometry.py`, in the module of
   the node's component, and list it in that module's `MODELS`. A module
   lists one kind of model only.
2. Declare `node`, `covers` and `rules`. Write `configure(rng)` and
   `geometry_xml()`, the geometry element alone: the Shape and its Appearance
   are written for it.
3. Write `predict()` returning a `MeshPrediction`: a `Primitive` per triangle,
   segment or point, with its corners in front-facing order, and per corner
   the allowed normal, colour and texture coordinate with the rule deciding
   each, or None where the clause leaves it open. Mesh-level values are
   `Check`s; set `extra_rule` to the rule that forbids any other primitive.
4. Add hand-computed values to `tests/test_spec_geometry.py`.

## Run and settle

```sh
cmake --preset dev && cmake --build --preset dev --target x3d_scene_run
uv run python scripts/spec_oracle.py run --runner build/x3d_scene_run --models <Model> --seeds 200 --repro /tmp/repro
```

Each differing rule prints its shrunk case; `--repro` writes that case as a
scene and scenario for `x3d_scene_run`. Read the clause again and decide which
side is wrong.

| Verdict | Action |
|---|---|
| The model misread the clause | Correct the model |
| The runtime differs from the clause | Fix the runtime, add a scene for the case to `tests/scenes/` (for mesh streams, which scenes cannot address, a unit test beside the mesh builder's), and [record the finding](audit-a-requirement.md#record-a-finding) |
| The clause can be read both ways | Make the rule a `reading`, state the reading in its sentence, and record an `interpretation` finding |
| The clause does not determine the outcome | Make the rule `open` |

Never change a prediction only to match the output.

To run all behaviour and geometry models and the self-check in four CTest
slots, use the runner build above.

```sh
ctest --test-dir build -j4 -R '^x3d_spec_models_' --output-on-failure
```

CTest assigns each model to one numbered `run` test and one numbered
`selfcheck` test. Each model keeps all its seeds together. New models
join automatically. To repeat the failing tests with full output, run
`ctest --test-dir build --rerun-failed -V`.

## Finish

1. Run the self-check. Every rule that is not `open` must fail when falsified;
   a rule reported as never reached needs a generator that reaches it.

```sh
uv run python scripts/spec_oracle.py selfcheck --runner build/x3d_scene_run --models <Model>
```

2. Describe the scene the module's models build in the module docstring, and
   name a finding a `reading` rule records in its sentence (`(finding ID)`):
   both appear on the generated [Spec model rules](../reference/spec-models/rules.md).
   Add the inputs no case generates to the Not modelled table of
   [Behaviour models](../reference/spec-models/behaviour.md) or
   [Geometry models](../reference/spec-models/geometry.md).
3. Run `mise run models`.
4. Run `mise run docs` to see the model named beside every field in its
   `covers` in the [node reference](../reference/nodes/index.md).
