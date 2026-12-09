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


def test_obligation_audit_validates_committed_records(capsys) -> None:
    args = type("Args", (), {"unmapped": False, "spec": None, "complete": True})()
    assert reg.cmd_audit(args) == 0
    out = capsys.readouterr().out
    assert "Obligation audit:" in out and "0 unmapped of 700" in out
    assert "Official sources awaiting full review: 0" in out


def test_obligation_audit_catches_invalid_source_and_evidence() -> None:
    source = "31.2.4.2@b9b3daf13410"
    test = "model:ShaderProgramSources.language"
    row = {"id": "shader", "source": source, "status": "verified", "surface": "host",
           "summary": "Example audited behavior", "evidence": [test]}
    assert reg.audit_errors([row], {source}, {"31.2.4.2"}, {}, {test}) == []
    broken = dict(row, source="31.2.4.1@b9b3daf13410", evidence=["model:Missing.rule"])
    errors = reg.audit_errors([row, broken], {source}, {"31.2.4.2"}, {}, {test})
    assert any("duplicate obligation id" in error for error in errors)
    assert any("unknown source locator" in error for error in errors)
    assert any("unknown test evidence" in error for error in errors)


def test_obligation_audit_does_not_treat_a_finding_as_verification() -> None:
    row = {"id": "ordinal", "source": "35.4.2/layers/first-ordinal", "status": "verified",
           "surface": "runtime", "summary": "An explicit layer ordinal", "finding": "LAY-ORDINAL-BASE"}
    findings = {"LAY-ORDINAL-BASE": {"kind": "deviation"}}
    errors = reg.audit_errors([row], set(), {"35.4.2"}, findings, set())
    assert errors == ["ordinal: verified obligation needs test evidence"]
    deviation = dict(row, status="deviation", remaining="Retain compatibility.")
    assert reg.audit_errors([deviation], set(), {"35.4.2"}, findings, set()) == []


def test_obligation_audit_accepts_only_known_legacy_sentences() -> None:
    source = "31.4.2@aecb535c4aeb"
    row = {"id": "attribute-count", "source": "31.4.2/prose/2", "status": "gap",
           "surface": "document", "summary": "Attribute values form whole tuples.",
           "remaining": "Verify the authored tuple count.", "legacy": [source]}
    assert reg.audit_errors([row], {source}, {"31.4.2"}, {}, set()) == []
    assert reg.audit_errors([row], set(), {"31.4.2"}, {}, set()) == [
        f"attribute-count: unknown legacy sentence {source!r}"
    ]


def test_official_inventory_covers_every_part_one_chapter_and_annex() -> None:
    from scripts import requirements_inventory as inventory

    data = json.loads(inventory.MANIFEST.read_text())
    assert data["standard"] == reg.STANDARD
    assert {entry["scope"] for entry in data["sources"] if entry["scope"]} == inventory.EXPECTED
    assert set(data["component_names"]) == {f"{i}.1.1" for i in range(7, 43)}
    assert data["component_names"]["26.1.1"] == "HAnim"


def test_html_review_indexes_nested_prose_tables_and_grammar() -> None:
    from lxml import html
    from scripts import requirements_inventory as inventory

    doc = html.fromstring("""
        <html><body><h2>6.2.1 File</h2><p>Plain prose <em>with emphasis</em>.</p>
        <ul><li>Outer rule<ol><li>Nested rule</li></ol></li></ul>
        <pre>node foo 0</pre>
        <p>Table 6.8 — Test data</p>
        <table><tr><td>Foo <ol><li>Inside table</li></ol></td><td>Bar</td></tr></table>
        </body></html>""")
    units = list(inventory.review_units(doc, "6"))
    assert units == [
        ("6.2.1/prose/1", "prose", "Plain prose with emphasis."),
        ("6.2.1/prose/2", "prose", "Outer rule"),
        ("6.2.1/prose/3", "prose", "Nested rule"),
        ("6.2.1/grammar/1", "grammar", "node foo 0"),
        ("6.2.1/prose/4", "prose", "Table 6.8 — Test data"),
        ("6.2.1/table-6.8/1", "table", "Foo Inside table | Bar"),
    ]


def test_all_full_profile_capacity_rows_have_a_disposition() -> None:
    import yaml
    rows = yaml.safe_load(reg.OBLIGATIONS.read_text())
    represented = {int(row["source"].split("/")[2]) for row in rows
                   if row["source"].startswith("F.6/table-F.4/")}
    # The published table has one header followed by these 51 numbered review rows.
    assert represented == set(range(2, 53))


def test_source_review_is_pinned_to_the_published_hash() -> None:
    inventory = {"sources": [{"scope": "6", "sha256": "abc"}, {"scope": "F", "sha256": "def"}]}
    reviews = {"6": {"sha256": "abc", "summary": "Reviewed everything in this source."}}
    assert reg.reviewed_sources(inventory, reviews) == ({"F"}, [])
    reviews["6"]["sha256"] = "changed"
    pending, errors = reg.reviewed_sources(inventory, reviews)
    assert pending == {"6", "F"}
    assert errors == ["source '6': missing review summary or mismatched source hash"]
