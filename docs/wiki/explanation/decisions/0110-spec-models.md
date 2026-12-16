---
title: "ADR-0110: Spec models check node behaviour over generated inputs"
summary: A node's clause is written as an executable model that predicts every event for random configurations and inputs; each prediction names a clause rule, ambiguous text is a stated reading, and undefined text is not compared.
tags: [adr, testing, conformance, spec-models]
updated: 2026-12-08
related:
  - ../../reference/spec-models/index.md
  - ../../how-to/add-a-spec-model.md
  - ../../reference/scene-suite.md
  - 0096-scene-suite-spec-assertions.md
---

# ADR-0110: Spec models check node behaviour over generated inputs

## Status

Accepted

## Context

The scene suite ([ADR-0096](0096-scene-suite-spec-assertions.md)) asserts what
a clause requires for the inputs each author chose. Its scenes start at time 0
and exercise the cases an author thought of. Field liveness probes show that a
field changes the output, not that the output is the one the clause requires.

The first models written this way found behaviour no scene had reached: a
TimeSensor whose run ended before the scene was read sent a full set of events
at load whenever the host clock did not start at 0, and a sensor stopped in a
later cycle or in the tick after its cycle end reported the wrong final values.

A check that passes says little unless it is known what it compared. A count of
passing cases does not separate an outcome the clause decides from one the
clause leaves open, or from one that rests on a choice between two readings.

## Decision

- A node's behaviour is stated once as a Python model under
  `tests/spec_models/`, written from the clause text and not from the runtime.
  The model generates configurations and input scripts and predicts every
  event and stored value for each tick.
- Every prediction names a rule that cites its clause. A rule is
  `determined`, a `reading`, or `open`. An open outcome is not compared, and a
  reading is recorded as an `interpretation` finding.
- An output field with no prediction must stay silent.
- Cases are deterministic functions of a model name, a seed and an index.
  Times are exact binary fractions, so a boundary is hit exactly and not
  within a tolerance.
- A difference is shrunk to the fewest input events that still break the same
  rule, and settled against the clause as a scene suite failure is.
- A self-check falsifies each rule and requires the comparison to fail. A rule
  that cannot fail, or that no generated case reaches, fails the gate.
- Models run in `x3d_scene_run`, the scene suite's runner, under CTest's
  `behavior` label.

## Consequences

**Positive:**

- A run reports, per rule, how many predictions were checked, how many rest on
  a reading and how many the clause leaves open.
- Start times at wall-clock scale and exact boundary ticks are drawn for every
  model, not only for scenes written to test them.
- A runtime fix found by a model also gets a suite scene, so the case stays
  covered if the generator changes.

**Trade-offs / costs:**

- A model is a second implementation of the clause. A misreading shared by the
  model and the runtime passes. The behaviour model tests check values
  computed by hand, and the scene suite has its own assertions.
- A model covers one node driven by direct input events. Behaviour that
  depends on other nodes, the viewer, rendering or assets needs its own
  harness.
- Authors need the clause text at hand, as for the scene suite.

## Related

- [Spec models](../../reference/spec-models/index.md)
- [Add a spec model](../../how-to/add-a-spec-model.md)
- [Scene suite](../../reference/scene-suite.md)
