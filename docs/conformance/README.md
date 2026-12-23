# Conformance registers

To see where x3d-cpp stands, read the
[conformance status](https://delta9000.github.io/x3d-cpp/reference/conformance-status/)
page. The wiki build renders it from the files here. After an edit, run
`mise run conformance-gate`.

| File | Holds | Changed by |
|---|---|---|
| [findings.yaml](findings.yaml), [findings/](findings/) | Every behavioural finding with its clause, severity, status and evidence. A new finding goes in its own file in `findings/` | Hand |
| [profiles.yaml](profiles.yaml) | The component levels each X3D profile requires | Hand |
| [sai-services.yaml](sai-services.yaml) | The Browser and scene services that Scripts can call, with their tests | Hand |
| [requirements.json](requirements.json) | The number of normative sentences in each clause of the standard, by hash. See the [requirements register](../wiki/reference/requirements-register.md) | `scripts/requirements_register.py count` |
| [requirements-sources.json](requirements-sources.json) | Hashes and tables of the published pages of the standard, which the profile tables are checked against | `scripts/requirements_inventory.py` |
| [REPORT.md](REPORT.md), [report.json](report.json) | How many files of a public X3D corpus use only known nodes, fields and ROUTEs, from the last run against the full corpus | `python -m x3d_cpp_gen.conformance.report` with `X3D_CORPUS_DIR` |
| `model.json` | The findings joined with facts from the code, for tools. Not committed | `mise run conformance` |

- [Audit a requirement](../wiki/how-to/audit-a-requirement.md): add, close or
  defer a finding.
- [Conformance infrastructure](../wiki/reference/subsystems/conformance-infra.md):
  how the checks work and what they establish.
