"""Area checks for the source-UV frame experiment. Run from the repository root."""

import argparse
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

sys.path.insert(0, "examples/poc_renderer/tests")
from gl_test_helpers import pixels, render

cases = []
for uv, lit in (
    ("-.5 -.75 0 0 .5 .75 0 0", False),
    ("-.375 -.8125 .125 -.0625 .625 .6875 .125 -.0625", False),
    ("-.005 -.005 .005 -.005 .005 .005 -.005 .005", True),
    ("1 1 1.01 1 1.01 1.01 1 1.01", True),
    (".005 -.005 -.005 -.005 -.005 .005 .005 .005", False),
    ("0 0 .01 0 .01 .01 0 .01", True),
    ("0 0 1 0 1 1e22 0 1e22", True),
    ("0 0 1e-20 0 1e-20 1e-20 0 1e-20", True),
    ("0 0 -.01 0 -.01 .01 0 .01", False),
    (".25 .5 .5 .75 .75 1 .5 .75", False),
):
    cases.append((uv, lit, 64, "1 1 1"))
cases.extend(
    [
        ("0 0 1 0 1 1 0 1", True, 64, "1 1 1"),
        ("0 0 1 1 2 2 1 1", False, 64, "1 1 1"),
        (".25 .5 .5 .75 .75 1 .5 .75", False, 256, ".625 1.625 2"),
    ]
)
for u in (0, 1):
    for n in (256, 512):
        cases.append((*cases[u][:2], n, "1 1 1"))
tests = [(u, l, n, s, "0 0", "-1 0 0", None, "base") for u, l, n, s in cases]
for n, s in ((512, 0.0625), (1024, 0.0625), (512, 0.125), (2048, 0.03125)):
    for j in (1, 0.001):
        u = " ".join(f"{j * i:.10g}" for i in (0, 0, 4, 4, 8, 8.003, 4, 4.003))
        tests.append((u, True, n, f"{s} {s} 1", "0 0", "-1 0 0", None, "skinny"))
for case, tx, uv, d, expected in [
    ("translated", "16777216 16777216", "0 0 1 0 1 1 0 1", "-1 0 0", (1, 1)),
    ("mixed", "0 0", "0 0 1 0 1 1 .5 .5", "-1 0 0", (1, 0)),
    ("mirror", "0 0", "0 0 -.01 0 -.01 .01 0 .01", "1 0 0", (1, 1)),
]:
    tests.append((uv, True, 64, "1 1 1", tx, d, expected, case))
for case, transform, direction, lit in [
    ("negative-scale", 'scale="-1 1" translation="16777216 16777216"', "1 0 0", True),
    ("singular-scale", 'scale="0 1"', "-1 0 0", False),
    (
        "quarter-turn",
        'rotation="1.57079632679" translation="16777216 16777216"',
        "0 1 0",
        True,
    ),
    ("mirror-placement", 'scale="1 1"', "1 0 0", True),
]:
    tests.append(
        (
            "0 0 1 0 1 1 0 1",
            lit,
            64,
            "-1 1 1" if case == "mirror-placement" else "1 1 1",
            transform,
            direction,
            None,
            case,
        )
    )
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("app", choices=["cpu", "gl", "wgpu"])
parser.add_argument("renderer")
parser.add_argument(
    "--samples", choices=["1", "4"], default="1", help="Native WebGPU samples"
)
args = parser.parse_args()
app = args.app
samples = args.samples
# A directly baked control and two equivalent V rows. All cyclic
# permutations must yield the same tangent (1,-1/2) after clipping.
charts = {}
for transform, points in [
    ("", "-1 0 0 1e-18 2e-18 2e-18"),
    (
        '<TextureTransformMatrix3D matrix="1 1 0 0 0 1 0 0 0 0 1 0 0 0 0 1"/>',
        "-1 1 0 1e-18 2e-18 0",
    ),
    (
        '<TextureTransform rotation="0.7853981633974483" scale="1 3"/>',
        "-1e20 1e20 0 1 2 0",
    ),
]:
    for order in ("0 1 2", "1 2 0", "2 0 1"):
        name = f"cyclic-{len(charts)}"
        charts[name] = (order, transform)
        tests.append((points, True, 64, "1 1 1", "", "-1 0 0", None, name))
