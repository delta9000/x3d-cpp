# Conformance registers

[findings.yaml](findings.yaml) owns behavioral judgments and their evidence;
everything else here is generated from it or read by the generator. Edit the
registers, then run `mise run conformance`. Never edit generated files by hand.

| File | Role |
|---|---|
| [findings.yaml](findings.yaml) | Behavioral findings, status, clauses and evidence (edit) |
| [profiles.yaml](profiles.yaml) | Profile-to-component requirements (edit) |
| [sai-services.yaml](sai-services.yaml) | Native Script-SAI service coverage and test evidence (edit) |
| [model.json](model.json) | Generated machine-readable model; the same generator writes the node reference (`docs/wiki/reference/nodes/`) and the errata page (`docs/wiki/reference/errata.md`) |
| [REPORT.md](REPORT.md), [report.json](report.json) | Generated structural corpus report; a snapshot from the last run against the full corpus (`X3D_CORPUS_DIR`, `python -m x3d_cpp_gen.conformance.report`) |

How to add, close or defer a finding:
[Audit a requirement](../wiki/how-to/audit-a-requirement.md). What the view
does and does not establish:
[Conformance infrastructure](../wiki/reference/subsystems/conformance-infra.md).
