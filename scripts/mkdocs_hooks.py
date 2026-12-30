"""mkdocs hooks for the wiki build.

on_pre_build renders the generated conformance pages (the node reference under
reference/nodes/, reference/conformance-status.md, reference/errata.md and
reference/spec-models/rules.md) plus docs/conformance/model.json from their
sources before mkdocs collects files.
They are not committed, so `mise run docs`, `mise run docs-build` and CI's
strict build each render them.

The other hooks derive navigation from the pages, so that adding one needs no
hand-kept list:

- on_files checks each page's frontmatter and fills the nav sections of the
  node reference and the decision records from their directories.
- on_page_markdown replaces `<!-- section-pages -->` on a landing page with a
  table of the pages in its nav section, and `<!-- decision-table -->` with the
  decision records and their status; appends the `related` pages that the text
  does not link; and sets how search ranks the page.
- on_post_template gives the "not found" page links to go on from.
- on_post_build publishes the Markdown of each page beside its HTML, at the
  page's path in docs/wiki, and lists the pages in llms.txt.
"""
from __future__ import annotations

import logging
import pathlib
import posixpath
import re
import sys

import yaml
from markdown import Markdown
from mkdocs.exceptions import PluginError

REPO = pathlib.Path(__file__).resolve().parents[1]
BLOB = "https://github.com/delta9000/x3d-cpp/blob/main/"
# A warning on this logger fails a strict build.
log = logging.getLogger("mkdocs.hooks.wiki")

NODES = "reference/nodes/"
NODE_INDEX = NODES + "index.md"
DECISIONS = "explanation/decisions/"
DECISION_INDEX = DECISIONS + "index.md"
DECISION_TEMPLATE = DECISIONS + "0000-template.md"
DECISIONS_PER_GROUP = 50

# Pages rendered by conformance_view.py; the date of their content is not known.
GENERATED = (NODES, "reference/conformance-status.md", "reference/errata.md", "reference/spec-models/rules.md")

# Rank long derived pages, decision records and templates below the page that
# states the behaviour, and rank the pages for the short queries "c api" and
# "cli" above the many titles with a word that starts with those letters. The
# first matching prefix applies.
SEARCH_BOOST = (
    ("reference/c-api/index.md", 4),
    ("reference/subsystems/cli-suite.md", 2),
    ("reference/spec-models/rules.md", 0.1),
    (DECISION_TEMPLATE, 0.1),
    ("reference/subsystems/_template.md", 0.1),
    (DECISIONS, 0.3),
)

STATUSES = ("Accepted", "Proposed", "Superseded", "Deprecated")

_nav: list = []
_meta: dict[str, dict] = {}
_markdown: dict[str, str] = {}


def on_pre_build(config, **kwargs) -> None:
    sys.path.insert(0, str(REPO / "scripts"))
    try:
        import conformance_view
    finally:
        sys.path.pop(0)
    if conformance_view.cmd_generate(REPO) != 0:
        raise PluginError("conformance_view.py generate failed; fix docs/conformance/findings.yaml")


def on_files(files, config, **kwargs):
    _meta.clear()
    for file in files.documentation_pages():
        _meta[file.src_uri] = read_frontmatter(file.src_uri, file.content_string)
    for uri, meta in _meta.items():
        for problem in frontmatter_problems(uri, meta, config.docs_dir):
            log.warning("%s: %s", uri, problem)
    _nav[:] = config.nav or []
    fill_section(_nav, NODE_INDEX, node_sections(_meta))
    fill_section(_nav, DECISION_INDEX, decision_sections(_meta))
    if config.nav:
        config.nav = _nav[:]
    return files


def on_page_markdown(markdown, page, config, files, **kwargs):
    uri = page.file.src_uri
    markdown = replace_marker(markdown, "section-pages",
                              lambda: section_pages(_nav, uri, _meta))
    markdown = replace_marker(markdown, "decision-table", lambda: decision_table(
        {u: files.get_file_from_path(u).content_string for u in decision_pages(_meta)}, _meta))
    for prefix, boost in SEARCH_BOOST:
        if uri.startswith(prefix):
            page.meta.setdefault("search", {"boost": boost})
            break
    _markdown[uri] = add_related(markdown, uri, _meta)
    return _markdown[uri]


