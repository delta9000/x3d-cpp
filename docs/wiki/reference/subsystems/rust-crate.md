---
title: Rust crate
summary: What the x3d crate covers, how it links the C library, and its rules for resources, events and threads.
tags: [reference, subsystem, rust, c-api]
updated: 2026-12-29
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

`request.url` keeps the percent escapes that the document has: decode them to open a file whose name has a
space.

`cargo doc --open` in `adapters/c_api/rust` shows every type and call, those of `x3d::sys` too.
Two programs in its `examples` directory show a whole host:

| Program | Shows |
|---|---|
| `cargo run --example draw_list [WORLD]` | [A renderer's list](#drawing) of items, kept up to date from tick to tick, with cameras, layers and lights |
| `cargo run --example click_and_edit` | A click at a window position, a closure that hears it, a new node in answer, and a walk key |

## Building

The build script needs libclang, for bindgen. It takes the library and its header from the first of these:

| Set | Library | Header |
|---|---|---|
| `X3D_C_LIB_DIR`, the directory of a built `x3d_c` | That directory | The prefix's when `X3D_C_PREFIX` is set too, else the source tree's own |
| `X3D_C_PREFIX`, the prefix of an [installed library](../../how-to/build-and-install.md#install-the-c-library-and-the-tools) | Its `lib` or `lib64` | Its `include` |
| Neither | The one that [`x3d_c.pc`](../../how-to/use-x3d-cpp-from-c.md#build-without-cmake) names. `PKG_CONFIG_PATH` leads pkg-config to a prefix outside its own directories | As it names |

| Also | Meaning |
|---|---|
| `X3D_C_INCLUDE_DIR` | Directory that holds `x3d/x3d_c.h`, in place of the one above |
| `X3D_C_LIB_NAME` | Library name to link. Default `x3d_c` |

The install does not hold the crate itself: take it from the source tree of the same
version, by path or as a git dependency.

```sh
export PKG_CONFIG_PATH=/path/to/x3d-cpp/install/lib/pkgconfig
cargo run
```

The crate links the shared library. How a program finds it when it starts:

| Started by | Finds the library |
|---|---|
| `cargo run`, `cargo test` | Without more, also when another crate such as `x3d-wgpu` depends on `x3d` |
| Itself, on Linux or macOS | Through a run path that its own `build.rs` adds, because Cargo does not pass on the one of a dependency. The program needs `x3d` as a direct dependency for this |
| Itself, on Windows | With `x3d_c.dll` beside it |

```rust
fn main() {
    let lib = std::env::var("DEP_X3D_C_LIB_DIR").unwrap();
    println!("cargo:rustc-link-arg=-Wl,-rpath,{lib}");
}
```

A program that ships with the library beside it uses `$ORIGIN` on Linux and
`@executable_path` on macOS in place of `{lib}`. There is no static linking: the install has
[the shared library alone](../../explanation/decisions/0127-install-ships-the-c-abi.md).

`Document::parse` and the import functions fail with `Status::Unsupported` when the library's
ABI major differs from the header's or its minor is older.

## Coverage

| Type | Covers |
|---|---|
| `Document` | Parsing every encoding, glTF and splat import, validation, `<meta>`, writing, the urls it loads something from |
| `Resolver`, `ResourceRequest`, `Answer` | The bytes of every url, with pending answers, redirects and [autoRefresh](system-asset-io.md#autorefresh) numbers |
| `Cancel` | Stopping a load, a session's start or its next tick from another thread. `Document::with_cancel` adds one to an imported document |
| `Session` | Ticks, surface size, camera, viewpoints, navigation, sound, FontLibrary list, Script output and time limit, the description, browser options and rendering properties that Scripts share with the program, Inline load problems, [hints](validation.md#hints), and `serve` for [remote control](../c-api/sessions.md#x3drc) |
| `Session`, fields | `find_def`, `field`, `set_field` and `post_event` [with Rust values](#fields-every-frame), and `body_state` of a RigidBody |
| `audio_queue` | [Sound for a device's callback](#sound) |
| `Contact`, `ContactPhase`, `Touch` | [Rigid-body contacts](../c-api/services.md#contacts) of the last tick, with `SessionOptions::contacts` and `Session::contacts`. `Session::follow_body` keeps a Transform on a body |
| `Movie`, `MovieTexture` | [Movies](../c-api/render-feed.md#movies): opening and decoding one on any thread, the ones a world shows, `Session::set_movie` |
| `Changes`, `Mesh`, `Material`, `Texture`, `Environment`, `Layer` | [What to draw](#drawing): `Session::snapshot` and `delta`, the `item_*` calls, layers, cameras, lights, Background and Fog. `projection` makes a camera's matrix |
| `Edit`, `Place` | [Live edits](../c-api/sessions.md#editing-a-running-scene): `Session::create_nodes`, `insert`, `remove`, `edit`, `children`, `add_route` and `remove_route` |
| `Listener` | `Session::listen` calls a closure with every value of a field, until `stop_listening` or the end of the session |
| `Session`, input | Pointer, zoom, pan, travel, look, direction keys, KeySensor and StringSensor keys, what is under the pointer |
| `Node`, `Outline`, `Field` | Looking into a world: `Session::outline` lists the [open part of the scene](../c-api/sessions.md#outline), `fields` and `field_text` give a node's fields and their values as text, `set_field_text` changes one (`Document::set_field_text` does so in a document), `nodes_at_pointer` the nodes down to the object under the pointer, `node_path` and `find_path` find a node again after a reload, `child_counts` of a session and of a document tells whether a path can lead to different nodes in the two, and `write` gives the running world as text |
| `Tileset`, `TileSelection`, `tileset_frame` | [3D Tiles](../c-api/tiles.md): the tiles a camera needs, and `Session::show_tiles` to put them into the running world |
| `Event` | Anchor activations, `Browser.loadURL` and `Browser.replaceWorld` |

Everything else is in `x3d::sys`, the bindgen output of `x3d_c.h`: particles, volumes, splats, skinning on
the GPU, author shaders, views with eyes of their own, glyphs and more. `Session::as_ptr`, `Node::as_ptr` and
`Mesh::as_ptr` give the handles, and `Session::node_from_ptr` takes one back. `check`, `out`, `sized` and
`ptr_out` turn a status into a `Result`.

## Options

| Struct | Fields |
|---|---|
| `LoadOptions` | `encoding`, `base`, `cancel`, `timeout`, `max_input_bytes`, `max_nodes`, `defer_extern_protos`, `extensions` |
| `SessionOptions` | `url`, `size`, `pixels_per_point`, `interactive`, `scripts`, `physics`, `contacts`, `audio`, `audio_input`, `dis`, `start_time`, `script_tick_budget`, `browser_options`, `rendering` |

Input, Scripts where the library has an engine, and physics are on by default.
`Document::start_with` sets the [other session options](../c-api/sessions.md#session-options), such as the
glyph handler and the texture decoder.

## Drawing

```rust
session.tick(seconds)?;
let changes = session.delta()?;
for item in changes.removed {
    gpu.forget(item);
}
for item in changes.added {
    let (mesh, material) = (session.item_deformed_mesh(item)?, session.item_material(item)?);
    gpu.add(item, mesh.positions(), mesh.indices(), material.diffuse, session.item_transform(item)?);
}
```

- The first `delta` lists every item, and so does `snapshot`. The other lists of `Changes` say which call to
  make again for which item. [Shading an item](../c-api/render-feed.md#shading-an-item) has the rules
  for the colour.
- `item_deformed_mesh` is `item_mesh` in the current pose of an H-Anim skeleton, and the same for other items.
  A new item is not listed in `updated_skin_pose` too. `item_info` tells which items share a mesh and
  `item_skinned` which have a pose of their own.
- `Mesh`, `Material` and `Environment` are copies that outlive the item. Each reads as the C struct it stands
  for: `mesh.topology`, `material.roughness`. Their methods give the lists as slices.
- `item_path` names the nodes an item comes from, so a click or an edit can find what is drawn.
- The resolver is not asked for pictures: `Texture::urls` and `Texture::base` say what to load. With
  `x3d_session_options.texture_decoder` set through `start_with`, `Texture::pixels` has them instead.

## Listening and editing

```rust
let button = session.find_def("Button")?;
let (send, clicks) = std::sync::mpsc::channel();
session.listen(button, "touchTime", move |time: f64| _ = send.send(time))?;
session.tick(seconds)?;
for _ in clicks.try_iter() {
    let (nodes, _) = session.create_nodes("<PointLight location='0 3 0'/>")?;
    session.insert(None, "", usize::MAX, nodes[0])?;
}
```

A closure runs inside the tick and cannot use the session, so it hands on what it hears. An edit changes the
world at once, and what is drawn at the next tick. `Session::edit` makes several edits as one, or none of them.

## Fields every frame

Find a node once and keep the `Node`: it can be copied and stays valid as long as its node is in the world.

```rust
let drone = session.find_def("DroneBody")?;
let model = session.find_def("DroneModel")?;
let score = session.find_def("ScoreScript")?;
session.follow_body(model, drone)?;
loop {
    session.set_field(drone, "forces", &[[0.0, lift, 0.0]])?;
    session.post_event(score, "add", 1)?;
    session.tick(seconds)?;
    let speed = session.body_state(drone)?.linear_velocity;
    let battery: f32 = session.field(score, "battery")?;
}
```

- The field's own type decides how a value is taken: `[f32; 3]` sets an `SFVec3f` and an
  `SFColor`, `[f32; 4]` an `SFRotation`, an `SFVec4f` and an `SFColorRGBA`. The documentation
  of `FieldInput` has the whole table. A value that does not fit is `Status::Type`.
- One value sets an SF field, and a slice, an array or a `Vec` by reference an MF field.
- `f64` values also set 32-bit fields, rounded, so number literals need no suffix.
- The crate allocates only for lists of strings, of images and of rounded numbers, and for a
  name of 64 bytes or more. The library copies the value.
- Both calls take effect at the next tick. `set_field` is for `inputOutput` fields, `post_event`
  also for `inputOnly` ones. `field` reads the value of now.
- With the native wgpu host, `view.session().world.borrow_mut()` is the `Session`.

## Sound

`audio_queue` connects a session with the callback of a sound device, which runs on a thread
of its own. With [cpal](https://crates.io/crates/cpal), for a device that takes `f32`:

```rust
let ahead = Duration::from_millis(100);
let (mut pump, mut feed) = x3d::audio_queue(channels, sample_rate, ahead);
let stream = device.build_output_stream(
    config,
    move |data: &mut [f32], _: &cpal::OutputCallbackInfo| feed.fill(data, |sample| sample),
    |error| eprintln!("{error}"),
    None,
)?;
stream.play()?;
// Each frame, after the tick:
pump.render(&mut session)?;
```

The session needs `SessionOptions::audio`. A frame longer than `ahead` is heard as silence.
`pump.volume` scales the sound, `render` returns the loudest sample, and the second argument of
`fill` converts to the device's sample type. `apps/browser/src/sound.rs` is a whole
example that also handles other sample types and a device that goes away.

## Rules

- **Threads:** a `Document`, `Session` or `Tileset` can move to another thread and is used by one at a
  time. None is `Sync`. A `Movie` belongs to no session and decodes on any thread. A resolver must be `Send`.
- **Resolver:** it runs inside the load or the tick that needs the bytes, so answer
  `Pending` while a fetch runs elsewhere. A document, its session and the worlds its Scripts
  make share one resolver. A panic in it ends the process.
- **Events:** a tick queues them and `take_events` returns them. An Anchor's first url is
  accepted on the host's behalf, so the host tries the urls of a `Request` in order.
- **Pointer:** `set_pointer` takes surface pixels from the top left, in the size of
  `SessionOptions::size` or `Session::set_surface`. A tick takes one change of the button, so a click is a
  press, a tick, a release and a tick.
- **Viewer pose:** `set_viewer_pose` takes a rigid camera-to-world matrix, column-major, with
  the camera looking along its -Z and +Y up. That is the inverse of a view matrix.
- **Strings:** every string returned is a copy.

`mise run rust-check` runs the format check, clippy and the tests.
