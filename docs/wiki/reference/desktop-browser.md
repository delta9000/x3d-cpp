---
title: Desktop browser
summary: Build and use x3d-browser, a Linux window for worlds from files and the web, and what its worlds may reach.
tags: [reference, rendering, rust, navigation]
updated: 2026-12-24
related:
  - examples/wgpu-host.md
  - examples/web.md
  - subsystems/rust-crate.md
  - subsystems/system-navigation.md
---

# Desktop browser

`apps/browser` is an X3D browser for the Linux desktop. The runtime behind the
[`x3d` crate](subsystems/rust-crate.md) runs the world, the
[native wgpu host](examples/wgpu-host.md#drawing-a-window) draws it with four
samples per pixel, and [egui](https://github.com/emilk/egui) draws the window.

```sh
mise run browser examples/web/web/worlds/village.x3d
```

The build needs the tools of the [wgpu host](examples/wgpu-host.md#build-and-render),
curl, `patch` and the ALSA headers (`libasound2-dev` on Debian, `alsa-lib-devel` on
Fedora). Running it needs a Vulkan driver that blends into RGBA32Float. The
program ends up in `build-browser/cargo/release/x3d-browser` and takes an
address or a file.

## Install

Nightly and manual runs of the [CI workflow](https://github.com/delta9000/x3d-cpp/actions/workflows/ci.yml)
on `main` keep the packages as the artifact `x3d-browser-linux-x86_64`, which GitHub gives to
signed-in users. `mise run browser-package` builds the same two files in
`build-browser/package/`, and needs `dpkg-dev` for it. They run on x86_64 with glibc 2.39
or later: Ubuntu 24.04, Debian 13, Fedora 40.

| Package | Install |
|---|---|
| `x3d-browser_0.1.0_amd64.deb` | `sudo apt install ./x3d-browser_0.1.0_amd64.deb` |
| `x3d-browser-0.1.0-linux-x86_64.tar.gz` | Unpack it anywhere and run `bin/x3d-browser` |

The archive holds one relocatable directory. To have its menu entry and file types too,
unpack it into `~/.local`, with `~/.local/bin` on the `PATH`:

```sh
tar -xzf x3d-browser-0.1.0-linux-x86_64.tar.gz --strip-components=1 --no-overwrite-dir -C ~/.local
update-mime-database ~/.local/share/mime
update-desktop-database ~/.local/share/applications
```

It uses the system's Vulkan loader and driver, ALSA, `libxkbcommon`, `libxkbcommon-x11`, and the
Wayland client or X11 libraries (`libX11`, `libX11-xcb`, `libxcb`, `libXcursor`, `libXi`). The `.deb` declares them.

The desktop opens `.x3d`, `.x3dv`, `.x3dj` and `.wrl` files and their compressed forms with the
browser. `.json`, `.gltf`, `.glb`, `.ply` and `.spz` files keep the programs they had.
`share/doc/x3d-browser/third-party.txt` has the licences of what is linked in.

## Window

| Control | Effect |
|---|---|
| Address field, Ctrl+L | Opens an `http`, `https` or `file` address, a file, or a site's name |
| Open…, Ctrl+O, dropping a file | Opens a file in any [encoding](capabilities.md), glTF, or a splat capture |
| Back, Forward, Reload | Alt+Left, Alt+Right, Ctrl+R or F5 |
| F11 | Full screen |
| Viewpoints, navigation types | Lists of what the world offers |
| Pause | Stops the world's time and sound |
| Messages | What the world printed, and what is wrong in its files |
| Window title | The world's title, or the description a Script sets |

In the world the primary button drags and clicks, the other buttons pan, and
the wheel zooms. A double click shows the whole world. The arrow keys and
W, A, S and D move. Home, End, Page Up and Page Down go to the first, last, previous
and next viewpoint (ISO/IEC 19775-1 §G.2).

An Anchor that names a world opens it in the window. One that names a web page
opens the system's web browser. A Script that asks for a web page gets it only
after the user agrees. A hidden window's world keeps running.

A MovieTexture plays with its sound, and seeks, loops and changes speed as the world
says. A movie appears when its whole file has arrived, and a world's movies
together hold at most 1 GiB.

## What a world may reach

| World from | Files | Web |
|---|---|---|
| A file | Its own directory and below | Every `http` and `https` address |
| A public server | None | Public addresses only |
| A server on this machine or the local network | None | Every `http` and `https` address |

A document or resource is at most 256 MiB. The runtime's
[parse limits](subsystems/parse-readers.md) and Script limits apply, and all Scripts together
get 100 ms of a frame. Shader programs run on
the GPU without a time limit, so a hostile one can stall the display until the
driver resets it.

## Not covered

- Movies other than MPEG-1 with MP2 sound (`.mpg`, `.m1v`).
- A microphone, DIS, gamepads and 3D Tiles.
- Text beyond ASCII, which draws as question marks: the renderer has one built-in font.
- Frames, and the `parameter` field of an Anchor.
- Bookmarks, tabs, downloads and a cache between runs.
- Windows and macOS, packages for other processors, and releases.

## Structure

| Source | Responsibility |
|---|---|
| `src/app.rs`, `src/input.rs` | The window, and its pointer and keys for the world |
| `src/engine.rs` | The thread that owns the session, the GPU resources and the sound. Movies decode on [threads of the renderer](examples/wgpu-host.md#movies). Two pictures take turns, so a slow world does not hold up the window |
| `src/world.rs`, `src/location.rs` | Opening an address, and which links may be followed |
| `src/fetch.rs` | Files and web addresses, on six threads for each world. An `autoRefresh` fetches again and shows the old image meanwhile |
| `src/sound.rs` | A tenth of a second of sound, rendered ahead |
| `package/` | The `.deb` and `.tar.gz`, their desktop entry, icon and file types, and a test that opens a world from each |
| `egui/` | A patch that moves egui 0.38 from wgpu 30 to the renderer's 31, and the script that applies it |

`mise run browser-check` runs the format check, clippy and the tests. The
tests drive the whole window on Mesa's lavapipe without a display.
`mise run browser-package-check` unpacks the packages into a scratch directory and opens a
world from each under Xvfb.
