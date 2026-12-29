#!/usr/bin/env python3
"""Package an `install` preset build: the command-line tools and the Python wheels.

    package_tools.py BUILD_DIR OUT_DIR

Writes `x3d-tools-<system>-<machine>.tar.gz` (`.zip` on Windows) with the x3d and
x3drc-serve tools and their data, and the `x3d_c` wheel with the C library inside.
On Linux x86_64 it also writes the `x3drc` wheel, which every system can use. The
programs may need nothing that the system lacks; on Linux the check also sets the
oldest glibc. Run it in a virtual environment that has scripts/wheel-requirements.txt.
test_tool_packages.py tries the result.
"""

import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MACHINE = {"amd64": "x86_64", "aarch64": "arm64"}.get(platform.machine().lower(), platform.machine().lower())
SYSTEM = {"linux": "linux", "darwin": "macos", "win32": "windows"}[sys.platform]
MACOS = "13.3"  # The oldest macOS that x3d_c supports.
# A newer glibc than this leaves out systems that the documentation names.
GLIBC = (2, 35)
LIBRARY = {"linux": "libx3d_c.so", "macos": "libx3d_c.dylib", "windows": "x3d_c.dll"}[SYSTEM]
SYSTEM_LIBRARIES = {
    "linux": r"lib(c|m|dl|rt|pthread)\.so\.\d+|ld-linux[-\w]*\.so\.\d+",
    "macos": r"/usr/lib/.*|/System/Library/.*",
    # The C and C++ runtimes are linked in: Windows does not come with them.
    "windows": r"(?i)(?!vcruntime|msvcp|ucrtbase|api-ms-win-crt)[\w.-]+\.dll",
}[SYSTEM]


def run(*command, **options):
    return subprocess.run([str(part) for part in command], check=True, text=True, **options).stdout


def output(*command):
    return run(*command, stdout=subprocess.PIPE)


def foreign(names):
    """The libraries among these that a fresh system does not have."""
    return [name for name in names if not re.fullmatch(SYSTEM_LIBRARIES, name)]


def glibc(symbols):
    """The newest glibc that `readelf --version-info` output asks for."""
    return max((tuple(map(int, v.split("."))) for v in re.findall(r"\bGLIBC_(\d+\.\d+)", symbols)), default=(0, 0))


def check(binary):
    """Stops when a program or library needs more than the system has; returns its glibc on Linux."""
    needed, version = [], (0, 0)
    if SYSTEM == "linux":
        needed = re.findall(r"Shared library: \[(.*)\]", output("readelf", "-d", binary))
        version = glibc(output("readelf", "--version-info", binary))
        if version > GLIBC:
            sys.exit(f"{binary} needs glibc {version[0]}.{version[1]}, newer than {GLIBC[0]}.{GLIBC[1]}")
    elif SYSTEM == "macos":
        own = output("otool", "-D", binary).splitlines()[1:]
        lines = output("otool", "-L", binary).splitlines()[1:]
        needed = [name for name in (line.split(" (compat")[0].strip() for line in lines) if name not in own]
    else:
        needed = re.findall(r"^    (\S+\.dll)$", output("dumpbin", "/nologo", "/dependents", binary), re.M | re.I)
    if not needed:
        sys.exit(f"{binary}: found no list of the libraries it needs")
    if missing := foreign(needed):
        sys.exit(f"{binary} needs {', '.join(missing)}, which a fresh system lacks")
    return version


def archive(folder, out):
    """The folder as one archive with a fixed name, so that its address stays the same."""
    if SYSTEM == "windows":
        path = out / f"{folder.name}.zip"
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as packed:
            for file in sorted(folder.rglob("*")):
                packed.write(file, file.relative_to(folder.parent))
    else:
        path = out / f"{folder.name}.tar.gz"

        def anonymous(member):
            member.uid = member.gid = 0
            member.uname = member.gname = ""
            return member

        with tarfile.open(path, "w:gz") as packed:
            packed.add(folder, folder.name, filter=anonymous)


def wheel(source, stamp, work, out, **environment):
    """Builds a wheel of a copy of the package whose version ends in the build's time."""
    copy = work / f"{source.parent.name}-wheel"
    shutil.copytree(source, copy, ignore=shutil.ignore_patterns("__pycache__", "build", "*.egg-info"))
    project = copy / "pyproject.toml"
    text, count = re.subn(r'^(version = "[\d.]+)"$', rf'\1.dev{stamp}"', project.read_text("utf-8"), flags=re.M)
    if count != 1:
        sys.exit(f"{source}/pyproject.toml has {count} versions")
    project.write_text(text, "utf-8")
    run(sys.executable, "-m", "pip", "wheel", "--quiet", "--no-deps", "--no-build-isolation", "--wheel-dir", out, copy,
        env={**os.environ, **environment})


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    build, out = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    git = ("git", "-C", ROOT, "log", "-1", "--date=format-local:%Y%m%d%H%M")
    utc = {**os.environ, "TZ": "UTC0"}
    stamp, commit = run(*git, "--format=%cd %H", stdout=subprocess.PIPE, env=utc).split()
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder).resolve()
        prefix = work / "prefix"
        run("cmake", "--install", build, "--prefix", prefix, stdout=subprocess.DEVNULL)
        exe = ".exe" if SYSTEM == "windows" else ""
        programs = [prefix / "bin" / f"{name}{exe}" for name in ("x3d", "x3drc-serve")]
        library = next(path for path in prefix.rglob(LIBRARY)).resolve()
        if SYSTEM != "windows":
            run("strip", *(["-x"] if SYSTEM == "macos" else []), library, *programs)
        newest = max(check(binary) for binary in (library, *programs))

        tools = work / f"x3d-tools-{SYSTEM}-{MACHINE}"
        (tools / "bin").mkdir(parents=True)
        for program in programs:
            shutil.copy2(program, tools / "bin")
        shutil.copytree(prefix / "share", tools / "share")
        data_files = ["x3drc-console.html", "x3drc-script-host.jar"]
        if SYSTEM == "windows":  # `x3d view` needs a POSIX system.
            shutil.rmtree(tools / "share/x3d_cpp/web", ignore_errors=True)
        else:
            data_files += ["web/x3d-view.html", "web/licences/third-party.txt"]
        for data in data_files:
            if not (tools / "share/x3d_cpp" / data).is_file():
                sys.exit(f"the install has no share/x3d_cpp/{data}")
        (tools / "BUILD.txt").write_text(
            f"Development build of x3d-cpp, not a release.\nCommit {commit}, {stamp} UTC.\n"
            "https://delta9000.github.io/x3d-cpp/how-to/get-the-tools/\n", "utf-8")
        archive(tools, out)

        tag = {
            "linux": f"manylinux_{newest[0]}_{newest[1]}_{'aarch64' if MACHINE == 'arm64' else MACHINE}",
            "macos": f"macosx_{MACOS.split('.')[0]}_0_{MACHINE}",
            "windows": "win_amd64",
        }[SYSTEM]
        wheel(ROOT / "adapters/c_api/python", stamp, work, out, X3D_C_BUNDLE=str(library), X3D_C_BUNDLE_TAG=tag,
              X3D_C_BUNDLE_LICENCES=str(prefix / "share/licenses/x3d_cpp"))
        if (SYSTEM, MACHINE) == ("linux", "x86_64"):
            wheel(ROOT / "adapters/x3drc/python", stamp, work, out)
    for file in sorted(out.iterdir()):
        print(f"{file.stat().st_size / 1e6:6.1f} MB  {file.name}")


if __name__ == "__main__":
    main()
