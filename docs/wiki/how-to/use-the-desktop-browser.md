---
title: Install and start the desktop browser
summary: Get X3D Browser for Linux, macOS or Windows, start it past the system's warnings, open a first world, and update or remove it.
tags: [how-to, desktop-browser, install, download]
updated: 2026-12-24
related:
  - ../reference/desktop-browser.md
  - build-the-desktop-browser.md
  - report-a-bug.md
---

# Install and start the desktop browser

X3D Browser opens X3D, VRML and glTF worlds from your disk and the web in a window of its own.
It is a preview without a release. The packages come from the project's nightly builds.
To try worlds without installing anything, use the
[demo worlds](https://delta9000.github.io/x3d-cpp/viewer/) in a web browser with WebGPU.

## 1. Check your computer

| System | Runs on | Graphics |
|---|---|---|
| Linux | x86_64 with glibc 2.39 or later, such as Ubuntu 24.04, Debian 13 or Fedora 40 | A Vulkan driver. Mesa's come with most desktops |
| macOS | 13.3 or later on Apple silicon | Every such Mac |
| Windows | 64-bit Windows 10 1809 or later | Direct3D 12 |

For an Intel Mac, a Linux computer with an arm64 processor or an older Linux,
[build it yourself](build-the-desktop-browser.md).

## 2. Download the package

You need a [GitHub](https://github.com/login) account, since GitHub gives the files of a build
only to users who are signed in.

1. Open the [scheduled builds of `main`](https://github.com/delta9000/x3d-cpp/actions/workflows/ci.yml?query=branch%3Amain+event%3Aschedule).
2. Open the newest one. A red cross is no obstacle: it can be for a part that has nothing to do with the browser.
3. Scroll down to **Artifacts** and click the name for your system. If it is not there, go back
   and take the next older build. Not every build makes every package.

| System | Artifact |
|---|---|
| Linux | `x3d-browser-linux-x86_64` |
| macOS | `x3d-browser-macos-arm64` |
| Windows | `x3d-browser-windows-x86_64` |

The download is a `.zip` with the package in it. Unpack it first.

## 3. Install and start it

### Debian and Ubuntu

In the folder with the unpacked files:

```sh
sudo apt install ./x3d-browser_0.1.0_amd64.deb
```

Start **X3D Browser** from the applications menu, or `x3d-browser` in a terminal.

### Fedora and other Linux systems

The archive runs from any folder:

```sh
tar -xzf x3d-browser-0.1.0-linux-x86_64.tar.gz
x3d-browser-0.1.0-linux-x86_64/bin/x3d-browser
```

To have it in the applications menu and open worlds from the file manager, unpack it into `~/.local`
instead, with `~/.local/bin` on the `PATH`:

```sh
tar -xzf x3d-browser-0.1.0-linux-x86_64.tar.gz --strip-components=1 --no-overwrite-dir -C ~/.local
update-mime-database ~/.local/share/mime
update-desktop-database ~/.local/share/applications
```

### macOS

1. Open `x3d-browser-0.1.0-macos-arm64.dmg` and drag **X3D Browser** onto **Applications**.
2. Open it from Applications. macOS says that it could not verify the app, since no certificate
   signs it. Click **Done**, not Move to Trash.
3. Open **System Settings**, **Privacy & Security**, scroll down to the line about X3D Browser and click
   **Open Anyway**. Confirm with your password. macOS asks only once for each copy.

### Windows

1. Run `x3d-browser-0.1.0-windows-x86_64-setup.exe`. It needs no administrator.
2. Windows says that it protected your PC, since no certificate signs the installer. Click
   **More info**, then **Run anyway**.
3. Leave **Start X3D Browser** ticked on the last page. Later it is in the Start menu.

To run it without installing, unpack all of `x3d-browser-0.1.0-windows-x86_64.zip` and start
`x3d-browser.exe` in the folder. It does not start from inside the `.zip`, because it needs
`x3d_c.dll` beside it.

## 4. Open a world

Paste this address into the field at the top and press Enter:

```text
https://delta9000.github.io/x3d-cpp/viewer/worlds/garden.x3d
```

You should see a garden with a red gate and a pond.

- Drag to look around, turn the wheel to go nearer, and move with the arrow keys or W, A, S and D.
- **Viewpoints**, at the bottom, has the places the author chose. **View all** brings you back when
  you are lost.
- F1 lists every key.

Your own worlds open with **Open…**, by dropping a file on the window, with a double click in the file
manager, or with an address in the field at the top. The [reference](../reference/desktop-browser.md) describes
every control, what a world may reach, and the files the browser keeps.

## When it does not start

| What you see | What to do |
|---|---|
| Linux: an error about the graphics device or an adapter | Install a Vulkan driver: `sudo apt install mesa-vulkan-drivers`, or on Fedora `sudo dnf install mesa-vulkan-drivers`. An NVIDIA card needs NVIDIA's own driver. Start `x3d-browser` in a terminal to read the message |
| Linux: `version 'GLIBC_2.39' not found` | The system is older than the packages. [Build the browser](build-the-desktop-browser.md) on it |
| Linux: `libxkbcommon-x11.so` or another library is missing | Only the `.deb` installs [what it needs](../reference/desktop-browser.md#packages) |
| Windows: the first picture takes half a minute | There is no graphics card that it can use, so the processor draws |
| Windows: `x3d_c.dll` was not found | Unpack the whole `.zip`, or use the installer |

If none of this helps, [report it](https://github.com/delta9000/x3d-cpp/issues). In the menu ☰, **About** has
the version and the graphics driver, with a button to copy them.

## Update or remove it

There is no automatic update. **About** in the menu ☰ has the date of your build. To update, install a newer package in
the same way. Bookmarks and settings stay.

| System | Remove |
|---|---|
| Debian and Ubuntu | `sudo apt remove x3d-browser` |
| Archive in a folder of its own | Delete the folder |
| Archive in `~/.local` | The commands below |
| macOS | Move X3D Browser from Applications to the Trash |
| Windows | **Settings**, **Apps**, X3D Browser, **Uninstall** |

```sh
tar -tzf x3d-browser-0.1.0-linux-x86_64.tar.gz | grep -v '/$' | cut -d/ -f2- | (cd ~/.local && xargs -d '\n' rm)
update-mime-database ~/.local/share/mime
update-desktop-database ~/.local/share/applications
```

Bookmarks, settings and recent worlds are in [files of their own](../reference/desktop-browser.md#what-it-keeps),
which stay until you delete them.
