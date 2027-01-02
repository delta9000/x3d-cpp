#!/usr/bin/env python3
"""Classify changed paths into CI execution groups."""

from __future__ import annotations

import argparse
import re
import sys
from collections.abc import Iterable

CLASSES = (
    "audio", "quickjs", "assets", "fontmetrics", "examples", "webgpu", "wgpu", "browser", "physics", "wasm", "cpp",
    "cpp_tests",
    "generator", "docs",
)

BUILD_SENSITIVE_PATTERNS = (
    r"^CMakeLists\.txt$",
    r"^CMakePresets\.json$",
    r"^cmake/",
    r"^mise\.toml$",
    r"^vcpkg\.json$",
    r"^\.github/workflows/ci\.yml$",
)

# Build-sensitive by directory, but no renderer or physics build uses them: the
# test registrations, and the parts of the C ABI adapter that only its own tests
# and bindings read.
CPP_ONLY_PATTERNS = (
    r"^cmake/x3d/(?:ci-batches|cli|doctest-suites|ext|fuzz|install|sdk-examples|test-suites|tests|x3drc)\.cmake$",
    r"^adapters/c_api/(?:abi|python|tests)/",
    r"^adapters/c_api/x3d_c\.map$",
)

# The source lists of the libraries that every build links. The wasm viewers
# compile them with another toolchain.
LIBRARY_PATTERNS = (r"^cmake/x3d/libraries\.cmake$",)

CPP_PATTERNS = (
    r"^generated_cpp_bindings/",
    r"^include/",
    r"^runtime/",
    r"^adapters/",
    r"^examples/",
    r"^apps/browser/worlds/shaders\.x3d$",  # Also read by check_shader_translations.py.
    r"^third_party/",
    r"^tools/",
    r"^tests/(?:cmake|install_hosts|shader_translation)/",
    r"^tests/.*\.(?:c|cc|cpp|cxx|h|hh|hpp)$",
    r"^tests/scenes/",
    r"^scripts/(?:check_shader_translations|scene_suite)\.py$",
    r"^scripts/(?:authoring-footprint|validate-examples|verify_install_(?:embed|hosts))\.sh$",
)

# Python that only the gcc job's CTest run uses, against the built runtime.
# "cpp" always selects that job as well.
CPP_TEST_PATTERNS = (
    r"^tests/spec_models/",
    r"^scripts/(?:check_c_exports|runner_format|scene_relations|spec_oracle)\.py$",
    r"^scripts/fetch_corpus\.sh$",
)

GENERATOR_PATTERNS = (
    r"^src/x3d_cpp_gen/",
    r"^tests/fixtures/",
    r"^(?:pyproject\.toml|uv\.lock)$",
)

DOCS_PATTERNS = (r"^docs/", r"\.md$", r"^mkdocs\.yml$", r"^\.github/workflows/pages\.yml$")

TOOLING_PATTERNS = (
    r"^scripts/.*\.(?:py|sh)$",
    r"^tests/.*\.py$",
    r"^src/.*\.py$",
    r"^\.git(?:ignore|attributes)$",
    r"^(?:LICENSE|NOTICE)$",
)

