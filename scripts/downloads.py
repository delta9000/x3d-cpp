#!/usr/bin/env python3
"""Put the newest development builds on the site: the desktop browser, the tools and the Python packages.

    downloads.py _site/download

Takes each system's packages from the newest scheduled or manual CI run of `main`
that kept them, lists the browser viewer's archive if the folder has it, and writes a page with their dates, sizes and checksums, and the
checksums again as SHA256SUMS. pip reads the page too (`--find-links`). A system
without a package is named as such. Needs `gh` with GH_TOKEN and
GITHUB_REPOSITORY. The Pages workflow runs it.
"""

import hashlib
import html
import json
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

WORKFLOW = ".github/workflows/ci.yml"
EVENTS = ("schedule", "workflow_dispatch")
# The artifact, and what is offered from it.
BROWSER = [
    ("Linux", "x3d-browser-linux-x86_64", [
        (r"x3d-browser_[\w.]+_amd64\.deb", "Ubuntu 24.04, Debian 13 or later, x86_64"),
        (r"x3d-browser-[\w.]+-linux-x86_64\.tar\.gz", "Fedora 40 and others with glibc 2.39 or later, x86_64"),
    ]),
    ("macOS", "x3d-browser-macos-arm64", [
        (r"x3d-browser-[\w.]+-macos-arm64\.dmg", "Apple silicon, macOS 13.3 or later"),
    ]),
    ("Windows", "x3d-browser-windows-x86_64", [
        (r"x3d-browser-[\w.]+-windows-x86_64-setup\.exe", "Installer, 64-bit Windows 10 1809 or later"),
        (r"x3d-browser-[\w.]+-windows-x86_64\.zip", "The same without installing"),
    ]),
]
WHEEL = r"x3d_c-[\w.]+-py3-none-"
TOOLS = [
    ("Linux x86_64", "x3d-tools-linux-x86_64", [
        (r"x3d-tools-linux-x86_64\.tar\.gz", "Tools, glibc 2.35 or later"),
        (WHEEL + r"manylinux_2_\d+_x86_64\.whl", "Python package with the C library"),
        (r"x3drc-[\w.]+-py3-none-any\.whl", "X3DRC client and MCP adapter in Python, for every system"),
    ]),
    ("Linux arm64", "x3d-tools-linux-arm64", [
        (r"x3d-tools-linux-arm64\.tar\.gz", "Tools, glibc 2.35 or later"),
        (WHEEL + r"manylinux_2_\d+_aarch64\.whl", "Python package with the C library"),
    ]),
    ("macOS", "x3d-tools-macos-arm64", [
        (r"x3d-tools-macos-arm64\.tar\.gz", "Tools, Apple silicon, macOS 13.3 or later"),
        (WHEEL + r"macosx_13_0_arm64\.whl", "Python package with the C library"),
    ]),
    ("Windows", "x3d-tools-windows-x86_64", [
        (r"x3d-tools-windows-x86_64\.zip", "Tools, 64-bit Windows 10 or later"),
        (WHEEL + r"win_amd64\.whl", "Python package with the C library"),
    ]),
]
GUIDE = "../how-to/use-the-desktop-browser/"
TOOLS_GUIDE = "../how-to/get-the-tools/"
VIEWER = "x3d-viewer.zip"
VIEWER_GUIDE = "../how-to/put-a-world-on-your-web-page/"
# Without --no-index pip would also take a package of the same name from PyPI, where these are not.
PIP = "pip install --no-index --find-links https://delta9000.github.io/x3d-cpp/download/ x3d-c x3drc"


def newest(artifacts, run_of):
    """The newest artifact (newest first) from a full run of the repository's own main."""
    for artifact in artifacts:
        run = artifact["workflow_run"]
        # A fork's pull request can come from a branch that is called main too.
        ours = run["head_repository_id"] == run["repository_id"] and run["head_branch"] == "main"
        if artifact["expired"] or not ours:
            continue
        run = run_of(run["id"])
        if run["path"] == WORKFLOW and run["event"] in EVENTS:
            return artifact
    return None


def unpack(archive, patterns, folder):
    """Writes the wanted files of an artifact into the folder: (name, label, size, sha256)."""
    files = []
    with zipfile.ZipFile(archive) as packed:
        for pattern, label in patterns:
            names = [name for name in packed.namelist() if re.fullmatch(pattern, name)]
            if len(names) != 1:
                sys.exit(f"{archive}: {len(names)} files match {pattern}")
            data = packed.read(names[0])
            (folder / names[0]).write_bytes(data)
            files.append((names[0], label, len(data), hashlib.sha256(data).hexdigest()))
    return files


