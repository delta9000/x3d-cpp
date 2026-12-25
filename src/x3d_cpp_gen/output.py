"""Writing generated files, and moving a finished tree into place."""

import json
import tempfile
from hashlib import sha256
from pathlib import Path
from typing import List, NamedTuple


def write_text(path, text: str) -> None:
    """Write ``text`` as UTF-8 with \\n line ends on every platform."""
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(text.encode("utf-8"))


class Published(NamedTuple):
    """Paths relative to the output directory, sorted."""

    written: List[str]    # every generated file
    changed: List[str]    # those that were new or different
    removed: List[str]    # obsolete files from the previous generation
    leftover: List[str]   # C++ files there that this run did not generate


def _read_manifest(path: Path) -> dict[str, str]:
    try:
        entries = json.loads(path.read_bytes())
    except FileNotFoundError:
        return {}
    except ValueError as e:
        raise OSError(f"invalid generator manifest {path}: {e}") from e
    if not isinstance(entries, dict) or not all(isinstance(v, str) for v in entries.values()):
        raise OSError(f"invalid generator manifest {path}")
    return entries


def publish(staging: Path, out_dir: Path) -> Published:
    """Copy a generated tree into ``out_dir``.

    Unchanged files keep their timestamp, so regenerating does not rebuild
    everything that includes them.
    """
    manifest = out_dir / ".x3d-cpp-gen.json"
    base = out_dir / "x3d"
    folders = [base / "core", base / "nodes"]
    for path in (manifest, base, *folders):
        if path.is_symlink():
            raise OSError(f"refusing to publish through a symbolic link: {path}")
    previous = _read_manifest(manifest)
    current = {}
    changed = []
    written = sorted(p.relative_to(staging).as_posix()
                     for p in staging.rglob("*") if p.is_file())
    for name in written:
        content = (staging / name).read_bytes()
        current[name] = sha256(content).hexdigest()
        target = out_dir / name
        if target.is_symlink():
            raise OSError(f"refusing to overwrite a symbolic link: {target}")
        if not target.is_file() or target.read_bytes() != content:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(content)
            changed.append(name)

    # Only consider actual C++ files here. Never use manifest keys as paths.
    removed, leftover = [], []
    for folder in folders:
        for path in sorted(folder.glob("*")):
            name = path.relative_to(out_dir).as_posix()
            if name in current or path.suffix not in (".hpp", ".cpp"):
                continue
            if (name in previous and not path.is_symlink() and path.is_file()
                    and sha256(path.read_bytes()).hexdigest() == previous[name]):
                path.unlink()
                removed.append(name)
            else:
                leftover.append(name)

    if current != previous:
        # Replace the manifest only after publishing all sources. An interrupted
        # write must not lose track of the previous generation.
        with tempfile.TemporaryDirectory(dir=out_dir) as tmp:
            new = Path(tmp) / manifest.name
            write_text(new, json.dumps(current, indent=2) + "\n")
            new.replace(manifest)
    return Published(written, changed, removed, leftover)
