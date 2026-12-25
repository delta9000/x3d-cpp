#!/usr/bin/env python3
"""Opens a world from each package of macos.sh or windows.sh.

It runs the program from a moved copy, and through the file type as a double
click does. For that it installs and removes the program, so it is for a machine
without one, as in CI.
"""

import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PACKAGES = HERE.parents[2] / "build-browser/package"
WORLD = HERE.parent / "tests/worlds/room.x3d"
WINDOWS = sys.platform == "win32"
if WINDOWS:
    KEPT = [Path(os.environ[name]) / "x3d-browser" for name in ("APPDATA", "LOCALAPPDATA")]
else:
    KEPT = [Path.home() / "Library/Application Support/x3d-browser"]


def run(*command, **options):
    return subprocess.run([str(part) for part in command], check=True, **options)


def screen(folder):
    """The screen as a BMP file."""
    picture = folder / "screen.bmp"
    if WINDOWS:
        script = (
            "Add-Type -AssemblyName System.Windows.Forms, System.Drawing;"
            "$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds;"
            "$p = New-Object System.Drawing.Bitmap $b.Width, $b.Height;"
            "[System.Drawing.Graphics]::FromImage($p).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size);"
            f"$p.Save('{picture}', [System.Drawing.Imaging.ImageFormat]::Bmp)"
        )
        run("powershell", "-NoProfile", "-Command", script)
    else:
        run("screencapture", "-x", "-t", "bmp", picture)
    return picture.read_bytes()


def red(bmp):
    """How many pixels are as red as the box of the test room."""
    start, width, height, bits = (struct.unpack_from(f, bmp, at)[0] for f, at in (("<I", 10), ("<i", 18), ("<i", 22), ("<H", 28)))
    step, row = bits // 8, (width * bits + 31) // 32 * 4
    count = 0
    for y in range(0, abs(height), 4):
        line = bmp[start + y * row : start + y * row + width * step]
        for blue, green, r in zip(line[0 :: 4 * step], line[1 :: 4 * step], line[2 :: 4 * step]):
            count += r > 200 and green < 90 and blue < 90
    return count * 16


def running():
    if WINDOWS:
        listed = run("tasklist", "/FI", "IMAGENAME eq x3d-browser.exe", stdout=subprocess.PIPE, text=True).stdout
        return "x3d-browser.exe" in listed
    return subprocess.run(["pgrep", "-x", "x3d-browser"], stdout=subprocess.DEVNULL).returncode == 0


def stop():
    if WINDOWS:
        run("taskkill", "/F", "/IM", "x3d-browser.exe", stdout=subprocess.DEVNULL)
    else:
        run("pkill", "-x", "x3d-browser")
    while running():
        time.sleep(0.2)


def recent():
    for folder in KEPT:
        if (folder / "recent.json").exists():
            return [place["title"] for place in json.loads((folder / "recent.json").read_text(encoding="utf-8"))]
    return []


def shows_world(what, work, start):
    for folder in KEPT:
        shutil.rmtree(folder, ignore_errors=True)
    start()
    pixels = 0
    for _ in range(90):
        time.sleep(1)
        if recent() and (pixels := red(screen(work))) > 5000:
            break
    if out := os.environ.get("X3D_BROWSER_SCREENS"):
        Path(out).mkdir(parents=True, exist_ok=True)
        shutil.copy(work / "screen.bmp", Path(out) / f"{what}.bmp") if (work / "screen.bmp").exists() else None
    if not running():
        sys.exit(f"{what}: the browser is not running")
    if recent() != ["Test room"]:
        sys.exit(f"{what}: opened {recent()}")
    if pixels <= 5000:
        sys.exit(f"{what}: no world on the screen")
    stop()
    print(f"{what}: the world is on the screen", flush=True)


def has_examples(folder):
    if not (folder / "worlds/tour.json").is_file():
        sys.exit(f"{folder}: no example worlds")


def macos(work):
    image = next(PACKAGES.glob("*.dmg"))
    run("hdiutil", "attach", "-quiet", "-nobrowse", "-readonly", "-mountpoint", work / "image", image)
    app = work / "moved here" / "X3D Browser.app"
    run("ditto", work / "image/X3D Browser.app", app)
    run("hdiutil", "detach", "-quiet", work / "image")
    run("codesign", "--verify", "--deep", "--strict", app)
    has_examples(app / "Contents/Resources")
    shows_world("program", work, lambda: subprocess.Popen([app / "Contents/MacOS/x3d-browser", WORLD], cwd="/"))
    # Finder prefers another program's type to that of one outside /Applications.
    installed = Path("/Applications/X3D Browser.app")
    if installed.exists():
        sys.exit(f"{installed} is there already")
    register = "/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister"
    run("ditto", app, installed)
    try:
        run(register, "-f", installed)
        shows_world("double click", work, lambda: run("open", WORLD))
    finally:
        run(register, "-u", installed)
        shutil.rmtree(installed)


def windows(work):
    import winreg

    archive = next(PACKAGES.glob("*.zip"))
    shutil.unpack_archive(archive, work / "moved here")
    program = next((work / "moved here").glob("*/x3d-browser.exe"))
    has_examples(program.parent)
    bare = {**os.environ, "PATH": os.path.join(os.environ["SystemRoot"], "System32")}
    shows_world("program", work, lambda: subprocess.Popen([program, WORLD], cwd="C:\\", env=bare))

    def kept(extension):
        try:
            return winreg.QueryValue(winreg.HKEY_CURRENT_USER, rf"Software\Classes\.{extension}")
        except FileNotFoundError:
            return None

    winreg.SetValue(winreg.HKEY_CURRENT_USER, r"Software\Classes\.wrz", winreg.REG_SZ, "other.program")
    app = work / "installed here"
    run(next(PACKAGES.glob("*-setup.exe")), "/VERYSILENT", "/SUPPRESSMSGBOXES", "/CURRENTUSER", f"/DIR={app}")
    if (kept("x3d"), kept("wrz")) != ("x3d-browser.world", "other.program"):
        sys.exit(f"the installer set {kept('x3d')} and {kept('wrz')}")
    has_examples(app)
    shows_world("double click", work, lambda: os.startfile(WORLD))
    run(app / "unins000.exe", "/VERYSILENT", "/SUPPRESSMSGBOXES")
    for _ in range(50):  # The uninstaller goes on in a copy of itself.
        if not (app / "x3d-browser.exe").exists() and kept("x3d") is None:
            break
        time.sleep(0.2)
    else:
        sys.exit("the uninstaller left something")
    if kept("wrz") != "other.program":
        sys.exit("the uninstaller took the type of another program")
    winreg.DeleteKey(winreg.HKEY_CURRENT_USER, r"Software\Classes\.wrz")


with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
    (windows if WINDOWS else macos)(Path(folder).resolve())
