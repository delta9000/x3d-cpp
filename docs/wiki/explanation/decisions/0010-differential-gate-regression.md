---
title: "ADR-0010: Differential CLI Gate as Baseline Regression"
summary: "CI compares CLI results with a committed baseline: a check that passed must keep passing, and a known difference stays listed."
tags: [adr, differential-gate, regression, cli-gate, canon-gate]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/gates.md
  - ../../reference/subsystems/cli-suite.md
---

# ADR-0010: Differential CLI Gate as Baseline Regression

## Status

Accepted (2026-06-20). Amended 2026-11-05: idempotence has no baseline rows.

## Context

The CLI's validate, convert and canonicalize commands are compared with
X3DJSAIL, the Web3D reference library, and with their own round trips. Some
differences are deliberate: X3DJSAIL requires `<meta>` elements, for example. A
report alone does not stop a regression, and running X3DJSAIL in CI would need
a JDK.

## Decision

- Two baselines are committed under `tools/x3d-cli/goldens/`:
  `cli-gate-baseline.tsv` for validation and conversion, and
  `canon-gate-baseline.tsv` for canonical agreement.
- A row that passes in the baseline and fails now fails the gate. A row that
  fails in the baseline may keep failing.
- Canonical idempotence must hold for every file and has no baseline.
- Byte-exact agreement with X3DJSAIL is reported and never gated.
- A run that executes no checks fails, so a missing corpus cannot look green.
- `mise run cli-gate-baseline` rewrites the baselines. The new files are
  reviewed and committed like code.

## Consequences

**Positive:**

- A file that agreed with the reference cannot regress unnoticed.
- CI needs no Java. X3DJSAIL runs only when its fixtures are regenerated.

**Trade-offs / costs:**

- The raw validation agreement, 40 of 200 files, reads worse than it is.
  X3DJSAIL gave a comparable verdict on 48 files, and 40 of those agree. The
  rest are listed by category in `divergence-report.md`.
- Canonical output agrees with X3DJSAIL on 22 of 202 files, mostly because the
  readers do not keep the source order and explicit defaults that X3DJSAIL
  preserves.
- The committed fixtures go stale if the corpus subset changes.

## Related

- [Architecture](../architecture.md)
- [Quality gates](../../reference/gates.md)
- [CLI suite](../../reference/subsystems/cli-suite.md)