def on_post_build(config, **kwargs):
    site = pathlib.Path(config.site_dir)
    includes = config.mdx_configs.get("pymdownx.snippets", {})
    for uri, markdown in _markdown.items():
        page = site / uri
        page.parent.mkdir(parents=True, exist_ok=True)
        page.write_text(with_snippets(markdown, includes).strip() + "\n", encoding="utf-8")
    (site / "llms.txt").write_text(
        llms_txt(_nav, _meta, config.site_name, config.site_description, config.site_url),
        encoding="utf-8")


def on_post_template(output, template_name, config, **kwargs):
    return not_found_page(output, config.site_url) if template_name == "404.html" else output


def not_found_page(html: str, site_url: str) -> str:
    """Add links to the theme's 404 page, which holds a heading alone.

    The server returns the page for any address, so its links are absolute.
    """
    links = "".join(f'<li><a href="{site_url}{path}">{title}</a></li>' for title, path in (
        ("Home", ""), ("Tutorials", "tutorials/"), ("How-to guides", "how-to/"),
        ("Reference", "reference/"), ("X3D nodes", "reference/nodes/"), ("Explanation", "explanation/")))
    page, found = re.subn(r"<h1>404 - Not found</h1>",
                          "<h1>Page not found</h1>\n<p>The page may have moved. Search for it above, "
                          f"or start from one of these:</p>\n<ul>{links}</ul>", html)
    if not found:
        log.warning("404.html: the theme's heading changed; update not_found_page")
    return page


# --- Frontmatter --------------------------------------------------------------

def read_frontmatter(uri: str, text: str) -> dict:
    """The page's frontmatter, or {"error": reason}.

    mkdocs prints a block it cannot parse as the first paragraph of the page.
    """
    match = re.match(r"---\n(.*?)\n---\n", text.lstrip("\ufeff"), re.S)
    if not match:
        return {"error": "no frontmatter block"}
    try:
        meta = yaml.safe_load(match[1])
    except yaml.YAMLError as error:
        mark = getattr(error, "problem_mark", None)
        line = f" on line {mark.line + 2}" if mark else ""
        return {"error": f"frontmatter is not valid YAML{line}; quote a value that contains a colon"}
    return meta if isinstance(meta, dict) else {"error": "frontmatter is not a mapping"}


def frontmatter_problems(uri: str, meta: dict, docs_dir: str) -> list[str]:
    if "error" in meta:
        return [meta["error"]]
    required = ["title", "summary", "tags", "related"]
    if not uri.startswith(GENERATED):
        required.append("updated")
    problems = [f"frontmatter has no `{key}`" for key in required if key not in meta]
    for target in meta.get("related") or []:
        if not (pathlib.Path(docs_dir) / posixpath.dirname(uri) / target).exists():
            problems.append(f"`related` names a missing page: {target}")
    return problems


def _title(meta: dict[str, dict], uri: str) -> str:
    return str(meta.get(uri, {}).get("title", uri))


# --- Nav ----------------------------------------------------------------------

def _entries(nav: list):
    """(title, value) of each nav entry; title is None for a bare page path."""
    for entry in nav:
        if isinstance(entry, dict):
            yield from entry.items()
        else:
            yield None, entry


def _index_of(children: list) -> str | None:
    """The section's landing page: an untitled index.md among its children."""
    return next((value for title, value in _entries(children)
                 if title is None and posixpath.basename(value) == "index.md"), None)


def find_section(nav: list, index: str) -> list | None:
    for _, value in _entries(nav):
        if isinstance(value, list):
            if _index_of(value) == index:
                return value
            found = find_section(value, index)
            if found is not None:
                return found
    return None


def fill_section(nav: list, index: str, children: list) -> None:
    section = find_section(nav, index)
    if section is not None:
        section[:] = [index, *children]


def node_sections(meta: dict[str, dict]) -> list:
    """One section per component, holding its node pages."""
    components: dict[str, list] = {}
    for uri in sorted(meta):
        if uri.startswith(NODES) and uri.count("/") == 3:
            components.setdefault(uri.split("/")[2], []).append(uri)
    sections = []
    for component, uris in components.items():
        index = f"{NODES}{component}/index.md"
        pages = [{_title(meta, uri): uri} for uri in uris if uri != index]
        sections.append({component: [index, *pages]})
    return sections


