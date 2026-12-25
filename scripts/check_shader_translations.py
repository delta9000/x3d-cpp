#!/usr/bin/env python3
"""Compile what x3d_shader_translate writes with the compilers hosts give it to.

Runs the worlds that carry GLSL on the built C library, translates every
program they draw with and compiles each stage twice:

  glslang to SPIR-V for Vulkan, and spirv-val on the result (packages
  glslang-tools and spirv-tools),
  naga to WGSL (examples/web/glsl, built as a native library with Cargo).

The argument is a build directory with the C library; naga is built in it too.

It fails when a program has no translation or a stage does not compile, when a
fragment stage reads what its vertex stage does not write, when
the worlds stop covering a kind of stage or sampler, and when a compiler accepts
a stage that is broken on purpose.
"""
from __future__ import annotations

import argparse
import ctypes as C
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "adapters/c_api/python"))
from x3d_c import Library, Status, X3DError, abi  # noqa: E402

WORLDS = (
    "tests/shader_translation/programs.x3d",
    "examples/wgpu_host/tests/programs.x3d",
    "apps/browser/worlds/shaders.x3d",
)
# The stages a host draws with, and the kinds of sampler. The worlds must have them all.
PAIRS = (("vertex", "fragment"), ("point_vertex", "fragment"), ("glyph_vertex", "glyph_fragment"))
STAGES = tuple(dict.fromkeys(name for pair in PAIRS for name in pair))
SAMPLERS = {abi.X3D_SHADER_SAMPLER_2D: "sampler2D", abi.X3D_SHADER_SAMPLER_3D: "sampler3D",
            abi.X3D_SHADER_SAMPLER_CUBE: "samplerCube"}




def shared_library(directory, name):
    for path in (directory / f"lib{name}.so", directory / f"lib{name}.dylib"):
        if path.exists():
            return path
    raise SystemExit(f"no lib{name} in {directory}")


class Naga:
    """GLSL to WGSL as the browser viewer runs it, from the same source."""

    def __init__(self, target):
        subprocess.run(["cargo", "build", "--quiet", "--locked", "--target-dir", target,
                        "--manifest-path", ROOT / "examples/web/glsl/Cargo.toml"], check=True)
        self.lib = C.CDLL(str(shared_library(target / "debug", "x3d_web_glsl")))
        self.lib.input.argtypes, self.lib.input.restype = [C.c_size_t], C.c_void_p
        self.lib.translate.argtypes, self.lib.translate.restype = [C.c_uint32], C.c_uint32
        self.lib.output.argtypes, self.lib.output.restype = [], C.c_void_p
        self.lib.output_length.argtypes, self.lib.output_length.restype = [], C.c_size_t

    def error(self, source, fragment):
        C.memmove(self.lib.input(len(source)), source, len(source))
        if self.lib.translate(int(fragment)):
            return ""
        return C.string_at(self.lib.output(), self.lib.output_length()).decode("utf-8", "replace")


def run(*command):
    """The output of a compiler that failed, else nothing."""
    done = subprocess.run([str(word) for word in command], capture_output=True, text=True)
    return "" if done.returncode == 0 else (done.stdout + done.stderr).strip() or f"exit {done.returncode}"


def spirv_error(source, stage, directory):
    """Compile a stage for Vulkan 1.1 and validate the module."""
    text, module = directory / f"stage.{stage}", directory / "stage.spv"
    text.write_bytes(source)
    return (run("glslangValidator", "--target-env", "vulkan1.1", "-o", module, text)
            or run("spirv-val", "--target-env", "vulkan1.1", module))


def interface_error(vertex, fragment):
    """Vulkan and WebGPU match stages by location. Names may differ, which OpenGL linkers refuse."""
    def locations(source, direction):
        return set(re.findall(rf"^layout\(location = (\d+)\) ((?:flat )?){direction} (\w+) ", source.decode(), re.M))
    unwritten = locations(fragment, "in") - locations(vertex, "out")
    return f"reads {sorted(unwritten)}, which the vertex stage does not write" if unwritten else ""


