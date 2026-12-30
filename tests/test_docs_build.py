"""Exercise documentation safeguards with the production MkDocs configuration.

Run with `uv run --group docs pytest tests/test_docs_build.py`.
"""
import importlib.util
import re
import subprocess
import sys
from pathlib import Path

import pytest
import yaml


pytest.importorskip("mkdocs", reason="requires the docs dependency group")
pytest.importorskip("material", reason="requires the docs dependency group")

REPO = Path(__file__).resolve().parent.parent


def build_docs(tmp_path, pages):
    docs = tmp_path / "docs"
    docs.mkdir()
    for name, content in pages.items():
        (docs / name).write_text(content, encoding="utf-8")
    config = tmp_path / "mkdocs.yml"
    config.write_text(yaml.safe_dump({
        "INHERIT": str(REPO / "mkdocs.yml"),
        "docs_dir": str(docs),
        "site_dir": str(tmp_path / "site"),
        "nav": [{"Home": "index.md"}],
        # The production hook renders the node reference into the real docs tree.
        "hooks": [],
    }), encoding="utf-8")
    return subprocess.run(
        [sys.executable, "-m", "mkdocs", "build", "--strict", "-f", str(config)],
        capture_output=True, text=True, timeout=30,
    )


@pytest.mark.parametrize("pages,diagnostic", [
    ({"index.md": "# Home\n[Missing heading](#missing-heading)\n"},
     "no such anchor"),
    ({"index.md": "# Home\n", "orphan.md": "# Orphan\n"}, "orphan.md"),
])
def test_strict_docs_build_rejects_missing_anchors_and_orphans(tmp_path, pages, diagnostic):
    result = build_docs(tmp_path, pages)
    output = result.stdout + result.stderr
    assert result.returncode != 0, output
    assert "WARNING" in output and diagnostic in output, output


def test_docs_build_publishes_markdown_and_llms_txt(tmp_path):
    front = "---\ntitle: {0}\nsummary: About {0}.\ntags: []\nupdated: 2026-01-01\nrelated: []\n---\n"
    (tmp_path / "example.cpp").write_text(
        "// --8<-- [start:part]\n  int included = 1;\n// --8<-- [end:part]\nint left_out;\n",
        encoding="utf-8")
    config = tmp_path / "mkdocs.yml"
    docs = tmp_path / "docs"
    (docs / "how-to").mkdir(parents=True)
    (docs / "index.md").write_text(
        front.format("Home") + "# Home\n\n[Task](how-to/task.md)\n", encoding="utf-8")
    (docs / "how-to/task.md").write_text(
        front.format("Task") + '# Task\n\n```cpp\n--8<-- "example.cpp:part"\n```\n', encoding="utf-8")
    hook = tmp_path / "hook.py"
    # The production hook without on_pre_build, which writes to the real docs tree.
    hook.write_text((REPO / "scripts/mkdocs_hooks.py").read_text(encoding="utf-8")
                    + "\ndel on_pre_build\n", encoding="utf-8")
    config.write_text(yaml.safe_dump({
        "site_name": "Wiki", "site_description": "All of it.", "site_url": "https://example.org/",
        "docs_dir": str(docs), "site_dir": str(tmp_path / "site"), "hooks": [str(hook)],
        "theme": {"name": "material"},
        "markdown_extensions": [{"pymdownx.snippets": {
            "base_path": [str(tmp_path)], "check_paths": True, "dedent_subsections": True}}],
        "nav": [{"Home": "index.md"}, {"How-to": [{"Work": [{"Task": "how-to/task.md"}]}]}],
    }), encoding="utf-8")
    result = subprocess.run(
        [sys.executable, "-m", "mkdocs", "build", "--strict", "-f", str(config)],
        capture_output=True, text=True, timeout=30)
    assert result.returncode == 0, result.stdout + result.stderr
    site = tmp_path / "site"
    assert (site / "how-to/task.md").read_text(encoding="utf-8") == (
        "# Task\n\n```cpp\nint included = 1;\n```\n")
    text = (site / "llms.txt").read_text(encoding="utf-8")
    assert text.startswith("# Wiki\n\n> All of it.\n")
    assert "## How-to: Work\n\n- [Task](https://example.org/how-to/task.md): About Task.\n" in text


def test_docs_build_emits_a_mermaid_diagram(tmp_path):
    result = build_docs(tmp_path, {
        "index.md": "# Home\n\n```mermaid\nflowchart TB\n  A --> B\n```\n",
    })
    assert result.returncode == 0, result.stdout + result.stderr
    html = (tmp_path / "site" / "index.html").read_text(encoding="utf-8")
    assert re.search(r'<pre\b[^>]*class="mermaid"', html)
    assert "flowchart TB" in html


# --- scripts/mkdocs_hooks.py --------------------------------------------------

