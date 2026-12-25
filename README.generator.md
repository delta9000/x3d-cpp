# x3d-cpp-gen

Generate spec-faithful C++ node bindings from the X3D Unified Object Model (UOM).

`x3d-cpp-gen` is the code generator for
[x3d-cpp](https://github.com/delta9000/x3d-cpp), a headless, renderer-agnostic
X3D domain-runtime SDK. This package is **only the generator** — installing it
does not install the C++ runtime.

## What it generates

A tree of C++20 sources under `x3d/core/` and `x3d/nodes/`:

| Path | Holds |
|---|---|
| `x3d/core/X3Dtypes.hpp` | Field value types, in namespace `x3d::core` |
| `x3d/core/X3Denums.hpp` | Enumerated field values and their tokens |
| `x3d/core/X3DReflection.hpp` | `FieldInfo` and the visitor behind each node's `fields()` |
| `x3d/nodes/` | A `.hpp`/`.cpp` pair per X3D node and abstract type, in namespace `x3d::nodes` |
| `x3d/nodes/X3DNodeFactory.*` | `createX3DNode("Box")` |
| `x3d/nodes/X3DInterfaceRegistry.*` | Which abstract types each node implements |

Node and field declarations, types and defaults come from the UOM. Where the UOM
disagrees with the X3D standard, the generator corrects it; `--verbose` lists each
correction. The nodes hold and check field values.
Running a scene (events, sensors, scripts) is the job of the x3d-cpp runtime.

## Install

You need Python 3.11 or later. The package is not on PyPI yet, so install it from
a checkout of the [x3d-cpp](https://github.com/delta9000/x3d-cpp) repository:

```bash
git clone https://github.com/delta9000/x3d-cpp
cd x3d-cpp
uv tool install .        # or: pip install .
```

## Use

```bash
x3d-cpp-gen --no-test --out x3d_nodes
```

This writes the bindings for X3D 4.1, whose UOM ships inside the package. Compile
every `.cpp` below `x3d/nodes/` as C++20 with the output directory on the include
path. A `CMakeLists.txt` beside `x3d_nodes`:

```cmake
cmake_minimum_required(VERSION 3.21)
project(demo CXX)
file(GLOB nodes CONFIGURE_DEPENDS x3d_nodes/x3d/nodes/*.cpp)
add_library(x3d_nodes STATIC ${nodes})
target_include_directories(x3d_nodes PUBLIC x3d_nodes)
target_compile_features(x3d_nodes PUBLIC cxx_std_20)
add_executable(demo main.cpp)
target_link_libraries(demo PRIVATE x3d_nodes)
```

and a `main.cpp`:

```cpp
#include <iostream>
#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

int main() {
  x3d::nodes::Box box;
  std::cout << box.nodeTypeName() << " is " << box.getSize().x << " m wide\n";
  auto sphere = x3d::nodes::createX3DNode("Sphere");
  std::cout << sphere->nodeTypeName() << " has " << sphere->fields().size() << " fields\n";
}
```

```bash
cmake -B build -DCMAKE_UNITY_BUILD=ON && cmake --build build -j 4
./build/demo
```

```text
Box is 2 m wide
Sphere has 9 fields
```

## Options

| Option | Default | Effect |
|---|---|---|
| `-o`, `--out` | `generated_cpp_bindings` | Output directory |
| `-s`, `--spec` | The packaged 4.1 UOM | Another `X3dUnifiedObjectModel-*.xml`, such as [the 4.0 one](https://www.web3d.org/specifications/X3dUnifiedObjectModel-4.0.xml) |
| `--spec-version` | The `version` attribute of the UOM's root element | The X3D version to generate for, such as `4.1` |
| `--no-test` | | Skips the smoke test |
| `--compiler` | `CXX`, else `g++` | C++ compiler command of the smoke test, such as `clang++` or `ccache g++`. An empty value is an error, not a skip |
| `--clang-format` | `CLANG_FORMAT`, else `clang-format` | [Formatter](#formatting) of the output. An empty value turns formatting off |
| `--templates` | The packaged ones | Directory of Jinja templates |
| `--allow-unsupported-fields` | | Leaves out fields whose type the generator does not support, with a warning. Without it, such a field fails the run and is named |
| `-v`, `--verbose` | | Lists every UOM correction and every changed file |
| `--version` | | Prints the package version |

The exit status is 0 on success, 1 when generation or the smoke test fails, and 2
for an unusable argument or input file.

## Output directory

The generator builds the tree and runs the optional smoke test in a temporary
directory. It copies the result to `--out` on success. Unchanged files keep their
timestamps.

Keep `.x3d-cpp-gen.json` in the output directory. It records the files from the
last run so that switching UOM versions removes obsolete headers and sources.
The generator keeps edited obsolete files and unrelated C++ files and lists
them in a warning. If you have output from before the manifest was introduced,
regenerate the original version once before switching versions.

## Smoke test

Without `--no-test` the tool also writes `x3d/nodes/test.cpp`, compiles it with every
node on every CPU (about half a minute on four cores) and runs it. The program creates
each node and checks its field defaults. The run fails if the compiler is missing, the
code does not compile or a check fails.

`test.cpp` has a `main()`. Delete it before you compile the output into a program, or
generate with `--no-test` as above.

## Formatting

Output is formatted with `clang-format` when it is on your PATH; without it the tool
prints a warning and leaves the files unformatted. The style is the repository's
`.clang-format` when the generator runs from a checkout (`uv run x3d-cpp-gen`). The
installed package does not contain that file and uses the built-in LLVM style.

The difference matters only for output that must equal the bindings committed in
x3d-cpp byte for byte. That also needs the formatter version the repository pins.

## Relation to x3d-cpp

The [x3d-cpp](https://github.com/delta9000/x3d-cpp) repository commits this
generator's output and checks it byte for byte, so a program that uses the runtime
already has the bindings. Use this package to generate them from another UOM
revision, or for a program that needs only the node classes.

## License

MIT — see `LICENSE`. The bundled UOM data carries its own attribution; see
`NOTICE`.