def section(systems, repo):
    """The list of [(system, artifact or None, files)]."""
    parts = []
    for system, artifact, files in systems:
        parts.append(f"<h3>{system}</h3>")
        if artifact is None:
            parts.append("<p>There is no package at the moment.</p>")
            continue
        sha = artifact["workflow_run"]["head_sha"]
        parts.append("<ul>")
        for name, label, size, digest in files:
            name = html.escape(name)
            # pip checks what it downloads against the address's checksum.
            address = f"{name}#sha256={digest}" if name.endswith(".whl") else name
            parts.append(
                f'<li><a href="{address}">{name}</a> ({size_text(size)}): {label}'
                f"<br><small>SHA-256 <code>{digest}</code></small></li>"
            )
        parts.append("</ul>")
        parts.append(
            f'<p><small>Built on {artifact["created_at"][:10]} from commit '
            f'<a href="https://github.com/{repo}/commit/{sha}"><code>{sha[:9]}</code></a>.</small></p>'
        )
    return "\n".join(parts)


def size_text(size):
    return f"{size / 1e6:.0f} MB" if size >= 1e6 else f"{size / 1e3:.0f} kB"


def viewer_section(viewer):
    """The browser viewer's (name, size, sha256), which the Pages build made from the site's own commit."""
    if viewer is None:
        return ""
    name, size, digest = viewer
    return f"""<h2 id="viewer">Browser viewer for your own web page</h2>
<p>The <code>&lt;x3d-viewer&gt;</code> element with its WebAssembly runtime. The
<a href="{VIEWER_GUIDE}">guide</a> shows how to put a world on a page.</p>
<ul><li><a href="{name}">{name}</a> ({size_text(size)}): static files for any web server
<br><small>SHA-256 <code>{digest}</code></small></li></ul>"""


def page(browser, tools, repo, viewer=None):
    """The page for both lists of [(system, artifact or None, files)], and the viewer if it was built."""
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>x3d-cpp development builds</title>
<style>
:root {{ color-scheme: light dark; }}
body {{ font: 16px/1.5 system-ui, sans-serif; max-width: 44rem; margin: 2rem auto; padding: 0 1rem; }}
code {{ overflow-wrap: anywhere; }}
li {{ margin: .5rem 0; }}
pre {{ overflow-x: auto; }}
</style>
</head>
<body>
<h1>x3d-cpp development builds</h1>
<p><strong>These are development builds, not releases:</strong> CI makes them from the newest source,
and they can break from one day to the next. No certificate signs them. <a href="SHA256SUMS">SHA256SUMS</a>
has all the checksums.</p>
<h2>X3D Browser</h2>
<p>X3D Browser opens X3D, VRML and glTF worlds in a window of its own. macOS and Windows ask before the
first start: the <a href="{GUIDE}">guide</a> shows how to install and start it.</p>
{section(browser, repo)}
{viewer_section(viewer)}
<h2 id="tools">Command-line tools and Python packages</h2>
<p>The <code>x3d</code> tool checks, converts and runs worlds, and <code>x3drc-serve</code> lets
programs and AI agents control one. The <a href="{TOOLS_GUIDE}">guide</a> has the commands for each system.
pip picks the Python packages for yours:</p>
<pre><code>{PIP}</code></pre>
{section(tools, repo)}
<p><a href="../">Documentation</a> · <a href="https://github.com/{repo}">Source</a></p>
</body>
</html>
"""


def gh(path):
    return json.loads(subprocess.run(["gh", "api", path], check=True, capture_output=True, text=True).stdout)


def collect(systems, folder, repo):
    """Unpacks the newest packages of each system: [(system, artifact or None, files)]."""
    found = []
    for system, name, patterns in systems:
        listed = gh(f"repos/{repo}/actions/artifacts?name={name}&per_page=100")["artifacts"]
        listed.sort(key=lambda artifact: artifact["created_at"], reverse=True)
        artifact = newest(listed, lambda run: gh(f"repos/{repo}/actions/runs/{run}"))
        files = []
        if artifact:
            with tempfile.TemporaryFile() as archive:
                path = f"repos/{repo}/actions/artifacts/{artifact['id']}/zip"
                subprocess.run(["gh", "api", path], check=True, stdout=archive)
                files = unpack(archive, patterns, folder)
        found.append((system, artifact, files))
        print(f"{name}: {', '.join(f[0] for f in files) or 'no package'}")
    return found


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder, repo = Path(sys.argv[1]), os.environ["GITHUB_REPOSITORY"]
    folder.mkdir(parents=True, exist_ok=True)
    browser, tools = collect(BROWSER, folder, repo), collect(TOOLS, folder, repo)
    viewer = None
    if (folder / VIEWER).exists():
        data = (folder / VIEWER).read_bytes()
        viewer = (VIEWER, len(data), hashlib.sha256(data).hexdigest())
    (folder / "index.html").write_text(page(browser, tools, repo, viewer), encoding="utf-8")
    sums = [f"{digest}  {name}\n" for _, _, files in browser + tools for name, _, _, digest in files]
    if viewer:
        sums.append(f"{viewer[2]}  {VIEWER}\n")
    (folder / "SHA256SUMS").write_text("".join(sums), encoding="utf-8")


if __name__ == "__main__":
    main()