@pytest.fixture(scope="module")
def hooks():
    spec = importlib.util.spec_from_file_location(
        "mkdocs_hooks", REPO / "scripts" / "mkdocs_hooks.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def test_frontmatter_with_an_unquoted_colon_is_reported(hooks, tmp_path):
    meta = hooks.read_frontmatter("a.md", "---\ntitle: A\nsummary: One: two\n---\n# A\n")
    (problem,) = hooks.frontmatter_problems("a.md", meta, str(tmp_path))
    assert "line 3" in problem and "quote" in problem


def test_missing_frontmatter_fields_and_related_pages_are_reported(hooks, tmp_path):
    meta = hooks.read_frontmatter(
        "a.md", "---\ntitle: A\ntags: []\nupdated: 2026-01-01\nrelated: [gone.md]\n---\n# A\n")
    problems = hooks.frontmatter_problems("a.md", meta, str(tmp_path))
    assert ["summary" in p or "gone.md" in p for p in problems] == [True, True]


def test_section_pages_lists_groups_and_links_nested_landing_pages(hooks):
    nav = [{"Guide": [
        "guide/index.md",
        {"Start": "guide/start.md"},
        {"Group": [{"One": "guide/one.md"}, {"Sub": ["guide/sub/index.md", {"Two": "guide/sub/two.md"}]}]},
        {"Own": ["guide/own/index.md", {"Three": "guide/own/three.md"},
                 {"Deep": [{"Four": "guide/own/four.md"}]}]},
    ]}]
    meta = {"guide/start.md": {"summary": "a | b"}, "guide/own/index.md": {"title": "Own pages"}}
    text = hooks.section_pages(nav, "guide/index.md", meta)
    assert "| [Start](start.md) | a \\| b |" in text
    assert text.index("## Group") < text.index("[One](one.md)") < text.index("[Sub](sub/index.md)")
    assert "two.md" not in text
    assert text.index("## Own") < text.index("[Own pages](own/index.md)") < text.index("own/three.md")
    assert "four.md" not in text


def test_generated_nav_sections_hold_every_decision_and_node(hooks):
    meta = {
        "explanation/decisions/0000-template.md": {"title": "ADR-NNNN: Title"},
        "explanation/decisions/0001-a.md": {"title": "ADR-0001: A"},
        "explanation/decisions/0051-b.md": {"title": "ADR-0051: B"},
        "reference/nodes/index.md": {"title": "Node reference"},
        "reference/nodes/Shape/index.md": {"title": "Shape component"},
        "reference/nodes/Shape/Shape.md": {"title": "Shape"},
    }
    assert hooks.decision_sections(meta) == [
        {"0001 to 0001": [{"0001: A": "explanation/decisions/0001-a.md"}]},
        {"0051 to 0051": [{"0051: B": "explanation/decisions/0051-b.md"}]},
        {"Template": "explanation/decisions/0000-template.md"},
    ]
    assert hooks.node_sections(meta) == [
        {"Shape": ["reference/nodes/Shape/index.md", {"Shape": "reference/nodes/Shape/Shape.md"}]}]


@pytest.mark.parametrize("body,status", [
    ("# T\n\n## Status\n\n**Accepted** (2026-01-01).\n\n## Context\n", "Accepted"),
    ("# T\n\n- Status: Superseded by [ADR-0002](0002-b.md) (2026),\n  which\n- Date: x\n",
     "Superseded by [ADR-0002](0002-b.md)"),
    ("# T\n\n## Status\n\nSuperseded in part by\n[ADR-0002](0002-b.md): the rest\n",
     "Superseded in part by [ADR-0002](0002-b.md)"),
    ("# T\n\nAccepted; implemented.\n\n## Context\n", "Accepted"),
    ("# T\n\n## Context\n\nWhy.\n", None),
])
def test_decision_status(hooks, body, status):
    assert hooks.decision_status("---\ntitle: T\n---\n\n" + body) == status


def test_related_pages_the_text_does_not_link_are_appended(hooks):
    meta = {"a/x.md": {"related": ["y.md", "../b/z.md", "../../conformance/findings.yaml"]},
            "a/y.md": {"title": "Y"}, "b/z.md": {"title": "Z"}}
    text = "# X\n\nSee [Y](y.md#part).\n\n```md\n[Z](../b/z.md)\n## Related\n```\n"
    result = hooks.add_related(text, "a/x.md", meta)
    assert result.startswith(text.rstrip())
    assert result[len(text.rstrip()):].split("\n") == [
        "", "", "## Related", "", "- [Z](../b/z.md)",
        "- [findings.yaml](https://github.com/delta9000/x3d-cpp/blob/main/docs/conformance/findings.yaml)",
        ""]


def test_related_pages_join_an_existing_related_list(hooks):
    meta = {"x.md": {"related": ["y.md"]}, "y.md": {"title": "Y"}}
    text = "# X\n\n## Related\n\n- [W](w.md)\n\n## Amendment\n\nText.\n"
    assert hooks.add_related(text, "x.md", meta) == (
        "# X\n\n## Related\n\n- [W](w.md)\n- [Y](y.md)\n\n## Amendment\n\nText.\n")


def test_marker_is_replaced_only_on_its_own_line(hooks):
    text = "| `<!-- section-pages -->` | x |\n\n<!-- section-pages -->\n"
    assert hooks.replace_marker(text, "section-pages", lambda: "T") == (
        "| `<!-- section-pages -->` | x |\n\nT\n")


def test_not_found_page_links_from_any_address(hooks, caplog):
    html = hooks.not_found_page("<h1>404 - Not found</h1>", "https://example.org/wiki/")
    assert "<h1>Page not found</h1>" in html
    assert '<a href="https://example.org/wiki/how-to/">How-to guides</a>' in html
    assert not caplog.records
    hooks.not_found_page("<h1>Other</h1>", "https://example.org/wiki/")
    assert "heading changed" in caplog.text


def test_llms_txt_lists_generated_sections_by_their_index_page(hooks):
    nodes, decisions = hooks.NODE_INDEX, hooks.DECISION_INDEX
    nav = [{"Reference": [{"X3D nodes": [{"Nodes": [nodes, {"Box": "reference/nodes/G/Box.md"}]}]}]},
           {"Explanation": [{"Decisions": [decisions, {"1": "explanation/decisions/0001-x.md"}]}]}]
    text = hooks.llms_txt(nav, {nodes: {"title": "Nodes", "summary": "All."}}, "W", "S", "https://e.org/")
    assert re.findall(r"\]\(https://e.org/(.*?)\)", text) == [nodes, decisions]
