"""The browser's C object follows the public header, including named enums."""
import json
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
WEB = REPO / "examples/web"
HEADER = REPO / "adapters/c_api/include/x3d/x3d_c.h"


def test_browser_constants_match_the_header_and_their_consumers(tmp_path):
    subprocess.run([sys.executable, WEB / "gen_bindings.py", HEADER, tmp_path], check=True)
    binding = (tmp_path / "x3d_c.js").read_text()
    constants, _ = json.JSONDecoder().raw_decode(binding.split("export const C = ", 1)[1])

    # Read assignments independently of how each enum is declared.
    header = re.sub(r"/\*.*?\*/", "", HEADER.read_text(), flags=re.S)
    expected = {name: int(value.rstrip("u"), 0)
                for name, value in re.findall(r"\b(X3D_\w+)\s*=\s*(\w+)", header)}
    expected["X3D_VIEW_NONE"] = 0xFFFFFFFF
    assert constants == expected

    # A stale prefix reads as undefined in JavaScript, even when the module loads.
    for source in (WEB / "web").rglob("*.js"):
        used = set(re.findall(r"\bC\.(X3D_\w+)", source.read_text()))
        assert not used - constants.keys(), (source, used - constants.keys())
