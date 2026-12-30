"""The viewer archive holds what a page needs, and nothing of the demo site."""

import importlib.util
import zipfile
from pathlib import Path

import pytest

SCRIPT = Path(__file__).parents[1] / "scripts/package_viewer.py"
spec = importlib.util.spec_from_file_location("package_viewer", SCRIPT)
package_viewer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(package_viewer)


@pytest.fixture
def site(tmp_path):
    """The page modules of the repository, with stand-ins for what the build makes."""
    root, web = tmp_path / "site", Path(__file__).parents[1] / "examples/web/web"
    for source in web.rglob("*"):
        if source.is_file():
            copy = root / source.relative_to(web)
            copy.parent.mkdir(parents=True, exist_ok=True)
            copy.write_bytes(source.read_bytes())
    for name in [*package_viewer.NEEDED, "x3d_c.js", "font8x8.js", "x3d_viewer_pagejs.js", "x3d_viewer_pagejs.wasm"]:
        file = root / name
        file.parent.mkdir(parents=True, exist_ok=True)
        if not file.exists():
            file.write_text("")
    return root


def test_the_archive_holds_the_viewer_without_the_demo_site(site, tmp_path):
    archive = tmp_path / "download/x3d-viewer.zip"
    package_viewer.pack(site, archive, "0123abc")
    with zipfile.ZipFile(archive) as packed:
        names = packed.namelist()
        assert "0123abc" in packed.read("x3d-viewer/README.txt").decode()
    assert all(name.startswith("x3d-viewer/") for name in names)
    inside = {name.removeprefix("x3d-viewer/") for name in names}
    assert package_viewer.NEEDED <= inside
    assert not inside & package_viewer.LEFT_OUT
    assert not any(name.startswith("worlds/") for name in inside)


def test_a_missing_import_or_build_product_is_an_error(site):
    (site / "webgpu/view.js").rename(site / "webgpu/other.js")
    with pytest.raises(SystemExit, match="imports"):
        package_viewer.wanted(site)
    (site / "x3d_viewer.wasm").unlink()
    with pytest.raises(SystemExit, match="x3d_viewer.wasm"):
        package_viewer.wanted(site)
