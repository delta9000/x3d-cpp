from __future__ import annotations

import pytest

from scripts.classify_ci_changes import CLASSES, classify


def enabled_classes(paths: list[str]) -> set[str]:
    result = classify(paths)
    assert result["cpp_tests"] or not result["cpp"]  # the gcc job runs for every C++ change
    return {name for name, enabled in result.items() if enabled and not (name == "cpp_tests" and result["cpp"])}


@pytest.mark.parametrize(
    ("paths", "expected"),
    [
        (["runtime/parse/X3DParse.hpp"], {"cpp", "assets"}),
        (["runtime/io/tests/glyph_atlas_tests.cpp"], {"cpp", "fontmetrics"}),
        (["generated_cpp_bindings/x3d/nodes/Box.hpp"], {"cpp"}),
        (["examples/poc_renderer/main.cpp"], {"cpp", "examples"}),
        (["examples/cpu_raster/cpuraster/Raster.cpp"], {"cpp", "examples", "webgpu", "wgpu"}),
        (["tests/spec_models/binding.py"], {"cpp_tests"}),
        (["scripts/scene_relations.py"], {"cpp_tests", "physics"}),
        (["scripts/fetch_corpus.sh"], {"cpp_tests"}),
        (["tests/spec_models/layout.py"], {"cpp_tests", "examples", "webgpu"}),
        (["tests/spec_models/volume_pixels.py"], {"cpp_tests", "webgpu"}),
        (["runtime/extract/SceneExtractor.cpp"], {"cpp", "webgpu"}),
        (["runtime/geometry/RenderItem.cpp"], {"cpp", "fontmetrics", "webgpu"}),
        (["runtime/events/TextureExtract.cpp"], {"cpp", "assets", "webgpu"}),
        (["runtime/scene/SceneEdge.cpp"], {"cpp", "webgpu"}),
        (["runtime/physics/PhysicsSystem.hpp"], {"cpp", "physics"}),
        (["tests/scenes/RigidBodyPhysics/ball-joint.yaml"], {"cpp", "physics", "webgpu"}),
        (["src/x3d_cpp_gen/generator.py"], {"generator"}),
        (
            [
                "src/x3d_cpp_gen/generator.py",
                "generated_cpp_bindings/x3d/nodes/Box.hpp",
            ],
            {"generator", "cpp"},
        ),
        (["scripts/benchmark_build.py"], set()),
        (["tests/scenes/Time/timesensor-loop.yaml"], {"cpp", "webgpu"}),
        (["docs/wiki/index.md"], {"docs"}),
        ([".github/workflows/pages.yml"], {"docs"}),
        (
            ["CMakeLists.txt"],
            {"cpp", "audio", "quickjs", "assets", "fontmetrics", "examples", "webgpu", "wgpu", "browser", "physics", "wasm"},
        ),
        (
            ["cmake/x3d/backends.cmake"],
            {"cpp", "audio", "quickjs", "assets", "fontmetrics", "examples", "webgpu", "wgpu", "browser", "physics", "wasm"},
        ),
        (["cmake/x3d/doctest-suites.cmake", "cmake/x3d/tests.cmake"], {"cpp"}),
        (["cmake/x3d/doctest-suites.cmake", "runtime/physics/PhysicsSystem.hpp"], {"cpp", "physics"}),
        (["cmake/x3d/libraries.cmake"], {"cpp", "wasm"}),
        (["adapters/c_api/src/x3d_c.cpp"], {"cpp", "webgpu", "wgpu", "browser", "wasm"}),
        (["adapters/c_api/CMakeLists.txt"], {"cpp", "wasm"}),
        (["tests/install_hosts/swift/main.swift", "scripts/verify_install_hosts.sh"], {"cpp"}),
        (["scripts/check_shader_translations.py"], {"cpp"}),
        (["tests/shader_translation/programs.x3d"], {"cpp"}),
        (["examples/wgpu_host/tests/programs.x3d"], {"cpp", "examples", "wgpu"}),
        (["apps/browser/worlds/shaders.x3d"], {"cpp", "browser"}),
        (["examples/web/glsl/src/lib.rs"], {"cpp", "examples", "wasm", "webgpu"}),
        (["examples/web/web/webgl/device.js"], {"cpp", "examples", "wasm", "webgpu"}),
        (["adapters/c_api/python/x3d_c/abi.py", "adapters/c_api/abi/x3d_c_layout.json"], {"cpp"}),
        (["adapters/c_api/rust/src/session.rs"], {"cpp", "wgpu", "browser"}),
        (["apps/browser/src/app.rs"], {"browser"}),
        (["runtime/import/tiles/TileTree.cpp"], {"cpp", "wasm"}),
        (["include/x3d/tiles.hpp"], {"cpp", "wasm", "webgpu"}),
        (["examples/web/CMakeLists.txt"], {"cpp", "examples", "wasm", "webgpu"}),
        (["examples/web/web/x3d-webgpu.js"], {"cpp", "examples", "wasm", "webgpu", "wgpu"}),
        (["examples/web/tests/harness.mjs"], {"cpp", "examples", "wasm", "webgpu"}),
        (["examples/wgpu_host/generated/surface.wgsl"], {"cpp", "examples", "wgpu", "browser"}),
        (["examples/wgpu_host/src/cave/cache.rs"], {"cpp", "examples", "wgpu", "browser"}),
        (["examples/web/web/webgpu/meshes.js"], {"cpp", "examples", "webgpu", "wgpu"}),
        (["examples/web/shaders/surface/shade.slang"], {"cpp", "examples", "wasm", "webgpu", "wgpu", "browser"}),
        (["scripts/gen_bench_scenes.py"], {"wgpu"}),
        (["adapters/x3drc/java/x3drc/script/ScriptHost.java"], {"cpp"}),
        (["src/x3d_cpp_gen/data/X3dUnifiedObjectModel-4.0.xml"], {"generator"}),
        (["src/x3d_cpp_gen/parser.py"], {"generator"}),
        (["src/x3d_cpp_gen/emit/factory.py"], {"generator"}),
        ([], set(CLASSES) - {"cpp_tests"}),
        (["unexpected/new-area/file.xyz"], set(CLASSES) - {"cpp_tests"}),
    ],
)
def test_change_classes(paths: list[str], expected: set[str]) -> None:
    assert enabled_classes(paths) == expected


def test_classifier_always_returns_every_output_key() -> None:
    result = classify(["docs/wiki/index.md"])
    assert tuple(result) == CLASSES
    assert all(isinstance(value, bool) for value in result.values())