def decision_pages(meta: dict[str, dict]) -> list[str]:
    return sorted(uri for uri in meta
                  if re.match(re.escape(DECISIONS) + r"\d{4}-", uri) and uri != DECISION_TEMPLATE)


def _decision_number(uri: str) -> str:
    return posixpath.basename(uri)[:4]


def _decision_title(meta: dict[str, dict], uri: str) -> str:
    return re.sub(r"^ADR-\d{4}:\s*", "", _title(meta, uri))


def decision_sections(meta: dict[str, dict]) -> list:
    groups: dict[int, list[str]] = {}
    for uri in decision_pages(meta):
        groups.setdefault(int(_decision_number(uri)) // DECISIONS_PER_GROUP, []).append(uri)
    sections: list = [
        {f"{_decision_number(uris[0])} to {_decision_number(uris[-1])}":
            [{f"{_decision_number(uri)}: {_decision_title(meta, uri)}": uri} for uri in uris]}
        for uris in groups.values()]
    return [*sections, {"Template": DECISION_TEMPLATE}]


# --- Landing pages ------------------------------------------------------------

def replace_marker(markdown: str, name: str, render) -> str:
    """Replace a comment that stands on its own line."""
    return re.sub(rf"^<!-- {name} -->$", lambda _: render(), markdown, flags=re.M)


def _cell(text) -> str:
    return " ".join(str(text or "").split()).replace("|", "\\|")


def _link(title: str, target: str, source: str) -> str:
    return f"[{title}]({posixpath.relpath(target, posixpath.dirname(source))})"


def section_pages(nav: list, index: str, meta: dict[str, dict]) -> str:
    """Tables of the pages below `index` in the nav, one per nav group.

    A group with its own landing page gets a row for that page and its direct
    pages; the groups below it are listed on that landing page.
    """
    section = find_section(nav, index)
    if section is None:
        log.warning("%s: lists section pages but is not a section's index in the nav", index)
        return ""

    def row(title: str, uri: str) -> str:
        return f"| {_link(_cell(title), uri, index)} | {_cell(meta.get(uri, {}).get('summary'))} |"

    def table(children: list, skip: str | None = None) -> list[str]:
        rows = []
        for title, value in _entries(children):
            if isinstance(value, list):
                landing = _index_of(value)
                if landing:
                    rows.append(row(title, landing))
            elif value != skip:
                rows.append(row(title or _title(meta, value), value))
        return ["| Page | What it covers |", "|---|---|", *rows, ""] if rows else []

    direct = [entry for entry in section if not (isinstance(entry, dict)
              and isinstance(next(iter(entry.values())), list))]
    lines = table(direct, skip=index)
    for title, value in _entries(section):
        if isinstance(value, list):
            landing = _index_of(value)
            pages = value
            if landing:
                pages = [e for e in value if not (isinstance(e, dict)
                         and isinstance(next(iter(e.values())), list))]
            lines += [f"## {title}", "", *table(pages)]
    return "\n".join(lines).rstrip()


# --- Decision table -----------------------------------------------------------

def decision_status(text: str) -> str | None:
    """The status a record states, as Markdown with its links.

    Records state it under `## Status`, in a `- Status:` line, or in the first
    paragraph after the title.
    """
    body = re.sub(r"\A---\n.*?\n---\n", "", text, flags=re.S)
    for pattern in (r"^## Status\s+(.+?)(?:\n\s*\n|\Z)", r"^- Status:\s*(.+?)(?:\n- |\n\s*\n|\Z)",
                    r"^# [^\n]+\n\s*\n(.+?)(?:\n\s*\n|\Z)"):
        match = re.search(pattern, body, re.M | re.S)
        if not match:
            continue
        words = " ".join(match[1].replace("**", "").split())
        status = re.match(rf"({'|'.join(STATUSES)})\b", words)
        if not status:
            continue
        if status[1] == "Superseded":
            by = re.match(r"Superseded( in part)? by (\[ADR-\d{4}\]\([^)]+\))", words)
            return by[0] if by else status[1]
        return status[1]
    return None


def decision_table(texts: dict[str, str], meta: dict[str, dict]) -> str:
    lines = ["| ADR | Decision | Status |", "|---|---|---|"]
    for uri, text in texts.items():
        status = decision_status(text)
        if status is None:
            log.warning("%s: `## Status` does not start with one of %s", uri, ", ".join(STATUSES))
        title = _link(_cell(_decision_title(meta, uri)), uri, DECISION_INDEX)
        lines.append(f"| {_decision_number(uri)} | {title} | {status or ''} |")
    return "\n".join(lines)


# --- Related pages ------------------------------------------------------------

def _outside_code(markdown: str) -> str:
    """The text with fenced code blanked, at unchanged offsets."""
    return re.sub(r"^(```+|~~~+).*?^\1[^\n]*$", lambda m: re.sub(r"[^\n]", " ", m[0]),
                  markdown, flags=re.M | re.S)


def add_related(markdown: str, uri: str, meta: dict[str, dict]) -> str:
    """List the `related` pages that the text does not already link."""
    here = posixpath.dirname(uri)
    text = _outside_code(markdown)
    linked = {posixpath.normpath(posixpath.join(here, target.split("#")[0]))
              for target in re.findall(r"\]\(([^)\s]+)", text) if "://" not in target}
    bullets = []
    for target in meta.get(uri, {}).get("related") or []:
        page = posixpath.normpath(posixpath.join(here, target))
        if page in linked or page == uri:
            continue
        if page.startswith("../"):
            path = posixpath.normpath(posixpath.join("docs/wiki", page))
            if BLOB + path not in text:
                bullets.append(f"- [{posixpath.basename(path)}]({BLOB}{path})")
        else:
            bullets.append(f"- {_link(_title(meta, page), page, uri)}")
    if not bullets:
        return markdown
    headings = list(re.finditer(r"^## (.+)$", text, re.M))
    for heading, following in zip(headings, [*headings[1:], None]):
        if heading[1].startswith("Related"):
            end = following.start() if following else len(markdown)
            section = markdown[:end].rstrip()
            gap = "\n" if re.match(r"(- |  )", section.rsplit("\n", 1)[-1]) else "\n\n"
            return section + gap + "\n".join(bullets) + "\n\n" + markdown[end:]
    return markdown.rstrip() + "\n\n## Related\n\n" + "\n".join(bullets) + "\n"


# --- llms.txt -----------------------------------------------------------------

def with_snippets(markdown: str, settings: dict) -> str:
    """The text with the examples that pymdownx.snippets includes at render time."""
    md = Markdown(extensions=["pymdownx.snippets"], extension_configs={"pymdownx.snippets": settings})
    return "\n".join(md.preprocessors["snippet"].run(markdown.split("\n")))


def llms_txt(nav: list, meta: dict[str, dict], name: str, summary: str, site_url: str) -> str:
    """The page list of https://llmstxt.org: a heading per nav group, a line per page.

    The node pages and the decision records are reached from their index pages.
    """
    def line(uri: str) -> str:
        about = " ".join(str(meta.get(uri, {}).get("summary", "")).split())
        return f"- [{_title(meta, uri)}]({site_url}{uri})" + (f": {about}" if about else "")

    def pages(children: list):
        if _index_of(children) in (NODE_INDEX, DECISION_INDEX):
            children = [_index_of(children)]
        for _, value in _entries(children):
            if isinstance(value, list):
                yield from pages(value)
            else:
                yield value

    sections: dict[str, list[str]] = {}
    for tab, value in _entries(nav):
        if not isinstance(value, list):
            sections.setdefault("Start here", []).append(value)
            continue
        for title, child in _entries(value):
            if isinstance(child, list):
                sections.setdefault(f"{tab}: {title}", []).extend(pages(child))
            else:
                sections.setdefault(tab, []).append(child)
    text = [f"# {name}", "", f"> {summary}", "",
            "Each link is the Markdown of a page. The address without `.md`, or without "
            "`index.md`, is its web page.", ""]
    for title, uris in sections.items():
        text += [f"## {title}", "", *map(line, uris), ""]
    return "\n".join(text)
