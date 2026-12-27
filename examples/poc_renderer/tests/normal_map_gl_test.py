"""Run the shared normal-map pixel fixtures through the PoC shaders."""
import sys
from pathlib import Path

from gl_test_helpers import pixels, render

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
from tests.normal_map_pixels import check_normal_maps


def draw(scene, output, size, samples):
    render(sys.argv[1], scene, output, "-w", str(size), "-H", str(size))
    width, height, rgb = pixels(output)
    assert width == height == size
    return rgb


check_normal_maps(draw)
