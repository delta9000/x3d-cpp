---
title: Install and start the desktop browser
summary: Get X3D Browser for Linux, macOS or Windows, start it past the system's warnings, open a first world, and update or remove it.
tags: [how-to, desktop-browser, install, download, getting-started, troubleshooting]
updated: 2026-12-25
related:
  - ../reference/desktop-browser.md
  - build-the-desktop-browser.md
  - allow-what-a-world-asks.md
  - control-a-world-from-another-program.md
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

Take the file for your system from the
[download page](https://delta9000.github.io/x3d-cpp/download/). It has the newest nightly build of each,
with its date and its SHA-256 checksum. To check that the file arrived whole, compare that with what this prints:

| System | Command in the folder with the file |
|---|---|
| Linux | `sha256sum x3d-browser*` |
| macOS | `shasum -a 256 x3d-browser*` |
| Windows, in PowerShell | `Get-FileHash x3d-browser*` |

## 3. Install and start it

### Debian and Ubuntu

In the folder with the download:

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
mkdir -p ~/.local
tar -xzf x3d-browser-0.1.0-linux-x86_64.tar.gz --strip-components=1 --no-overwrite-dir -C ~/.local
update-mime-database ~/.local/share/mime
update-desktop-database ~/.local/share/applications
```

### macOS

1. Open `x3d-browser-0.1.0-macos-arm64.dmg` and drag **X3D Browser** onto **Applications**.
2. Open it from Applications. macOS says that it could not verify the app, since no certificate
   signs it. Close the message with **Done** or **Cancel**, not with **Move to Trash**.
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

The browser starts with pictures of its [example worlds](../reference/desktop-browser.md#example-worlds).
Click **Controls**, for instance. You should see a desk with a red lamp. The row above it says what
to try, the arrows there lead to the other worlds, and **All examples** goes back to the pictures.

- Drag to look around, turn the wheel to go nearer, and move with the arrow keys or W, A, S and D.
- **Viewpoints**, at the bottom, has the places the author chose. **View all** brings you back when
  you are lost.
- F1 lists every key.

To open a world from the web, paste its address into the field at the top and press Enter:

```text
https://delta9000.github.io/x3d-cpp/viewer/worlds/garden.x3d
```

Your own worlds open with **Open…**, by dropping a file on the window, with a double click in the file
manager, or with their path in the field at the top.

## 5. Go on from here

| To | See |
|---|---|
| Answer the question above a world, or find out why parts of it are missing | [Allow or refuse what a world asks](allow-what-a-world-asks.md) |
| Save a picture, or a copy with its files | **Save a picture** and **Save a copy…** in the menu ☰. The [reference](../reference/desktop-browser.md#saving-a-copy) says what a copy has |
| Look into a world that you write | **Scene** and **Source** in the menu ☰, and **Show** in the **View** menu. A file you save again [loads again by itself](../reference/desktop-browser.md#window) |
| Change a world from Python or through an AI agent | [Control a world from another program](control-a-world-from-another-program.md) |
| Look up a control, a limit or a file the browser keeps | [Desktop browser reference](../reference/desktop-browser.md) |

## When it does not start

| What you see | What to do |
|---|---|
| Linux: "X3D Browser needs a Vulkan driver", or nothing | Install a Vulkan driver: `sudo apt install mesa-vulkan-drivers`, or on Fedora `sudo dnf install mesa-vulkan-drivers`. An NVIDIA card needs NVIDIA's own driver. Start `x3d-browser` in a terminal to read the message |
| Linux: `version 'GLIBC_2.39' not found` | The system is older than the packages. [Build the browser](build-the-desktop-browser.md) on it |
| Linux: `libxkbcommon-x11.so` or another library is missing | Only the `.deb` installs [what it needs](../reference/desktop-browser.md#packages) |
| Windows: the first picture takes half a minute | There is no graphics card that it can use, so the processor draws |
| Windows: `x3d_c.dll` was not found | Unpack the whole `.zip`, or use the installer |

If none of this helps, [report it](https://github.com/delta9000/x3d-cpp/issues). In the menu ☰, **About** has
the version and the graphics driver, with one button to copy them for the report and one that opens the issues page.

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
