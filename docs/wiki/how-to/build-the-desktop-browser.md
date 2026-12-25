---
title: Build the desktop browser
summary: Install what the build of X3D Browser needs on Linux, macOS and Windows, run it from the source, and make its packages.
tags: [how-to, desktop-browser, build, rust]
updated: 2026-12-24
related:
  - use-the-desktop-browser.md
  - ../reference/desktop-browser.md
  - ../reference/subsystems/rust-crate.md
---

# Build the desktop browser

There are [packages to download](use-the-desktop-browser.md). Build it to change it, or for a system
without a package. The first build compiles the runtime and takes about half an hour on four cores.

## 1. Install the tools

Every system needs [mise](https://mise.jdx.dev/getting-started.html), which runs the build and fetches the
[Slang](https://github.com/shader-slang/slang) shader compiler, and the current stable Rust from
[rustup](https://rustup.rs/). The Rust that Linux distributions package is mostly too old. The rest depends on the system.

### Debian and Ubuntu

```sh
sudo apt install g++ cmake ninja-build git curl patch python3 nodejs pkg-config \
  libclang-dev libasound2-dev libudev-dev mesa-vulkan-drivers
```

### Fedora

```sh
sudo dnf install gcc-c++ cmake ninja-build git curl patch python3 nodejs pkgconf-pkg-config \
  clang-devel alsa-lib-devel systemd-devel mesa-vulkan-drivers
```

### macOS

```sh
xcode-select --install
brew install cmake ninja node
```

### Windows

Install Visual Studio 2022 with the C++ desktop workload, Git for Windows, CMake, Ninja, Python, Node.js
and LLVM. Do the next steps in Git Bash, started from the x64 Native Tools Command Prompt:

```bat
"%ProgramFiles%\Git\bin\bash.exe"
```

## 2. Build and start it

```sh
git clone https://github.com/delta9000/x3d-cpp
cd x3d-cpp
mise trust
mise run browser examples/web/web/worlds/village.x3d
```

A window opens on a village. The build first lists every tool it does not find. The program is
`build-browser/cargo/release/x3d-browser`, and it runs only on this computer, because it loads the runtime's library from
`build-browser/`.

## 3. Make the packages

```sh
mise run browser-package
```

The [packages](../reference/desktop-browser.md#packages) for the system it runs on end up in `build-browser/package/`. This also needs `dpkg-dev` on
Linux, where the packages are for x86_64 only, and [Inno Setup 6](https://jrsoftware.org/isinfo.php) on Windows.
The [reference](../reference/desktop-browser.md#structure) says how the browser and its packages are tested.
