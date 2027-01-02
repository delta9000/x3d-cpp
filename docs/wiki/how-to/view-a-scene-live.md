---
title: View a scene while you edit it
summary: Run `x3d view` to see a scene in the browser, reloaded on every save, with its validate report and Script errors; add `--edit` to edit it in the page.
tags: [how-to, cli, view, browser, wasm, webgpu]
updated: 2026-12-23
related:
  - ../reference/subsystems/cli-suite.md
  - ../reference/examples/web.md
---

# View a scene while you edit it

`x3d view` serves a scene and the browser viewer from your machine. The page
reloads the world each time you save a file in the scene's folder and lists
what `x3d validate` reports, including Scripts that do not compile.

## 1. Build the viewer and the tool

Skip this step if you [downloaded the tools](get-the-tools.md) for Linux or macOS: they have the
viewer. In step 2, run `x3d` instead of `build/x3d`. Windows does not support `x3d view`.

The viewer is the C ABI compiled to WebAssembly. `mise run web` builds it with
[emsdk](https://emscripten.org/docs/getting_started/downloads.html) and
[Rust](https://rustup.rs) and stages
it in `build-web/site/`. Get the emsdk version CI builds with, then build from
the checkout:

```sh
git clone https://github.com/emscripten-core/emsdk ~/emsdk
~/emsdk/emsdk install 7.0.4
~/emsdk/emsdk activate 7.0.4
source ~/emsdk/emsdk_env.sh
rustup target add wasm32-unknown-unknown
mise run web
cmake --preset dev
cmake --build --preset dev --target x3d_cli
```

`mise run` needs [mise](https://mise.jdx.dev/getting-started.html). Without it,
install the [Slang](https://github.com/shader-slang/slang/releases) compiler
`slangc` in the version `mise.toml` pins, and run the commands under
`[tasks.web]` there in bash from the checkout root.

A tool built in the checkout finds `build-web/site/` by itself. `cmake --install`
copies a staged `build-web/site/` to `share/x3d_cpp/web/`, where the installed
`x3d` finds it ([Install](build-and-install.md#install-the-c-library-and-the-tools)).
To install a site staged elsewhere, configure with `-DX3D_CPP_WEB_SITE=<folder>`.

## 2. Start it

```sh
build/x3d view scene.x3d --open
```

```text
x3d view: http://127.0.0.1:8040/  (scene.x3d; site /home/you/x3d-cpp/build-web/site; Ctrl-C stops)
```

`--open` opens the page in the default browser; without it, open the printed
url. Pass `--port 0` when 8040 is taken. The page draws with WebGPU or WebGL2; in a
browser without both, the page shows why in place of the world. Click, drag and
use the keyboard as in any X3D browser; **?** lists the controls. TouchSensors
and Scripts run, and an Anchor to another X3D world opens it with a button back
to your scene.

## 3. Save from your editor

Each save prints a line and reloads the page:

```text
changed: scene.x3d (reload 2)
```

Textures, Inlines and Script files under the scene's folder count too. Keep the
scene in a folder of its own: `x3d view` watches up to 5,000 files under it, and
says so when there are more. A save
that breaks something turns the status chip red and opens the report:

```text
error [syntax] Script 'Shade': SyntaxError: Unexpected token ';'
```

A save that does not parse leaves the last version that did on screen, and says
so. A texture, Inline or Script file that does not load is a warning:

```text
warning [texture] textures/brick.png did not load: HTTP 404
```

The report also lists what Scripts print with `Browser.print` and the errors
they raise while running:

```text
error [script] Shade: touched error: ReferenceError: nosuch is not defined
```

The world still loads, so the rest of the scene stays visible while you fix
it. **Report** shows or hides the list; once closed it opens by itself only for
a new problem. A reload keeps your view: the bound
viewpoint and wherever you have zoomed, panned or flown to.

## 4. Edit in the page

Start it with `--edit` to edit an `.x3d`, `.x3dv` or `.json` scene in the page:

```sh
build/x3d view scene.x3d --edit --open
```

**Edit** opens the editor beside the view:

- **Scene** lists the root nodes and, under each node, the fields that hold
  nodes. Click a node to select it.
- The inspector shows the selected node's DEF name and fields. Type a value
  and press Enter: `0 1 0` for an SFVec3f, `"a" "b"` for an MFString. A value
  that does not parse turns red and nothing is saved.
- **Add child** puts a new node of the typed type under the selected node, in
  its usual field (`geometry` for a Box) or in the field you pick. **Add root
  node** adds one to the scene. **Delete** (or the Delete key) removes the
  selected node.
- **Routes** lists the ROUTEs. Add one as `Clock.fraction_changed` to
  `Spin.set_fraction`; both nodes need DEF names.
- **Undo** (Ctrl+Z) goes back one edit, up to 50.

Each edit saves the file and the world reloads, as if you had saved it from an
editor. Saving rewrites the file the way `x3d convert` writes it, so comments
are dropped and default values left out; keep the scene under version control
or work on a copy.

## What it reads

The server answers only on 127.0.0.1, and only for files under the scene's
folder and the viewer's folder. With `--edit` it writes the scene file and
nothing else, and only for saves from its own page. Scripts run in sandboxed Workers with no
network. The [CLI reference](../reference/subsystems/cli-suite.md#live-view)
lists the routes, headers and limits. What the viewer draws, and how to put it in
your own page, is in [Browser viewer](../reference/examples/web.md).
