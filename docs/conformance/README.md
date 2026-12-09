# Conformance registers

[findings.yaml](findings.yaml) owns behavioral judgments and their evidence;
the prose audit tracks individual obligations and their references. Run the
conformance and obligation checks with `mise run conformance-gate`.
The gate requires reviewed dispositions for all 56 numbered chapters and
lettered annexes of X3D 4.0 Part 1 and links for all 700 historical sentence
candidates. See the obligation dispositions for implementation and evidence
still outstanding.

| File | Role |
|---|---|
| [findings.yaml](findings.yaml) | Behavioral findings, status, clauses and evidence (edit) |
| [requirements-sources.json](requirements-sources.json) | Official Part 1 source hashes and review-unit counts |
| [requirements.json](requirements.json) | Historical sentence hashes for the clause citation report |
| [obligation-reviews.yaml](obligation-reviews.yaml) | Review sign-offs and checksums for the official chapters and annexes |
| [obligations.yaml](obligations.yaml) | Reviewed individual requirements, dispositions and exact evidence references (edit) |
| [profiles.yaml](profiles.yaml) | Profile-to-component requirements (edit) |
| [sai-services.yaml](sai-services.yaml) | Native Script-SAI service coverage and test evidence (edit) |
| `model.json` | Machine-readable model, not committed: `mise run conformance` writes it, with the node reference (`docs/wiki/reference/nodes/`) and the errata page (`docs/wiki/reference/errata.md`), which every wiki build also renders |
| [REPORT.md](REPORT.md), [report.json](report.json) | Generated structural corpus report; a snapshot from the last run against the full corpus (`X3D_CORPUS_DIR`, `python -m x3d_cpp_gen.conformance.report`) |

How to add, close or defer a finding:
[Audit a requirement](../wiki/how-to/audit-a-requirement.md). What the view
does and does not establish:
[Conformance infrastructure](../wiki/reference/subsystems/conformance-infra.md).
