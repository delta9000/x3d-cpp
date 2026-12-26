---
title: Rust crate
summary: What the x3d crate covers, how it links the C library, and its rules for resources, events and threads.
tags: [reference, subsystem, rust, c-api]
updated: 2026-12-25
related:
  - ../c-api/index.md
  - python-c-api.md
  - ../examples/wgpu-host.md
---

# Rust crate

The `x3d` crate in `adapters/c_api/rust` runs the [C API](../c-api/index.md) from safe Rust.
It has no dependencies at run time beyond the C library.

```rust
use x3d::{Answer, Document, LoadOptions, ResourceRequest, SessionOptions};

let bytes = std::fs::read("world.x3d")?;
let resolver = |request: ResourceRequest| match std::fs::read(request.url) {
    Ok(bytes) => Answer::ready(bytes),
    Err(_) => Answer::Failed,
};
let options = LoadOptions { base: "worlds/".into(), ..Default::default() };
let mut session = Document::parse(&bytes, resolver, options)?.start(SessionOptions::default())?;
session.tick(0.0)?;
for view in session.viewpoints()? {
    println!("{}", view.description);
}
```

## Building

The build script needs libclang, for bindgen, and these variables:

| Variable | Meaning |
|---|---|
| `X3D_C_PREFIX` | Prefix of an [installed library](../../how-to/build-and-install.md#install-the-c-library-and-the-tools): takes the library from its `lib` or `lib64` and the header from its `include` |
| `X3D_C_LIB_DIR` | Directory of the `x3d_c` library, before the prefix. Required without one |
| `X3D_C_LIB_NAME` | Library name to link. Default `x3d_c` |
| `X3D_C_INCLUDE_DIR` | Directory that holds `x3d/x3d_c.h`. Default the prefix's `include`, else the source tree's own header |

The install does not hold the crate itself: take it from the source tree of the same
version, by path or as a git dependency.

The crate's own tests find the library through a run path. Cargo does not pass a run path on
to a dependent program, so on Linux and macOS the program's own `build.rs` adds one:

```rust
fn main() {
    let lib = std::env::var("DEP_X3D_C_LIB_DIR").unwrap();
    println!("cargo:rustc-link-arg=-Wl,-rpath,{lib}");
}
```

`Document::parse` and the import functions fail with `Status::Unsupported` when the library's
ABI major differs from the header's or its minor is older.

## Coverage

| Type | Covers |
|---|---|
| `Document` | Parsing every encoding, glTF and splat import, validation, `<meta>`, writing, the urls it loads something from |
| `Resolver`, `ResourceRequest`, `Answer` | The bytes of every url, with pending answers, redirects and [autoRefresh](system-asset-io.md#autorefresh) numbers |
| `Cancel` | Stopping a load, a session's start or its next tick from another thread. `Document::with_cancel` adds one to an imported document |
| `Session` | Ticks, surface size, camera, viewpoints, navigation, sound, FontLibrary list, Script output and time limit, the description, browser options and rendering properties that Scripts share with the program, Inline load problems, and `serve` for [remote control](../c-api/sessions.md#x3drc) |
| `Contact`, `ContactPhase`, `Touch` | [Rigid-body contacts](../c-api/services.md#contacts) of the last tick, with `SessionOptions::contacts` and `Session::contacts`. `Session::follow_body` keeps a Transform on a body |
| `Movie`, `MovieTexture` | [Movies](../c-api/render-feed.md#movies): opening and decoding one on any thread, the ones a world shows, `Session::set_movie` |
| `Session`, input | Pointer, zoom, pan, travel, look, direction keys, KeySensor and StringSensor keys, what is under the pointer |
| `Node`, `Outline`, `Field` | Looking into a world: `Session::outline` lists the [open part of the scene](../c-api/sessions.md#outline), `fields` and `field_text` give a node's fields and their values as text, `set_field_text` changes one (`Document::set_field_text` does so in a document), `nodes_at_pointer` the nodes down to the object under the pointer, `node_path` and `find_path` find a node again after a reload, `child_counts` of a session and of a document tells whether a path can lead to different nodes in the two, and `write` gives the running world as text |
| `Tileset`, `TileSelection`, `tileset_frame` | [3D Tiles](../c-api/tiles.md): the tiles a camera needs, and `Session::show_tiles` to put them into the running world |
| `Event` | Anchor activations, `Browser.loadURL` and `Browser.replaceWorld` |

Everything else, such as the render feed, typed field values and live edits, is in `x3d::sys`, the
bindgen output of `x3d_c.h`. `check`, `out` and `sized` turn a status into a `Result`.
`Document::start_with` sets session options that have no field in `SessionOptions`.

## Rules

- **Threads:** a `Document`, `Session` or `Tileset` can move to another thread and is used by one at a
  time. None is `Sync`. A `Movie` belongs to no session and decodes on any thread. A resolver must be `Send`.
- **Resolver:** it runs inside the load or the tick that needs the bytes, so answer
  `Pending` while a fetch runs elsewhere. A document, its session and the worlds its Scripts
  make share one resolver. A panic in it ends the process.
- **Events:** a tick queues them and `take_events` returns them. An Anchor's first url is
  accepted on the host's behalf, so the host tries the urls of a `Request` in order.
- **Pointer:** `set_pointer` takes surface pixels from the top left. It gives each layer of a
  LayerSet its own ray.
- **Strings:** every string returned is a copy.

`mise run rust-check` runs the format check, clippy and the tests.
