"""The download page takes packages of main only, and pip can read it."""

import importlib.util
import zipfile
from pathlib import Path

import pytest

SCRIPT = Path(__file__).parents[1] / "scripts/downloads.py"
spec = importlib.util.spec_from_file_location("downloads", SCRIPT)
downloads = importlib.util.module_from_spec(spec)
spec.loader.exec_module(downloads)


def artifact(run, branch="main", fork=False, expired=False):
    return {
        "id": run,
        "expired": expired,
        "created_at": "2026-12-25T07:40:00Z",
        "workflow_run": {
            "id": run,
            "head_branch": branch,
            "head_sha": "0123456789abcdef",
            "repository_id": 1,
            "head_repository_id": 2 if fork else 1,
        },
    }


def test_only_full_runs_of_the_repositorys_main_count():
    runs = {
        5: {"path": downloads.WORKFLOW, "event": "pull_request"},
        6: {"path": ".github/workflows/other.yml", "event": "schedule"},
        7: {"path": downloads.WORKFLOW, "event": "schedule"},
        8: {"path": downloads.WORKFLOW, "event": "workflow_dispatch"},
    }
    listed = [
        artifact(1, branch="topic"),
        artifact(2, fork=True),
        artifact(3, expired=True),
        artifact(5),
        artifact(6),
        artifact(7),
        artifact(8),
    ]
    assert downloads.newest(listed, runs.__getitem__)["id"] == 7
    assert downloads.newest(listed[:5], runs.__getitem__) is None


NAMES = {
    "x3d-browser-linux-x86_64": ["x3d-browser_0.1.0_amd64.deb", "x3d-browser-0.1.0-linux-x86_64.tar.gz"],
    "x3d-browser-macos-arm64": ["x3d-browser-0.1.0-macos-arm64.dmg"],
    "x3d-browser-windows-x86_64": [
        "x3d-browser-0.1.0-windows-x86_64-setup.exe", "x3d-browser-0.1.0-windows-x86_64.zip"],
    "x3d-tools-linux-x86_64": [
        "x3d-tools-linux-x86_64.tar.gz", "x3d_c-0.1.0.dev202612290717-py3-none-manylinux_2_35_x86_64.whl",
        "x3drc-0.2.0.dev202612290717-py3-none-any.whl"],
    "x3d-tools-linux-arm64": [
        "x3d-tools-linux-arm64.tar.gz", "x3d_c-0.1.0.dev202612290717-py3-none-manylinux_2_35_aarch64.whl"],
    "x3d-tools-macos-arm64": [
        "x3d-tools-macos-arm64.tar.gz", "x3d_c-0.1.0.dev202612290717-py3-none-macosx_13_0_arm64.whl"],
    "x3d-tools-windows-x86_64": [
        "x3d-tools-windows-x86_64.zip", "x3d_c-0.1.0.dev202612290717-py3-none-win_amd64.whl"],
}


def test_the_page_links_what_was_unpacked(tmp_path):
    def unpacked(listed):
        systems = []
        for system, name, patterns in listed:
            archive = tmp_path / f"{name}.artifact"
            with zipfile.ZipFile(archive, "w") as packed:
                for file in [*NAMES[name], "../elsewhere", "notes.txt"]:
                    packed.writestr(file, file)
            files = downloads.unpack(archive, patterns, tmp_path)
            assert [f[0] for f in files] == NAMES[name]
            assert all((tmp_path / file).read_text() == file for file in NAMES[name])
            systems.append((system, artifact(7), files))
        return systems

    browser, tools = unpacked(downloads.BROWSER), unpacked(downloads.TOOLS)
    text = downloads.page(browser, tools, "a/b")
    for _, _, files in browser + tools:
        for name, _, _, digest in files:
            address = f"{name}#sha256={digest}" if name.endswith(".whl") else name
            assert f'href="{address}"' in text and digest in text
    assert "2026-12-25" in text and "/a/b/commit/0123456789abcdef" in text
    assert "no package" not in text
    assert "development builds, not releases" in " ".join(text.split())
    assert "no package" in downloads.page([("Linux", None, [])], tools, "a/b")


def test_the_page_offers_the_viewer_only_when_it_was_built():
    assert "x3d-viewer" not in downloads.page([], [], "a/b")
    text = downloads.page([], [], "a/b", ("x3d-viewer.zip", 3_600_000, "abc123"))
    assert 'href="x3d-viewer.zip"' in text and "abc123" in text and "4 MB" in text


def test_an_artifact_without_the_package_is_an_error(tmp_path):
    archive = tmp_path / "a.zip"
    with zipfile.ZipFile(archive, "w") as packed:
        packed.writestr("other.txt", "")
    with pytest.raises(SystemExit):
        downloads.unpack(archive, downloads.BROWSER[1][2], tmp_path)
