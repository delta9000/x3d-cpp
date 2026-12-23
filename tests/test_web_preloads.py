"""gen_preloads.py: the links a staged viewer page gets."""
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TOOL = REPO / "examples/web/gen_preloads.py"
WEB = REPO / "examples/web/web"


def run(site, *pages):
    return subprocess.run([sys.executable, str(TOOL), str(site), *pages], capture_output=True, text=True)


def write(site, files):
    for name, text in files.items():
        (site / name).parent.mkdir(parents=True, exist_ok=True)
        (site / name).write_text(text)


def links(page):
    return re.findall(r'<link rel="(\w+)" href="([^"]+)"', page.read_text())


SITE = {
    "x3d_viewer.js": "export default 1;\n",
    "x3d_viewer.wasm": "",
    "a.js": "// import './gone.js';\nimport {\n  b,\n} from './gpu/b.js';\nexport { c } from './c.js';\nimport './c.js';\n",
    "gpu/b.js": "import { c } from '../c.js';\nexport const b = await import('./lazy.js');\n",
    "c.js": "export const c = \"from './text.js'\";\n",
    "page.html": "<title>t</title>\n<script type=\"module\" src=\"./a.js\"></script>\n",
    "inline.html": "<title>t</title>\n<script type=\"module\">\nimport './c.js';\n</script>\n",
}
RUNTIME = [("preload", "x3d_viewer.wasm")]


def test_a_page_names_its_static_imports_and_the_runtime(tmp_path):
    write(tmp_path, SITE)
    for _ in range(2):   # a second run replaces the links
        assert run(tmp_path, "page.html", "inline.html").returncode == 0
        assert links(tmp_path / "page.html") == RUNTIME + [
            ("modulepreload", m) for m in ("a.js", "x3d_viewer.js", "gpu/b.js", "c.js")]
        assert links(tmp_path / "inline.html") == RUNTIME + [
            ("modulepreload", m) for m in ("c.js", "x3d_viewer.js")]


def test_an_import_of_a_missing_file_is_an_error(tmp_path):
    write(tmp_path, {**SITE, "c.js": "import './gone.js';\n"})
    result = run(tmp_path, "page.html")
    assert result.returncode != 0 and "gone.js" in result.stderr


def test_the_staged_pages_get_every_module_they_import(tmp_path):
    """The pages mise.toml stages, against an independent reading of their imports."""
    task = re.search(r"gen_preloads\.py build-web/site (.+)", (REPO / "mise.toml").read_text())
    pages = task[1].split()
    write(tmp_path, {str(f.relative_to(WEB)): f.read_text() for f in WEB.rglob("*") if f.suffix in (".js", ".html")})
    write(tmp_path, {f: "" for f in ("x3d_c.js", "x3d_viewer.js", "x3d_viewer.wasm", "webgpu/shaders.js", "font8x8.js")})
    assert run(tmp_path, *pages).returncode == 0
    for page in pages:
        named = {href for rel, href in links(tmp_path / page) if rel == "modulepreload"}
        for module in named:
            text = (tmp_path / module).read_text()
            for target in re.findall(r"^(?:import|export|\}).*from '(\.[^']+)';", text, re.M):
                resolved = ((tmp_path / module).parent / target).resolve().relative_to(tmp_path.resolve())
                assert resolved.as_posix() in named, f"{page}: {module} imports {target}"
