#!/usr/bin/env python3
"""Pack the browser viewer for a web page that embeds it.

    package_viewer.py SITE x3d-viewer.zip

SITE is what `mise run web` stages. The archive holds one folder, x3d-viewer/, with
the modules, the WebAssembly runtimes and the licences, without the demo pages and
worlds, and a README.txt that names the commit. A module that imports a file the
archive would not hold is an error. `mise run pages-site` runs it for the download page.
"""

import posixpath
import re
import subprocess
import sys
import time
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FOLDER = "x3d-viewer"
# Pages of the demo site, the CLI and the renderer checks, and what only they use.
LEFT_OUT = {
    "index.html", "playground.html", "playground.js", "render.html", "tiles.html", "tiles.js",
    "x3d-lesson.js", "x3d-view.html", "x3d-view.js",
}
NEEDED = {
    "x3d-element.js", "x3d_viewer.js", "x3d_viewer.wasm", "embed.html", "webgpu/shaders.js", "webgpu/glsl.wasm",
    "webgl/shaders.js", "webgl/glsl.wasm",
    "licences/LICENSE", "licences/NOTICE", "licences/third-party.txt",
}
IMPORT = re.compile(r"""(?:\bfrom|\bimport)\s*\(?\s*['"](\.{1,2}/[^'"]+)['"]""")
README = """x3d-cpp browser viewer, development build of commit {commit}

Copy this folder into your site and serve it over https (over plain http it draws with WebGL2):

    <script type="module" src="x3d-viewer/x3d-element.js"></script>
    <x3d-viewer src="scene.x3d" style="height: 400px"></x3d-viewer>

Guide: https://delta9000.github.io/x3d-cpp/how-to/put-a-world-on-your-web-page/
Licences: licences/
"""


def wanted(site):
    """The files of the site that the archive holds, as {name: path}."""
    files = {p.relative_to(site).as_posix(): p for p in sorted(site.rglob("*")) if p.is_file()}
    files = {name: path for name, path in files.items() if name not in LEFT_OUT and not name.startswith("worlds/")}
    if missing := NEEDED - files.keys():
        sys.exit(f"{site} has no {', '.join(sorted(missing))}: run `mise run web`")
    for name, path in files.items():
        if path.suffix not in (".js", ".html"):
            continue
        for target in IMPORT.findall(path.read_text(encoding="utf-8")):
            if posixpath.normpath(posixpath.join(posixpath.dirname(name), target)) not in files:
                sys.exit(f"{name} imports {target}, which the archive would not hold")
    return files


def pack(site, archive, commit):
    files = wanted(site)
    archive.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as out:
        readme = zipfile.ZipInfo(f"{FOLDER}/README.txt", time.localtime()[:6])
        readme.external_attr = 0o644 << 16   # writestr's default lets only the owner read it
        out.writestr(readme, README.format(commit=commit), zipfile.ZIP_DEFLATED)
        for name, path in files.items():
            out.write(path, f"{FOLDER}/{name}")
    print(f"{archive}: {len(files) + 1} files, {archive.stat().st_size / 1e6:.1f} MB")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    commit = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, check=True, capture_output=True, text=True)
    pack(Path(sys.argv[1]), Path(sys.argv[2]), commit.stdout.strip())


if __name__ == "__main__":
    main()
