"""Writing generated files, and moving a finished tree into place."""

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
    leftover: List[str]   # C++ files there that this run did not generate


def publish(staging: Path, out_dir: Path) -> Published:
    """Copy a generated tree into ``out_dir``.

    Unchanged files keep their timestamp, so regenerating does not rebuild
    everything that includes them.
    """
    written = sorted(p.relative_to(staging).as_posix()
                     for p in staging.rglob("*") if p.is_file())
    changed = []
    for name in written:
        content = (staging / name).read_bytes()
        target = out_dir / name
        if not target.is_file() or target.read_bytes() != content:
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(content)
            changed.append(name)
    present = {p.relative_to(out_dir).as_posix()
               for folder in ("core", "nodes")
               for ext in ("*.hpp", "*.cpp")
               for p in (out_dir / "x3d" / folder).glob(ext)}
    # test.cpp stays behind from an earlier run without --no-test.
    leftover = sorted(present - set(written) - {"x3d/nodes/test.cpp"})
    return Published(written, changed, leftover)