SEAM_PATTERNS = {
    "audio": (r"^runtime/sound/",),
    "quickjs": (r"^runtime/script/",),
    "assets": (
        r"^runtime/io/(?:curl|s3)/",
        r"^runtime/io/tests/asset_resolver",
        r"^runtime/AssetResolver\.hpp$",
        r"^runtime/parse/(?:X3DParse|X3DProtoResolver|JsonReader|ClassicVrmlReader|Vrml97Dialect)\.(?:hpp|cpp)$",
        r"^runtime/InlineExpand\.(?:hpp|cpp)$",
        r"^runtime/ext/(?:ExtResolver|ExternalGeometry)\.(?:hpp|cpp)$",
        r"^runtime/events/TextureExtract\.(?:hpp|cpp)$",
    ),
    "fontmetrics": (
        r"^runtime/io/(?:stbtt|freetype)/",
        r"^runtime/io/tests/(?:font_metrics|glyph_atlas)",
        r"^runtime/geometry/FontMetrics\.hpp$",
        r"^runtime/geometry/(?:TextLayout|TextExtract|MeshBuilder|RenderItem)\.(?:hpp|cpp)$",
    ),
    # Renderer code and the pixel models only. Runtime changes that reach the
    # renderers (extract, scene, io, public headers) are covered by the
    # scheduled runs, which select every class.
    "examples": (
        r"^examples/",
        r"^tests/spec_models/(?:pixels|lighting|texturing|layout)\.py$",
        r"^scripts/(?:spec_oracle|check_poc_fill_properties|check_screenshot_bg)\.py$",
        r"^scripts/(?:validate-examples|authoring-footprint)\.sh$",
        r"^tools/tests/check_scene_nonblank\.py$",
    ),
    # The WebGPU renderer against cpu_raster: the scene suite and the pixel
    # models it covers. Besides both renderers, the extraction they draw from,
    # the public headers, the suite scenes and the gate's own files.
    "webgpu": (
        r"^examples/(?:web|cpu_raster)/",
        r"^adapters/c_api/(?:include|src)/",
        r"^runtime/(?:extract|geometry)/",
        r"^runtime/events/(?:ShaderExtract|TextureExtract|Texture3D)\.(?:hpp|cpp)$",
        r"^runtime/scene/(?:PlacementTraversal|SceneEdge)\.(?:hpp|cpp)$",
        r"^include/x3d/",
        r"^tests/scenes/",
        r"^tests/spec_models/(?:pixels|lighting|texturing|layout|shadows|splats|curved_shading|volume_pixels|pbr"
        r"|texture_descriptors|shader_programs)\.py$",
        r"^scripts/spec_oracle\.py$",
    ),
    # The native wgpu host against cpu_raster: the host, the shaders and page
    # modules it embeds from the web renderer, the generated bindings and font,
    # the reference renderer, the C ABI, its Rust crate, the scene shader
    # translator and the gate's own files.
    "wgpu": (
        r"^examples/wgpu_host/",
        r"^adapters/c_api/(?:include|src|rust)/",
        r"^examples/web/web/(?:webgpu/|x3d-webgpu\.js$|builtin-font\.js$)",
        r"^examples/web/(?:shaders/|(?:gen_bindings|gen_font8x8|gen_shaders)\.py$)",
        r"^examples/web/webgpu/off_axis\.py$",
        r"^examples/cpu_raster/",
        r"^runtime/extract/(?:Glsl|Shader)[^/]*$",
        r"^tests/spec_models/shader_programs\.py$",
        r"^scripts/(?:spec_oracle|gen_bench_scenes)\.py$",
    ),
    # The desktop browser, with the renderer, the shaders and the C ABI it is
    # built from.
    "browser": (
        r"^apps/browser/",
        r"^examples/wgpu_host/(?:src/|generated/|Cargo\.|build\.rs$)",
        r"^adapters/c_api/(?:include|src|rust)/",
        r"^examples/web/shaders/",
    ),
    # The wasm viewers compile the C ABI adapter with the importer (glTF,
    # 3D Tiles) for Emscripten; the page-module tests, including the Learn
    # X3D lesson checks, run on that build.
    "wasm": (
        r"^adapters/c_api/(?:include/|src/|CMakeLists\.txt$)",
        r"^runtime/import/",
        r"^include/x3d/(?:x3d_c|tiles)\.h(?:pp)?$",
        r"^examples/web/(?:CMakeLists\.txt|gen_bindings\.py)$",
        r"^examples/web/(?:web/[^/]+\.js|web/webgpu/(?:glsl|programs)\.js$|web/webgl/|glsl/|shaders/|shaders\.sh$|gen_shaders\.py$|tests/)",
        r"^docs/wiki/tutorials/learn-x3d/scenes/",
    ),
    "physics": (
        r"^runtime/physics/",
        r"^tests/scenes/RigidBodyPhysics/",
        r"^tests/spec_models/(?:_physics_detail|physics_(?:motion|joints|collisions|sleep))\.py$",
        r"^scripts/(?:spec_oracle|scene_suite|scene_relations)\.py$",
        r"^tools/x3d-cli/(?:fixtures|goldens)/sim-(?:physics|joints|quadcopter|vehicle)",
    ),
}


def _matches(path: str, patterns: Iterable[str]) -> bool:
    return any(re.search(pattern, path) for pattern in patterns)


def _enable_all(result: dict[str, bool]) -> None:
    result.update(dict.fromkeys(CLASSES, True))


def classify(paths: Iterable[str]) -> dict[str, bool]:
    """Return every CI class for newline-style repository-relative paths.

    Empty or unrecognized inputs deliberately enable every class. A new path
    must never silently skip a potentially relevant build until it is added to
    one of the explicit pattern tables above.
    """

    normalized = [path.strip().removeprefix("./") for path in paths if path.strip()]
    result = dict.fromkeys(CLASSES, False)
    if not normalized:
        _enable_all(result)
        return result

    for path in normalized:
        recognized = False

        if _matches(path, CPP_ONLY_PATTERNS):
            result["cpp"] = True
            continue

        if _matches(path, LIBRARY_PATTERNS):
            result["cpp"] = result["wasm"] = True
            continue

        if _matches(path, BUILD_SENSITIVE_PATTERNS):
            recognized = True
            result["cpp"] = True
            for seam in SEAM_PATTERNS:
                result[seam] = True

        if _matches(path, CPP_PATTERNS):
            recognized = True
            result["cpp"] = True

        if _matches(path, CPP_TEST_PATTERNS):
            recognized = True
            result["cpp_tests"] = True

        if _matches(path, GENERATOR_PATTERNS):
            recognized = True
            result["generator"] = True

        if _matches(path, DOCS_PATTERNS):
            recognized = True
            result["docs"] = True

        if _matches(path, TOOLING_PATTERNS):
            recognized = True

        for seam, patterns in SEAM_PATTERNS.items():
            if _matches(path, patterns):
                recognized = True
                result[seam] = True

        if not recognized:
            _enable_all(result)

    result["cpp_tests"] |= result["cpp"]
    return result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Emit key=true|false CI classes for paths read from stdin."
    )
    parser.add_argument(
        "--all",
        action="store_true",
        help="enable every class (for manual workflow dispatch)",
    )
    args = parser.parse_args(argv)

    result = (
        dict.fromkeys(CLASSES, True)
        if args.all
        else classify(line for line in sys.stdin)
    )
    for name, enabled in result.items():
        print(f"{name}={'true' if enabled else 'false'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
