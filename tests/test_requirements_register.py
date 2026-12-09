"""The requirements register: its format and its counting rules (no copy of the standard needed)."""

from __future__ import annotations

import json
import re

from scripts import requirements_register as reg


def test_every_register_clause_is_a_clause_of_the_standard() -> None:
    data = json.loads(reg.REGISTER.read_text())
    known = json.loads(reg.CLAUSES.read_text())
    assert data["standard"] == reg.STANDARD
    assert set(data["clauses"]) <= set(known)
    assert list(data["clauses"]) == sorted(data["clauses"], key=reg.key)
    hashes = [h for hs in data["clauses"].values() for h in hs]
    assert len(hashes) == data["sentences"] and all(re.fullmatch(r"[0-9a-f]{12}", h) for h in hashes)


def test_notes_and_code_are_not_counted_and_sentences_split(tmp_path) -> None:
    (tmp_path / "components").mkdir()
    (tmp_path / "concepts.md").write_text(
        "# 4 Concepts\n\n## 4.4.3 DEF/USE semantics\n\n"
        "A name shall be unique. It is a label; it shall not change. Nothing here.\n\n"
        "NOTE  A browser shall not be bound by a note.\n\n"
        "```\nshall in code\n```\n\n"
        "## 4.4.4 Prototype semantics\n\nNo requirement.\n")
    found = reg.count(tmp_path)
    assert list(found) == ["4.4.3"] and len(found["4.4.3"]) == 2


def test_a_citation_of_a_subclause_cites_the_clause() -> None:
    table = {"8.4.1": {"TimeSensor"}, "8.40": {"Other"}, "8": {"Chapter"}}
    assert reg.within("8.4", table) == {"TimeSensor"}
    assert reg.within("8.4.1", table) == {"TimeSensor"}


def test_the_report_runs_on_the_committed_register(capsys) -> None:
    assert reg.cmd_report(type("Args", (), {"verbose": False})()) == 0
    out = capsys.readouterr().out
    assert "normative sentences" in out and "nothing cites the clause" in out


def test_scene_citations_decode_yaml_and_only_use_spec_and_expectation_rationales(tmp_path, monkeypatch):
    folder = tmp_path / "Shaders"
    folder.mkdir()
    (folder / "example.yaml").write_text(json.dumps({
        "title": "Ignore §99.1 in this title",
        "spec": ["§31.4.6 ProgramShader"],
        "expect": [{"why": "The declared stage follows §31.4.8."}],
    }))
    monkeypatch.setattr(reg, "SCENES", tmp_path)
    assert reg.scene_citations() == {
        "31.4.6": {"Shaders/example"},
        "31.4.8": {"Shaders/example"},
    }
