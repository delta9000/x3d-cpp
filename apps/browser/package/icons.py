#!/usr/bin/env python3
"""Makes the icons of the program, of Windows and of macOS from x3d-browser.svg. Needs rsvg-convert."""

import re
import struct
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
SVG = (HERE / "x3d-browser.svg").read_text()
# macOS wants an empty edge, 100 of 1024 wide.
EDGE = 64 * 100 / 824
MAC = re.sub(r'viewBox="[^"]*"', f'viewBox="{-EDGE} {-EDGE} {64 + 2 * EDGE} {64 + 2 * EDGE}"', SVG)


def png(svg, size):
    command = ["rsvg-convert", "-w", str(size), "-h", str(size)]
    return subprocess.run(command, input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout


def ico(sizes):
    images = [png(SVG, size) for size in sizes]
    at = 6 + 16 * len(sizes)
    entries = b""
    for size, image in zip(sizes, images):
        entries += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(image), at)
        at += len(image)
    return struct.pack("<HHH", 0, 1, len(sizes)) + entries + b"".join(images)


def icns(kinds):
    images = [(kind, png(MAC, size)) for kind, size in kinds.items()]
    body = b"".join(kind.encode() + struct.pack(">I", 8 + len(image)) + image for kind, image in images)
    return b"icns" + struct.pack(">I", 8 + len(body)) + body


(HERE / "x3d-browser.png").write_bytes(png(SVG, 256))
(HERE / "x3d-browser.ico").write_bytes(ico([16, 20, 24, 32, 40, 48, 64, 256]))
kinds = {"icp4": 16, "icp5": 32, "ic11": 32, "ic12": 64, "ic07": 128, "ic13": 256, "ic08": 256, "ic14": 512, "ic09": 512, "ic10": 1024}
(HERE / "x3d-browser.icns").write_bytes(icns(kinds))