if app in ("wgpu", "gl"):
    # The last supported channel is mirrored. Higher channels are positive.
    last = 3 if app == "wgpu" else 7
    for selected in ((3, 4) if app == "wgpu" else (7, 8, 9, 12)):
        for direction, lit in [("-1 0 0", False), ("1 0 0", True)]:
            tests.append(
                ("", lit, 64, "1 1 1", "", direction, None, f"channel-{selected}")
            )
failures = 0
if app == "wgpu":
    proc = subprocess.Popen(
        [args.renderer, "--batch"],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        text=True,
    )
with TemporaryDirectory() as tmp:
    p = Path(tmp) / "case.x3d"
    out = Path(tmp) / "out.ppm"
    for mat in ["Material", "PhysicalMaterial"]:
        for i, (uv, lit, n, s, tx, d, expected, case) in enumerate(tests):
            geom = (
                'IndexedTriangleSet index="0 1 2 0 2 3"'
                if expected
                else 'IndexedFaceSet coordIndex="0 1 2 3 -1"'
            )
            tr = (
                f'<TextureTransform translation="{tx}"/>'
                if expected
                else (f"<TextureTransform {tx}/>" if "=" in tx else "")
            )
            coords = "-2 -2 0 2 -2 0 2 2 0 -2 2 0"
            tex = f'<TextureCoordinate point="{uv}"/>'
            mapping = ""
            if case in charts:
                order, tr = charts[case]
                geom = f'IndexedTriangleSet index="{order}"'
                coords = "-3 -3 0 5 -3 0 -3 5 0"
            if case.startswith("channel-"):
                mapping = f' normalTextureMapping="{case}"'
                tex = "<MultiTextureCoordinate>"
                for k in range(int(case.split("-")[1]) + 1):
                    u = -1 if k <= last else 1
                    tex += f'<TextureCoordinate mapping="channel-{k}" point="0 0 {u} 0 {u} 1 0 1"/>'
                tex += "</MultiTextureCoordinate>"
            p.write_text(f"""<X3D profile="Full" version="4.0"><Scene>
<NavigationInfo headlight="false"/><Viewpoint position="0 0 5"/>
<DirectionalLight direction="{d}"/>
<Transform scale="{s}"><Shape><Appearance><{mat}{mapping}>
<PixelTexture containerField="normalTexture" image="1 1 3 0xDA80DA"/>
</{mat}>{tr}</Appearance>
<{geom}><Coordinate point="{coords}"/>
{tex}</{geom.split()[0]}></Shape></Transform></Scene></X3D>""")
            if app == "wgpu":
                print(p, out, n, n, samples, sep="\t", file=proc.stdin, flush=True)
                assert proc.stdout.readline().strip() == "ok"
            elif app == "cpu":
                subprocess.run(
                    [args.renderer, str(p), "-o", str(out), "-w", str(n), "-H", str(n)],
                    capture_output=True,
                    check=True,
                )
            else:
                render(args.renderer, p, out, "-w", str(n), "-H", str(n))
            _, _, rgb = pixels(out)
            w = 8 if case == "skinny" else n // 8
            region = range(n // 2 - w, n // 2 + w)
            vals = [rgb[3 * (y * n + x)] for y in region for x in region]
            result = [rgb[3 * (y * n + x)] for x, y in [(40, 40), (24, 24)]]
            passed = (
                tuple(int(v > 32) for v in result) == expected
                if expected
                else (min(vals) > 32 if lit else max(vals) < 2)
            )
            if case == "cyclic-0":
                reference = vals
                assert min(reference) > 32
            if case in charts:
                passed = max(abs(a - b) for a, b in zip(vals, reference)) <= 1
            failures += int(not passed)
            print(
                "PASS" if passed else "FAIL",
                app,
                mat,
                i,
                case,
                uv,
                n,
                s,
                min(vals),
                max(vals),
                rgb[3 * (n // 2 * n + n // 2)],
                result,
                flush=True,
            )
if app == "wgpu":
    proc.stdin.close()
    assert proc.wait() == 0
if failures:
    raise SystemExit(f"{failures} area checks failed")
