---
title: Import a model
summary: Convert a glTF, BVH, OBJ, FBX, USD or Gaussian splat file to X3D with `x3d import` or importFile().
tags: [how-to, import, gltf, bvh, usd, assimp, cli]
updated: 2026-12-30
related:
  - ../reference/subsystems/asset-import.md
  - ../reference/subsystems/gltf-export.md
---

# Import a model

What each format carries into X3D, and what is approximated, is in the
[mesh import reference](../reference/subsystems/asset-import.md).

## 1. Build the backends you need

Skip this step for glTF, BVH and Gaussian splats: every `x3d` reads them, the
installed one included. Configure the optional backends as needed:

```sh
# Assimp needs a system package, e.g. `apt-get install libassimp-dev`.
cmake --preset dev -DX3D_CPP_BUILD_STB=ON -DX3D_CPP_BUILD_ASSIMP=ON -DX3D_CPP_BUILD_USD=ON
cmake --build --preset dev --target x3d_cli
```

The `import` preset (`mise run build-import`) does the same in `build-import/`
and runs the import tests. `X3D_CPP_BUILD_STB` lets the importer re-encode
images that are not PNG or JPEG. `x3d import --list-backends` shows what the
binary has. In step 2, run `build/x3d` to use the backends you just built.

## 2. Convert from the command line

```sh
x3d import model.glb -o out/model.x3d --verify --stats
```

- Textures go to `out/assets/`, once each, named by content hash. Pass
  `--assets-dir` to put them elsewhere, or `--no-textures` to skip them.
- The encoding follows the output extension: `.x3d`, `.x3dv`, `.x3dj` or `.json`.
- The profile is the smallest that fits. Pass `--profile full` to keep Full.
- `--verify` re-reads the output and checks the document and its ROUTEs.
  Exit code 3 means it found a diagnostic, and comes before the 4 of `--fail-on-loss`.
- `--report loss.json` writes what the import dropped or approximated as JSON, and
  `--fail-on-loss` makes exit code 4 mean that something was dropped. See
  [Loss report](../reference/subsystems/cli-suite.md#loss-report).
- A model with animations gets one looping TimeSensor per animation. Only the
  first starts enabled; pass `--autoplay all` or `--autoplay none` to change
  that.

An FBX model comes out in metres by the unit its file states, a centimetre when it states
none. If the model is 100 times too small, the file was made in metres without saying so: put
its content in a Transform with `scale="100 100 100"`, or export it again with the unit set.

For a material whose index of refraction, clearcoat or specular colour matters, add
`--emit-glsl out/shaders` to write one fragment shader per material.

To import a BVH file whose source lengths are already in metres, run:

```sh
x3d import capture.bvh -o out/capture.x3d --bvh-unit m --verify
```

Omit `--bvh-unit` for a centimetre-based capture. Check that the output
contains an `HAnimHumanoid` with an `HAnimMotion`. See
[BVH mapping and options](../reference/subsystems/asset-import.md#bvh).

A Gaussian splat capture (`.spz`, or a `.ply` from 3D Gaussian Splatting or
SuperSplat) becomes one GaussianSplats node:

```sh
x3d import garden.spz -o out/garden.x3d
```

To place one in a scene without converting it, name the file in an Inline:
`<Inline url='"garden.spz"'/>`. If the scene lies on its side, wrap it in a
Transform: a `.ply` does not say
[which way is up](../reference/subsystems/extract-splats.md#capture-files).

For an imported skin with Mixamo, CMU BVH, or VRM bone names, add `--hanim`.

```sh
x3d import character.glb -o out/character.x3d --hanim
x3d validate out/character.x3d
```

Check `HAnimJoint.name` for the standard name and `description` for the
source name. Unmapped names appear in the import warnings. See
[HAnim import](../reference/subsystems/asset-import.md#hanim-import) for
the naming and frame rules.

## 3. Check the round trip

`x3d extract` writes glTF, so a scene can go out and back:

```sh
x3d extract scene.x3d -o scene.glb
x3d import scene.glb -o back/scene.x3d --verify
```

## 4. Import from code

```cpp
#include "x3d/sdk.hpp"

#include <fstream>
#include <iostream>
namespace sdk = x3d::sdk;

sdk::ImportOptions opts;
opts.outputPath = "out/model.x3d";   // texture urls are relative to this
opts.hanim = true;                   // optional standard joint names and rest frame
sdk::ImportResult r = sdk::importFile("model.glb", opts);
for (const auto &w : r.report.allWarnings()) std::cerr << w.message << "\n";
std::ofstream("out/model.x3d") << sdk::XmlWriter{}.writeDocument(r.document);
```

`importFile` throws `std::runtime_error` when no backend reads the file or the
backend fails. To add the optional backends, link `x3d_import_assimp` or
`x3d_import_usd` from the source tree and pass a registry:

```cpp
#include "AssimpSource.hpp"
#include "UsdSource.hpp"

auto reg = sdk::importer::builtinBackends();
sdk::importer::addAssimpBackend(reg);
sdk::importer::addUsdBackend(reg);
sdk::ImportResult r = sdk::importFile("model.usdz", opts, reg);
```

Set `opts.decoder = x3d::runtime::io::stb::makeStbTextureResolver();` (from
`StbTextureResolver.hpp`, `x3d_stb`) to have images that are not PNG or JPEG
written as PNG.

## Related

- [Mesh import](../reference/subsystems/asset-import.md)
- [glTF export](../reference/subsystems/gltf-export.md)
