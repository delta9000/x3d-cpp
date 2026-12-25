"""The download page of the desktop browser takes packages of main only."""

import importlib.util
import zipfile
from pathlib import Path

import pytest

SCRIPT = Path(__file__).parents[1] / "scripts/browser_downloads.py"
spec = importlib.util.spec_from_file_location("browser_downloads", SCRIPT)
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


def test_the_page_links_what_was_unpacked(tmp_path):
    systems = []
    for system, name, patterns in downloads.SYSTEMS:
        archive = tmp_path / f"{name}.zip"
        names = {
            "Linux": ["x3d-browser_0.1.0_amd64.deb", "x3d-browser-0.1.0-linux-x86_64.tar.gz"],
            "macOS": ["x3d-browser-0.1.0-macos-arm64.dmg"],
            "Windows": ["x3d-browser-0.1.0-windows-x86_64-setup.exe", "x3d-browser-0.1.0-windows-x86_64.zip"],
        }[system]
        with zipfile.ZipFile(archive, "w") as packed:
            for file in [*names, "../elsewhere", "notes.txt"]:
                packed.writestr(file, file)
        files = downloads.unpack(archive, patterns, tmp_path)
        assert [f[0] for f in files] == names
        assert all((tmp_path / file).read_text() == file for file in names)
        systems.append((system, artifact(7), files))
    text = downloads.page(systems, "a/b")
    for _, _, files in systems:
        for name, _, _, digest in files:
            assert f'href="{name}"' in text and digest in text
    assert "2026-12-25" in text and "/a/b/commit/0123456789abcdef" in text
    assert "no package" not in text
    assert "development builds, not releases" in " ".join(text.split())
    assert "no package" in downloads.page([("Linux", None, [])], "a/b")


def test_an_artifact_without_the_package_is_an_error(tmp_path):
    archive = tmp_path / "a.zip"
    with zipfile.ZipFile(archive, "w") as packed:
        packed.writestr("other.txt", "")
    with pytest.raises(SystemExit):
        downloads.unpack(archive, downloads.SYSTEMS[1][2], tmp_path)
