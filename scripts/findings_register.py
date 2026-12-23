"""Read the findings register: docs/conformance/findings.yaml and the files in
docs/conformance/findings/.

Each change adds its findings in a file of its own, so parallel branches do not
conflict at the end of one file.
"""

import pathlib

import yaml

REGISTER = pathlib.Path(__file__).resolve().parent.parent / "docs" / "conformance" / "findings.yaml"


def load_findings(path: pathlib.Path = REGISTER) -> list[dict]:
    """The findings of `path`, then those of the directory named like it."""
    findings = []
    for source in [path, *sorted(path.with_suffix("").glob("*.yaml"))]:
        data = (yaml.safe_load(source.read_text(encoding="utf-8")) if source.exists() else None) or []
        if not isinstance(data, list):
            raise ValueError(
                f"{source}: top-level YAML must be a list of findings, got {type(data).__name__}"
            )
        findings += data
    return findings
