"""Compare the native host with the browser gate's models and CPU reference."""

import argparse
import collections
import contextlib
import json
import os
import selectors
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from tests.normal_map_pixels import check_normal_maps
from tests.spec_models import all_pixel_models, pixels

# Every checked pixel must equal the CPU's. BackgroundPanorama is left to the
# browser gate, which allows the rounding of a gradient near a half step.
MODELS = [
    "LitFace",
    "ShadowedFace",
    "ClipPlanes",
    "ScopedFog",
    "AuthoredFogDepth",
    "CreasePixels",
    "PhysicallyLitFace",
    "EnvironmentLitSquares",
    "SpherePixels",
    "CylinderPixels",
    "ConePixels",
    "TexturedFace",
    "LayeredTransparency",
    "MultiTextureStages",
    "GeneratedTextureCoordinates",
    "CubeMapOrientation",
    "PngTextureFormats",
    "ProjectedTexture",
    "LayoutRectangles",
    "LayoutViewports",
    "LayerViewports",
    "VolumeOpacity",
    "VolumeSegments",
    "IsoContour",
    "VolumeNormals",
    "CartoonBands",
    "EdgeAndSilhouette",
    "BlendedVolumes",
    "ProjectedIntensity",
    "WeightTables",
    "BoundaryOpacity",
    "ComposedStyles",
    "IsoContours",
    "ShadedVoxel",
    "GaussianSplats",
    "SplatHarmonics",
    "MultiTextureBlending",
    "MaterialTextureMapping",
    "VolumeTexture",
    "NamedVolumeTexture",
    "ProjectedCoordinates",
    "ProjectedLight",
    "ShaderProgramSources",
]
# At 4 samples lavapipe fills samples in the pixel before a scissor rectangle.
ONE_SAMPLE = {"LayoutViewports"}


def ppm(path, size):
    w, h, rgb = pixels.read_ppm(path)
    if (w, h) != (size, size):
        raise ValueError(f"{path} is {w}x{h}, expected {size}x{size}")
    return rgb


@contextlib.contextmanager
def renderer(binary):
    # Keep the expensive Vulkan pipeline compilation outside the case loop.
    with (
        subprocess.Popen(
            [binary, "--batch"],
            text=True,
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
        ) as proc,
        selectors.DefaultSelector() as ready,
    ):
        ready.register(proc.stdout, selectors.EVENT_READ)

        def render(scene, output, size, samples):
            print(
                scene,
                output,
                size,
                size,
                samples,
                sep="\t",
                file=proc.stdin,
                flush=True,
            )
            if not ready.select(120):
                proc.kill()
                raise TimeoutError(f"native renderer timed out on {scene}")
            if proc.stdout.readline() != "ok\n":
                raise RuntimeError(
                    f"native renderer failed on {scene} at {samples} samples"
                )
            return ppm(output, size)

        try:
            yield render
        finally:
            proc.stdin.close()
        if proc.wait():
            raise RuntimeError("native renderer exited with an error")


def cpu(binary, scene, output, size, samples):
    args = [binary, scene, "-w", str(size), "-H", str(size), "--samples", str(samples)]
    if b"<ParticleSystem" in scene.read_bytes():
        # Same frame-zero particle clock as examples/web/webgpu/suite_diff.py.
        with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
            subprocess.run(
                [
                    *args,
                    "--animate",
                    "--fps",
                    "1",
                    "--duration",
                    "1",
                    "--frames-dir",
                    tmp,
                ],
                check=True,
                capture_output=True,
                timeout=120,
            )
            (Path(tmp) / "frame_0000.ppm").replace(output)
    else:
        subprocess.run(
            [*args, "-o", output], check=True, capture_output=True, timeout=120
        )
    return ppm(output, size)


def compare(args, render, scene, dest, size, samples):
    dest.mkdir(exist_ok=True, parents=True)
    gpu = render(scene, dest / "native.ppm", size, samples)
    ref = cpu(args.cpu, scene, dest / "cpu.ppm", size, samples)
    return gpu, ref


