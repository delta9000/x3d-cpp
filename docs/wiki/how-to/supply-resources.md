---
title: Supply resources through the seams
summary: Give a session your texture and asset callbacks, load without blocking, and control file access at parse time.
tags: [how-to, seams, embedding]
updated: 2026-12-23
related:
  - use-a-real-font.md
  - run-scripts-in-your-host.md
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
already parsed document. Fonts and Scripts have their own guides:
[Use a real font](use-a-real-font.md) and
[Run Scripts in your host](run-scripts-in-your-host.md).

## Pick the seam

| You want the host to | Supply | Default without it |
|---|---|---|
| Decode images | `SessionOptions::textureResolver` | Always fails; textured surfaces use the white fallback |
| Resolve resources watched by `LoadSensor` | `SessionOptions::assetResolver` | No bytes |
| Handle external Anchor URLs | `SessionOptions::anchorCandidateHandler` or `anchorActivationHandler`. See [Anchor activation](../reference/runtime-session.md#anchor-activation) | The SDK performs no external load |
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

## Decode PNG and JPEG files

The SDK decodes no image files unless the host asks for it. Configure with `-DX3D_CPP_BUILD_STB=ON`, link
`x3d_stb` beside `x3d_cpp::sdk`, and hand the decoder the bytes of your own fetch:

```cpp
#include "StbTextureResolver.hpp"

// Yours: hostJoin puts a relative url behind the scene's directory and refuses a way out of it.
std::string hostJoin(const std::string &url, const std::string &base);
sdk::AssetResult readBytes(const std::string &path, sdk::AssetKind);

const auto decode = x3d::runtime::io::stb::makeStbTextureResolver(readBytes);
options.textureResolverWithBase = [decode](const std::string &url, const std::string &base) {
  return decode(hostJoin(url, base));
};
```

`makeStbTextureResolver()` without an argument opens the path itself. Use that only for worlds you trust.
[Image decoding](../reference/subsystems/system-texture-decode.md) has the other formats.

## Resolve URLs against the scene's location

Each url reaches your callbacks with the base of the document that holds it.
`parseFile` records the file's directory. When you parse from memory, pass the
directory yourself, or the base arrives empty:

```cpp
auto doc = sdk::parseDocument(text, sdk::Encoding::XML, sceneDirectory);
```

`options.baseUrl` covers only nodes that came from no document, such as those
your host builds in code. Supply your own `hostDecode` and `hostFetch`
functions returning `sdk::TexturePixelResult` and `sdk::AssetResult`:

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

If a fetch was redirected, pass the last URL to
`sdk::AssetResult::makeReady(bytes, finalUrl)` so the document's own relative
URLs resolve from there.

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

To load a world and everything it names from your own store, make both callbacks from one
`sdk::AssetResolver`. They ask it for whole urls, and nested documents too:

```cpp
#include "x3d/import.hpp"   // link x3d_cpp::import, for Inlines that name glTF

std::map<std::string, std::vector<std::uint8_t>> files;   // your store

sdk::AssetResolver store = [&files](const std::string &url, sdk::AssetKind) {
  const auto file = files.find(url);   // "memory://shop/lamp.x3d"
  return file == files.end() ? sdk::AssetResult::makeFailed()
                             : sdk::AssetResult::makeReady(file->second);
};
const auto loaders = sdk::assetResolversWithGltf(store);
sdk::LoadResult loaded = sdk::loadDocument(text, sdk::Encoding::XML, "memory://shop",
                                           loaders.proto, loaders.inlineScene);
sdk::SessionOptions options;
options.baseUrl = "memory://shop";
options.inlineResolver = loaders.inlineScene;   // for Inlines that load during the run
options.protoResolver = loaders.proto;
```

`x3d::codec::assetResolversFrom(store)` does the same without the import library. A session without an
`inlineResolver` never asks again for an Inline that was `Pending`. `loaded.document` holds the world when
`loaded.ok()`; `loaded.message` and `loaded.line` say what is wrong otherwise, and
`loaded.document.inlineWarnings` what an Inline had: its `kind`, `inlineDEF`, `detail` to show, and `resource`
with the [reason](../reference/subsystems/inline-expand.md#fetched-and-runtime-diagnostics) and the url.

If your callbacks parse nested documents, carry the same policy into each
parse. [Recursive asset loader policy](../reference/subsystems/asset-loader-policy.md)

## Build the optional backends

Ready-made backends for decoding, fonts, fetching and scripts are behind build
options; see [Build, embed and install x3d-cpp](build-and-install.md#turn-on-optional-backends)
and the per-seam pages linked from the [seam matrix](../reference/seam-matrix.md).

## Related

- [Native host contract](../reference/native-host-contract.md)
