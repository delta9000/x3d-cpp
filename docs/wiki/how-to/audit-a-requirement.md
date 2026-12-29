---
title: Audit a requirement
summary: Record normative requirements, code evidence, and unresolved behavior.
tags: [how-to, conformance]
updated: 2026-12-23
related:
  - ../reference/subsystems/conformance-infra.md
  - ../reference/x3d4-requirements-audit.md
---

# Audit a requirement

Use this to check one ISO requirement against the code and record the result
in the findings register, `docs/conformance/findings.yaml` and
`docs/conformance/findings/`. What the register and its generated view can and cannot establish is in
[Conformance infrastructure](../reference/subsystems/conformance-infra.md); the
claim boundaries are in the [requirements audit](../reference/x3d4-requirements-audit.md).

## Check the requirement

1. Read the full normative clause, its profile exceptions and the edition that
   applies, then find the implementation and read the actual sources.
2. Name the SDK part or host that owns the behavior, and any backend or
   configuration it needs. Keep field storage, events, extraction and
   presentation apart.
3. Trace the code and the existing assertions. For a suspected gap, keep a
   focused reproduction with an observable expected result.

## Record a finding

1. Add an entry to a new file, `docs/conformance/findings/<topic>.yaml`, so that
   parallel branches do not conflict at the end of `findings.yaml`. Give it a
   stable identifier, summary, severity, status and at least one node or interface. Include the
   clause, the source evidence and the acceptance conditions. Write down any
   ambiguous interpretation. The header of
   `docs/conformance/findings.yaml` defines the schema.
   - List the affected fields as `fields: [Node.field]` so the node pages
     show the finding on those field rows.
   - Set `kind: deviation` when the runtime departs from the standard on
     purpose, `kind: interpretation` when the standard is silent or ambiguous
     and the runtime picks a reading, and `kind: uom` when the UOM and the
     standard text disagree. All three appear on the
     [errata page](../reference/errata.md).
   - A field the runtime stores but never reads is a gap: record it with
     `fields:` so its row on the node page says so.
   - Check the read for that node type, not for the field name. A field read
     on one node can be ignored on another node that has the same field: Text
     returns its glyph mesh before `solid` applies, and MovieTexture audio uses
     `speed` where AudioClip uses `pitch` and `gain`. Follow the code path that
     handles the node itself.
2. Check the register and render the view:

    ```sh
    mise run conformance-gate
    mise run docs
    ```

3. Review the register and the rendered [node pages](../reference/nodes/index.md)
   together. The pages, `errata.md` and `model.json` are build outputs and
   are not committed.

## Close or defer a finding

- Close a finding only after a regression with an independent expected result
  proves the required behavior. Record the evidence and the closing commit.
- If only part is fixed, keep the remaining requirement in that finding or a
  linked one. Never reuse an ID.
- To defer, set `deferred` with a concrete reason and acceptance condition.
  Deferred findings still count as open.
- Before rejecting a reported defect, re-read the whole clause. A contradictory
  sentence or another implementation's behavior does not settle the
  interpretation on its own.