def suite(args, render):
    scenes = sorted(args.suite.rglob("*.x3d"))
    if not scenes:
        raise ValueError(f"no scenes under {args.suite}")
    limits = {}
    if args.suite.resolve() == (ROOT / "tests/scenes").resolve():
        limits = json.loads(Path(__file__).with_name("allowlist.json").read_text())
    failed = False
    for samples in (1, 4):
        results = {}
        for scene in scenes:
            key = str(scene.relative_to(args.suite))
            dest = args.out / str(samples) / key
            gpu, ref = compare(args, render, scene, dest, 96, samples)
            if gpu == ref:
                results[key] = {"different": 0, "bad": 0, "maximum": 0}
                continue
            delta = [
                max(abs(gpu[i + k] - ref[i + k]) for k in range(3))
                for i in range(0, len(ref), 3)
            ]
            results[key] = {
                "different": sum(d != 0 for d in delta),
                "bad": sum(d > 2 for d in delta),
                "maximum": max(delta),
            }
            print(samples, key, results[key], flush=True)
            limit = limits.get(key, {}).get(str(samples), 0)
            if results[key]["different"] > limit:
                print(f"{samples}x {key} exceeds {limit} allowed differing pixels")
                failed = True
        identical = sum(row["different"] == 0 for row in results.values())
        within = sum(row["bad"] == 0 for row in results.values())
        print(
            f"{samples}x scenes: {identical}/{len(results)} identical, {within} within two steps"
        )
        (args.out / f"scenes-{samples}.json").write_text(json.dumps(results, indent=2))
    return failed


def models(args, render):
    if "MaterialTextureMapping" in args.models:
        check_normal_maps(render)
    classes = all_pixel_models()
    report = {}
    failed = False
    for name in args.models:
        settings = (1,) if name in ONE_SAMPLE else (1, 4)
        rows = {n: collections.Counter() for n in settings}
        for seed in range(args.seeds):
            for i, case in enumerate(pixels.build_cases(classes[name], seed, 25)):
                with tempfile.TemporaryDirectory(dir=args.out) as tmp:
                    work = Path(tmp)
                    scene = work / "scene.x3d"
                    scene.write_text(case.scene())
                    for file, data in pixels.case_files(case).items():
                        (work / file).write_bytes(data)
                    for n, counts in rows.items():
                        gpu, ref = compare(args, render, scene, work, pixels.SIZE, n)
                        checked = pixels.compare(case, gpu)
                        counts["cases"] += 1
                        counts["checked"] += checked.hits[pixels.PIXELS]
                        counts["oracle"] += len(checked.mismatches)
                        if gpu != ref:
                            counts["images"] += 1
                            delta = [
                                max(abs(gpu[j + k] - ref[j + k]) for k in range(3))
                                for j in range(0, len(gpu), 3)
                                if gpu[j : j + 3] != ref[j : j + 3]
                            ]
                            counts["pixels"] += len(delta)
                            counts["maximum"] = max(counts["maximum"], max(delta))
                            for x, y in case.pixels():
                                if case.colour(x, y) is None:
                                    continue
                                j = 3 * (y * pixels.SIZE + x)
                                counts["sampled"] += gpu[j : j + 3] != ref[j : j + 3]
                        # The oracle predicts centre colours. A four-sample
                        # footprint can cross an edge even in the CPU image.
                        for mismatch in checked.mismatches:
                            j = 3 * (mismatch.y * pixels.SIZE + mismatch.x)
                            counts["same_as_cpu"] += gpu[j : j + 3] == ref[j : j + 3]
                        if checked.mismatches and counts["oracle"] == len(
                            checked.mismatches
                        ):
                            print(
                                f"{name} {n}x seed {seed} case {i}: {checked.mismatches[0].line()}"
                            )
        for n, counts in rows.items():
            print(
                f"{name} {n}x: {counts['oracle']}/{counts['checked']} model mismatches, "
                f"{counts['sampled']} exact CPU differences at checked pixels, "
                f"{counts['pixels']} across {counts['images']}/{counts['cases']} images, "
                f"max channel difference {counts['maximum']}",
                flush=True,
            )
            failed |= counts["sampled"] != 0
        report[name] = rows
        (args.out / "models.json").write_text(json.dumps(report, indent=2))
    for n in (1, 4):
        total = sum((rows[n] for rows in report.values() if n in rows), collections.Counter())
        print(
            f"{n}x {len(report)} models: {total['sampled']}/{total['checked']} "
            f"exact CPU differences at checked pixels, "
            f"{total['pixels']} across {total['images']}/{total['cases']} images"
        )
    return failed


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("native", type=Path)
    parser.add_argument("cpu", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument(
        "--seeds", type=int, default=int(os.getenv("X3D_WEBGPU_SEEDS", "8"))
    )
    parser.add_argument("--models", nargs="+", default=MODELS)
    parser.add_argument("--suite", type=Path, help="compare a scene directory at 96x96")
    args = parser.parse_args()
    if args.seeds <= 0:
        parser.error("seeds must be positive")
    args.out.mkdir(exist_ok=True, parents=True)
    with renderer(args.native) as render:
        return int((suite if args.suite else models)(args, render))


if __name__ == "__main__":
    sys.exit(main())