def translate(library, scene, item):
    """The stages and the sampler kinds of a placement's program; None without one."""
    lib = library.native

    def check(status):
        if status:
            raise X3DError(status, lib.x3d_last_error().decode("utf-8", "replace"))

    shader, text = C.c_void_p(), C.c_void_p()
    status = lib.x3d_session_item_shader(scene.handle, item, C.byref(shader))
    if status == Status.NOT_FOUND:
        return None
    check(status)
    try:
        check(lib.x3d_shader_translate(shader, C.byref(text)))
        data = abi.x3d_shader_translation_data()
        check(lib.x3d_shader_translation_view(text, C.byref(data), C.sizeof(data)))
        stages = {}
        for name in STAGES:
            view = getattr(data, name)
            stages[name] = C.string_at(view.data, view.size) if view.size else b""
        kinds = set()
        for index in range(data.sampler_count):
            sampler = abi.x3d_shader_sampler_data()
            check(lib.x3d_shader_translation_sampler_at(text, index, C.byref(sampler), C.sizeof(sampler)))
            kinds.add(SAMPLERS[sampler.kind])
        return stages, kinds
    finally:
        lib.x3d_shader_translation_free(text)
        lib.x3d_shader_free(shader)


def main():
    parser = argparse.ArgumentParser(description=__doc__.partition("\n")[0])
    parser.add_argument("build", type=Path, help="a build directory with the x3d_c target built")
    build = parser.parse_args().build.resolve()
    library, naga = Library(shared_library(build / "adapters/c_api", "x3d_c")), Naga(build / "naga")
    problems, seen, programs = [], set(), 0

    with tempfile.TemporaryDirectory() as temporary:
        directory = Path(temporary)

        def compile_program(where, stages):
            for name, source in stages.items():
                if not source:
                    continue
                fragment = name.endswith("fragment")
                for compiler, error in (("naga", naga.error(source, fragment)),
                                        ("glslang", spirv_error(source, "frag" if fragment else "vert", directory))):
                    if error:
                        problems.append(f"{where}, {name}, {compiler}: {error}")
            for vertex, fragment in PAIRS:
                if stages[vertex] and (error := interface_error(stages[vertex], stages[fragment])):
                    problems.append(f"{where}, {fragment} with {vertex}: {error}")

        stages = {}
        for world in WORLDS:
            source = (ROOT / world).read_text(encoding="utf-8")
            found = 0
            with library.load_file(ROOT / world, session={"scripts": 1}) as scene:
                scene.tick(0)
                scene.snapshot()
                for item in scene.item_order():
                    where = f"{world}, placement {item}"
                    try:
                        translated = translate(library, scene, item)
                    except X3DError as error:
                        problems.append(f"{where}: {error}")
                        found += 1
                        continue
                    if translated:
                        stages, kinds = translated
                        seen |= kinds | {name for name in stages if stages[name]}
                        compile_program(where, stages)
                        found += 1
            if found < len(re.findall(r"<ComposedShader (?!USE)", source)):
                problems.append(f"{world}: only {found} placements have a program")
            programs += found

        missing = {*STAGES, *SAMPLERS.values()} - seen
        if missing:
            problems.append(f"no program has {', '.join(sorted(missing))}")

        # Both compilers must be able to say no.
        broken = stages["fragment"].replace(b"void main", b"void main_", 1) + b"\nvec4 wrong = missing;\n"
        if not naga.error(broken, True):
            problems.append("naga accepts a broken stage")
        if not spirv_error(broken, "frag", directory):
            problems.append("glslang accepts a broken stage")

    for problem in problems:
        print(problem, file=sys.stderr)
    print(f"shader translations: {programs} programs, {len(problems)} problems")
    return bool(problems)


if __name__ == "__main__":
    raise SystemExit(main())
