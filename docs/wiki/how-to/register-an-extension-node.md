---
title: Register a native extension node
summary: Bind a host-defined C++ node to an EXTERNPROTO URN and use it across nested asset documents.
tags: [how-to, embedding, externproto, ext-firewall]
updated: 2026-12-23
related:
  - build-and-install.md
  - ../reference/subsystems/ext-firewall.md
  - ../reference/subsystems/reflection.md
  - ../reference/subsystems/asset-loader-policy.md
---

# Register a native extension node

Add x3d-cpp to your C++20 host's build with `X3D_CPP_BUILD_EXT` on, and link
`x3d_cpp::sdk` and `x3d_cpp::ext`
([Build, embed and install x3d-cpp](build-and-install.md#embed-it-in-a-c-project)).

## Define and register the node

1. Implement your `X3DNode` subclass. Give it a stable `nodeTypeName()` that
   does not collide with a standard node type, and return `FieldInfo`
   descriptors from `fields()` for the X3D fields you want to expose. Supply
   the appropriate getter and setter thunks, and return the intended parent
   slot from `defaultContainerField()`. [Reflection layer](../reference/subsystems/reflection.md)
2. Choose a URN you control. Include a version suffix if you intend to publish
   distinct versions of the interface.
3. Add an `ExtensionNodeSpec` to an `ExtensionRegistry` before loading the
   world. List the reflected names to expose and give the factory a fresh node
   to return on each call. See the field selection and default rules in
   [Ext firewall](../reference/subsystems/ext-firewall.md#native-extension-registration).

Suppose your host implements `HostGauge` as a child node with an `inputOutput`
`SFFloat` named `gain` and an `initializeOnly` `SFString` named `channel`.
Place this setup code where that class is visible:

```cpp
#include <x3d/sdk.hpp>
#include <x3d/ext.hpp>
#include <memory>
#include <optional>
#include <string>
#include <vector>

x3d::ext::ExtensionRegistry registry;
registry.add({
    .urn = "urn:example:ext:HostGauge:1",
    .name = "HostGauge",
    .factory = [] { return std::make_shared<HostGauge>(); },
    .fields = std::vector<std::string>{"gain", "channel"},
    .access = std::nullopt,
});
```

## Declare and instantiate it in X3D

Use the registered URN and declare the matching field types and access types.
Put authored values on the `ProtoInstance`:

```xml
<X3D profile="Immersive" version="4.0">
  <Scene>
    <ExternProtoDeclare name="HostGauge" url='"urn:example:ext:HostGauge:1"'>
      <field name="gain" type="SFFloat" accessType="inputOutput"/>
      <field name="channel" type="SFString" accessType="initializeOnly"/>
    </ExternProtoDeclare>
    <ProtoInstance name="HostGauge" DEF="Gauge">
      <fieldValue name="gain" value="2.5"/>
      <fieldValue name="channel" value="wand"/>
    </ProtoInstance>
  </Scene>
</X3D>
```

Install the registry on the parse resolver. Here `text` contains the XML above
and `sourceDirectory` is the base for relative document URLs:

```cpp
auto resolver = x3d::ext::install(registry, x3d::codec::localFileProtoResolver);
auto doc = x3d::sdk::parseDocument(
    text, x3d::sdk::Encoding::XML, sourceDirectory, resolver);
```

Check that `doc.protoWarnings` is empty and that `doc.scene.resolve("Gauge")`
returns a `HostGauge` with gain `2.5` and channel `wand`. Instantiate it a
second time with another `DEF` and different field values to check that the
two instances have independent state.

## Load nested documents with the same registry

When the host supplies an `AssetResolver` named `assets`, pass the decorator to
the paired asset loader and use both returned callbacks:

```cpp
#include <AssetDocumentResolvers.hpp>

auto loaders = x3d::codec::assetResolversFrom(
    assets, x3d::sdk::Encoding::Unknown,
    x3d::ext::decorateProtoResolver(registry));
auto doc = x3d::sdk::parseDocument(
    text, x3d::sdk::Encoding::XML, sourceDirectory,
    loaders.proto, loaders.inlineScene);
```

If your session loads Inline nodes at runtime, set
`SessionOptions::inlineResolver` to `loaders.inlineScene` before creating the
session. Check that the gauge still expands after moving the scene content
into an asset-loaded Inline or an external PROTO document.
[Asset loader policy](../reference/subsystems/asset-loader-policy.md)

## Apply the recipe to BinaryGeometry-style content

For X3DOM BinaryGeometry content, a CAVE host can wrap its native geometry
class with a versioned EXTERNPROTO URN, expose the URL and layout fields it
needs, and place the resulting `ProtoInstance` in the Shape's geometry slot.
The host owns bare-tag adaptation and format decoding. It converts
`<BinaryGeometry>` tags into the declaration and instance form and decodes
the XBG data for its geometry pipeline.
