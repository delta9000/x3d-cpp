---
title: Supply resources through the seams
summary: Wire texture, asset, font and script backends into a session and control file access at parse time.
tags: [how-to, seams, embedding]
updated: 2026-12-02
related:
  - ../reference/seam-matrix.md
  - ../explanation/seams.md
  - ../reference/native-host-contract.md
---

# Supply resources through the seams

Choose a callback for the resources your host supplies.
[Seam matrix](../reference/seam-matrix.md) ·
[Seams, ports and backends](../explanation/seams.md)

The session snippets assume you have linked `x3d_cpp::sdk`, included
`x3d/sdk.hpp`, and declared `namespace sdk = x3d::sdk;`. They use `doc` for an
already parsed document. The font and script recipes below are complete
programs with their own build instructions.

## Pick the seam

| You want the host to | Supply | Default without it |
|---|---|---|
| Decode images | `SessionOptions::textureResolver` | Always fails; textured surfaces use the white fallback |
| Resolve resources watched by `LoadSensor` | `SessionOptions::assetResolver` | No bytes |
| Handle external Anchor URLs | `SessionOptions::anchorActivationHandler`. See [Anchor activation](../reference/runtime-session.md#anchor-activation) | The SDK performs no external load |
| Control Inline and EXTERNPROTO reads during parsing | Both `parseDocument` resolver callbacks | Local-file resolution |
| Lay out `Text` with a real font | `SessionOptions::meshOptions.fontMetrics` | `makeMonospaceStub()`: fixed-pitch cells, advance 0.6 em |
| Run `Script` nodes | `SessionOptions::scripts` with an `sdk::ScriptEngine` | Scripts do not run |
| Use another geospatial projection | `SessionOptions::geoProjection` | Built-in ellipsoid conversion |

## Decode textures

A texture resolver takes a URL and returns pixels, `Pending` or a failure.
This one generates a checkerboard for `proc:` URLs and declines everything
else, so a real decoder can be chained behind it:

```cpp
sdk::TextureResolver proc = [](const std::string &url) {
  if (url.rfind("proc:", 0) != 0)
    return sdk::TexturePixelResult::makeFailed();
  sdk::TexturePixels px;
  px.width = px.height = 2;                       // RGBA8, origin bottom-left
  px.rgba = { 255,0,255,255,  0,0,0,255,          // bottom row
              0,0,0,255,  255,0,255,255 };        // top row
  return sdk::TexturePixelResult::makeReady(std::move(px));
};

sdk::SessionOptions options;
options.textureResolver = proc;
auto session = sdk::RuntimeSession::create(std::move(doc), options);
```

Put `<ImageTexture url='"proc:checker"'/>` in a shape's `Appearance`. After
`session->fullSnapshot()`, check the shape's render item for ready
`resolvedPixels` in `item.material.textures`.

## Resolve URLs against the scene's location

Set `sceneDirectory` to your fallback base. Supply your own `hostDecode`
and `hostFetch` functions returning `sdk::TexturePixelResult` and
`sdk::AssetResult`, respectively:

```cpp
sdk::SessionOptions options;
options.baseUrl = sceneDirectory;
options.textureResolverWithBase = [](const std::string &url,
                                     const std::string &baseUrl) {
  return hostDecode(url, baseUrl);   // host joins, confines, fetches, decodes
};
options.assetResolverWithBase = [](const std::string &url, sdk::AssetKind kind,
                                   const std::string &baseUrl) {
  return hostFetch(url, kind, baseUrl);
};
```

Pass the options to `sdk::RuntimeSession::create`. For base selection and
callback precedence, see [Resolver base URLs](../explanation/decisions/0063-resolver-base-urls.md).

## Load slowly without blocking

Start slow I/O in a background load and have the callback return `Pending`
until the result is available. Call `delta()` after each tick to retry
pending extraction resources and collect changes through `updatedMaterial`,
`updatedGeometry`, or `added`. Drive `LoadSensor` byte retries with
`tick()`. An Inline document may return `Pending` too: the Inline stays
unloaded and the session asks again on each tick until it gets the bytes. A
`Pending` EXTERNPROTO in the document being loaded makes `loadDocument` return
`LoadResult::Status::Pending`; load again once the bytes arrive. See
[ADR-0101](../explanation/decisions/0101-pending-inline-content.md).

## Prepare the backend example

The font and script recipes need a C++20 compiler, CMake 3.21 or later, Ninja,
and an x3d-cpp checkout, because the bundled stb font adapter is a source-tree
target. Create an empty directory outside the checkout and
save this as `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.21)
project(resource_host LANGUAGES CXX)

add_subdirectory("${X3D_CPP_SOURCE_DIR}" x3d-cpp EXCLUDE_FROM_ALL)
add_executable(resource_host main.cpp)
target_link_libraries(resource_host PRIVATE
  x3d_cpp::sdk x3d_stbtt x3d_cpp::ecmascript)
```

The installed package exports the callback interfaces and the Duktape engine
(`x3d_cpp::ecmascript`); the stb font adapter is available only when building
from source. An installed-package host can instead supply its own
`FontMetrics` or `ScriptEngine` implementation.

Choose [Use a real font](#use-a-real-font) or [Run scripts](#run-scripts), then
save that recipe's `main.cpp` beside `CMakeLists.txt` before configuring or
building. Each recipe works independently. The first build compiles the SDK
and takes a few minutes.

## Use a real font

First [prepare the backend example](#prepare-the-backend-example). Save the
following program as `main.cpp`. It maps the scene's `SANS` family to a font
file and passes its metrics through `SessionOptions::meshOptions`:

```cpp
#include "x3d/sdk.hpp"
#include "StbttFontMetrics.hpp"
#include <iostream>

namespace sdk = x3d::sdk;

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: resource_host /path/to/font.ttf\n";
    return 1;
  }
  auto metrics = x3d::runtime::io::stbtt::makeStbttFontMetrics(
      {{"SANS", argv[1]}});
  if (!metrics({"SANS", "PLAIN", 'A'}).ready()) {
    std::cerr << "font or glyph unavailable\n";
    return 1;
  }

  sdk::SessionOptions options;
  options.meshOptions.fontMetrics = metrics;
  auto doc = sdk::parseDocument(R"(
    <X3D profile="Immersive" version="4.0"><Scene><Shape>
      <Text string='"Wi"'><FontStyle family='"SANS"' style="PLAIN"/></Text>
    </Shape></Scene></X3D>)");
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  auto snapshot = session->fullSnapshot();
  std::cout << "glyph ready; placements=" << snapshot.added.size() << '\n';
}
```

From your example directory, configure, build and run with the checkout's
bundled font. Replace `/path/to/x3d-cpp` with your checkout path in both places:

```sh
cmake -S . -B build -G Ninja \
  -DX3D_CPP_SOURCE_DIR=/path/to/x3d-cpp \
  -DX3D_CPP_BUILD_TESTS=OFF -DX3D_CPP_ENABLE_DEV_TOOLING=OFF \
  -DX3D_CPP_BUILD_STBTT=ON -DX3D_CPP_BUILD_SCRIPT=ON
cmake --build build --target resource_host --parallel 2
./build/resource_host /path/to/x3d-cpp/third_party/fonts/LiberationSans-Regular.ttf
```

```text
glyph ready; placements=1
```

To draw rasterized glyphs, also supply a
[glyph atlas](../reference/subsystems/extract-text.md#optional-glyph-atlas).
See [Font metrics](../reference/subsystems/system-font-metrics.md) for the
adapter contract.

## Run scripts

First [prepare the backend example](#prepare-the-backend-example). Save the
following program as `main.cpp`, replacing it if you already tried the font
recipe. It gives the session the bundled Duktape backend, which runs every
Script node in the scene:

```cpp
#include "x3d/sdk.hpp"
#include "EcmaScriptBackend.hpp"
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;

int main() {
  auto doc = sdk::parseDocument(R"(
    <X3D profile="Immersive" version="4.0"><Scene>
      <Script DEF="Reporter"><![CDATA[
        function initialize() { Browser.print("script initialized\n"); }
        function prepareEvents() { Browser.print("script tick\n"); }
      ]]></Script>
    </Scene></X3D>)");
  sdk::SessionOptions options;
  options.scripts.engines.push_back(std::make_shared<x3d::runtime::EcmaScriptBackend>());
  options.scripts.browserName = "resource-host";
  auto session = sdk::RuntimeSession::create(std::move(doc), std::move(options));
  const auto &scripts = session->scripts();
  auto reporter = session->scene().resolve("Reporter");
  auto *script = dynamic_cast<x3d::nodes::Script *>(reporter.get());
  if (!script || scripts->handleFor(script) == sdk::kInvalidScriptHandle) {
    std::cerr << "script failed to load\n";
    return 1;
  }
  session->tick(0.0);
  std::cout << scripts->saiFor(script)->log();
}
```

From your example directory, configure, build and run. Replace
`/path/to/x3d-cpp` with your checkout path:

```sh
cmake -S . -B build -G Ninja \
  -DX3D_CPP_SOURCE_DIR=/path/to/x3d-cpp \
  -DX3D_CPP_BUILD_TESTS=OFF -DX3D_CPP_ENABLE_DEV_TOOLING=OFF \
  -DX3D_CPP_BUILD_STBTT=ON -DX3D_CPP_BUILD_SCRIPT=ON
cmake --build build --target resource_host --parallel 2
./build/resource_host
```

```text
script initialized
script tick
```

External script URLs are fetched through `options.scripts.resolver`, or the
session's asset resolvers when it is null; set `options.scripts.sceneFactory`
for `Browser.createX3DFromString`. All `ScriptOptions` members are in
[Scripts in a session](../reference/runtime-session.md#scripts-in-a-session).
A host that needs `setResourceLimits` builds its own `sdk::ScriptSystem`,
calls it before enrolling any script, and registers it with
`ScriptSystem::attachTo(system, scene(), context())`. Call budget, heap and quota defaults are in
[Script execution](../reference/subsystems/system-script.md#limits);
what script code can call is in the [Script ECMAScript API](../reference/script-api.md).

## Control file access at parse time

To control reads, parse from memory and pass both resolver callbacks to
`parseDocument`, after the encoding and base URL. To deny both kinds of
reads for an XML document in `text`, use these callbacks:

```cpp
auto denyProto = [](const auto &, const auto &)
    -> std::shared_ptr<x3d::runtime::ProtoDeclaration> { return nullptr; };
auto denyInline = [](const auto &, const auto &)
    -> std::shared_ptr<sdk::Scene> { return nullptr; };
auto doc = sdk::parseDocument(text, sdk::Encoding::XML, {}, denyProto, denyInline);
```

If your callbacks parse nested documents, carry the same policy into each
parse. [Recursive asset loader policy](../reference/subsystems/asset-loader-policy.md)

## Build the optional backends

Ready-made backends for decoding, fonts, fetching and scripts are behind build
options; see [Build and install the SDK](build-and-install.md#turn-on-optional-backends)
and the per-seam pages linked from the [seam matrix](../reference/seam-matrix.md).

## Related

- [Native host contract](../reference/native-host-contract.md)
