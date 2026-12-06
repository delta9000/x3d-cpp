---
title: Add a scene to the suite
summary: Write a behaviour scene and its assertions from the specification, then run and settle it.
tags: [how-to, testing, conformance, scene-suite]
updated: 2026-12-06
related:
  - ../reference/scene-suite.md
  - ../reference/gates.md
  - audit-a-requirement.md
  - ../explanation/decisions/0096-scene-suite-spec-assertions.md
---

# Add a scene to the suite

A scene tests one clause of node behaviour. Format and comparators:
[Scene suite](../reference/scene-suite.md).

## Write the scene and its assertions

Have the clause text open. Do this part without running the scene and without
reading what the runtime does: its source, the subsystem pages, the ADRs,
`docs/conformance/`, the node reference, `CHANGELOG.md` or any `.recorded.json` file. An assertion
written with the runtime's answer in view checks nothing.

1. Pick the node and the clause. `uv run python scripts/scene_suite.py coverage -v`
   lists nodes with no scene.
2. Write `tests/scenes/<Component>/<name>.x3d`. Keep it minimal and give a DEF
   to every node an assertion reads.
3. Write `<name>.yaml` beside it. Drive the node with `send` inputs where a
   TimeSensor is not the subject. Choose `fps` so every time lies on a tick.
4. Derive each expected value from the clause and say how in `why`. Leave out
   a value the clause does not determine.
5. Include a count of events and a case the clause says is ignored.
6. Lint it:

```sh
uv run python scripts/scene_suite.py lint tests/scenes/<Component>
```

## Run and settle

```sh
cmake --preset dev && cmake --build --preset dev --target x3d_scene_run
uv run python scripts/scene_suite.py check --runner build/x3d_scene_run tests/scenes/<Component>
```

For each failed assertion, read the clause again and decide which side is
wrong.

| Verdict | Action |
|---|---|
| The assertion misread the clause | Correct it and quote the deciding sentence in `why` |
| The runtime differs from the clause | Add a finding to `docs/conformance/findings.yaml`, run `mise run conformance`, and add `finding: ID` to the assertion |
| The clause does not determine the value | Remove the assertion |

Never change an expected value only to match the output.

## Record

When the assertions hold, or are held open by findings, record the baseline
and run the mutation check:

```sh
uv run python scripts/scene_suite.py check --runner build/x3d_scene_run --record tests/scenes/<Component>
uv run python scripts/scene_suite.py mutate --runner build/x3d_scene_run tests/scenes/<Component>
```

`INERT` names a scene whose assertions all hold with its ROUTEs removed, its
inputs dropped and its clock frozen. Add an assertion that depends on the
behaviour.

Run `mise run conformance` so the [node reference](../reference/nodes/index.md)
counts the new scene and the fields it asserts. Commit the `.x3d`, `.yaml`,
`.recorded.json` and the regenerated pages together.

## After an intentional behaviour change

`check` reports where a recorded baseline moved. Confirm the move is the
intended one, then rerun with `--record` and commit the changed files with the
code change.
