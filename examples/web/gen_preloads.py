#!/usr/bin/env python3
"""Tell a staged viewer page what it will need, so the browser fetches it all at once.

  gen_preloads.py SITE PAGE.html...

Without this a page finds its files one import at a time, and asks for the wasm runtime only when
every module has arrived. For each page this walks the static imports of its module scripts, adds
the runtime module `loadRuntime` imports (RUNTIME.js and RUNTIME.wasm, x3d_viewer), and writes a
modulepreload or preload link for each file after the page's <title>. Running it again replaces
the links. An import that names no file in SITE is an error.
"""
import re
import sys
from pathlib import Path

RUNTIME = "x3d_viewer"
IMPORT = re.compile(r"""^\s*(?:import\s*(?:[\w*{][^'";()=]*?\bfrom\s*)?|export\s*[*{][^'";()=]*?\bfrom\s*)(['"])(\.[^'"]+)\1""", re.M)
SCRIPT = re.compile(r"""<script\s+type="module"(?:\s+src="([^"]+)")?\s*>(.*?)</script>""", re.S)
BLOCK = re.compile(r"\n<!-- preloads -->.*?<!-- /preloads -->", re.S)


def imports(text: str, folder: Path) -> list[Path]:
    return [(folder / m[2]).resolve() for m in IMPORT.finditer(text)]


def module_graph(roots: list[Path]) -> list[Path]:
    """The modules `roots` load, breadth first, each once."""
    found = list(dict.fromkeys(roots))
    for module in found:
        if not module.is_file():
            sys.exit(f"gen_preloads: no {module}")
        found += [m for m in dict.fromkeys(imports(module.read_text(), module.parent)) if m not in found]
    return found


def add_preloads(site: Path, page: Path) -> None:
    html = BLOCK.sub("", page.read_text())
    roots = []
    for src, body in SCRIPT.findall(html):
        roots += [(page.parent / src).resolve()] if src else imports(body, page.parent)
    if not roots:
        sys.exit(f"gen_preloads: {page} has no module script")
    # The wasm goes first: it is most of the download.
    runtime, wasm = (site.resolve() / f"{RUNTIME}{ext}" for ext in (".js", ".wasm"))
    if not wasm.is_file():
        sys.exit(f"gen_preloads: no {wasm}")
    href = lambda file: file.relative_to(page.parent.resolve()).as_posix()
    links = [f'<link rel="preload" href="{href(wasm)}" as="fetch" type="application/wasm" crossorigin>']
    links += [f'<link rel="modulepreload" href="{href(m)}">' for m in module_graph([*roots, runtime])]
    html, count = re.subn(r"</title>", lambda m: "\n".join([m[0], "<!-- preloads -->", *links, "<!-- /preloads -->"]), html, count=1)
    if not count:
        sys.exit(f"gen_preloads: {page} has no <title>")
    page.write_text(html)


def main() -> None:
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    site = Path(sys.argv[1])
    for name in sys.argv[2:]:
        add_preloads(site, site / name)


if __name__ == "__main__":
    main()
