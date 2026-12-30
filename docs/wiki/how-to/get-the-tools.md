---
title: Get the tools without compiling
summary: Download a development build of x3d and x3drc-serve, install the Python packages with pip, and connect an MCP agent.
tags: [how-to, install, download, cli, python, mcp, agent, getting-started]
updated: 2026-12-29
related:
  - ../tutorials/cli-tour.md
  - use-x3d-cpp-from-python.md
  - x3drc-mcp-agent.md
  - build-and-install.md
---

# Get the tools without compiling

The [download page](https://delta9000.github.io/x3d-cpp/download/#tools) has the `x3d` and
`x3drc-serve` tools and the Python packages, built from the newest source each night. They are
development builds, not releases: they can break from one day to the next, and no certificate
signs them. The C library's header and the C++ SDK are not among them; [build
those](build-and-install.md).

| System | Archive of the tools |
|---|---|
| Linux x86_64, glibc 2.35 or later (Ubuntu 22.04, Debian 12) | `x3d-tools-linux-x86_64.tar.gz` |
| Linux arm64, glibc 2.35 or later | `x3d-tools-linux-arm64.tar.gz` |
| macOS 13.3 or later on Apple silicon | `x3d-tools-macos-arm64.tar.gz` |
| Windows 10 or later, x86_64 | `x3d-tools-windows-x86_64.zip` |

## Install the tools

On Linux and macOS, with your system's archive in the first line:

```sh
name=x3d-tools-linux-x86_64
curl -fLO "https://delta9000.github.io/x3d-cpp/download/$name.tar.gz"
tar -xzf "$name.tar.gz"
export PATH="$PWD/$name/bin:$PATH"
x3d --version
```

On Windows, in PowerShell:

```powershell
curl.exe -fLO https://delta9000.github.io/x3d-cpp/download/x3d-tools-windows-x86_64.zip
Expand-Archive x3d-tools-windows-x86_64.zip .
$env:PATH = "$PWD\x3d-tools-windows-x86_64\bin;$env:PATH"
x3d --version
```

The folder can be moved as a whole; the tools find `share/` beside `bin/`. It has the page that
[`x3d view`](view-a-scene-live.md) serves, which Windows does not support, the Java Script host
and the X3DRC console. The tools include the Jolt physics engine. `BUILD.txt` names the commit.

[`SHA256SUMS`](https://delta9000.github.io/x3d-cpp/download/SHA256SUMS) lists every file's
checksum. To check an archive on Linux:

```sh
curl -fLO https://delta9000.github.io/x3d-cpp/download/SHA256SUMS
sha256sum --check --ignore-missing SHA256SUMS
```

## Install the Python packages

`x3d-c` runs worlds inside a Python program and contains the C library. `x3drc` controls a world
that another program runs. Both need Python 3.10 or later and nothing else:

```sh
python3 -m venv .venv && . .venv/bin/activate
pip install --no-index --find-links https://delta9000.github.io/x3d-cpp/download/ x3d-c x3drc
python -c "import x3d_c; print(x3d_c.Library().build_info)"
```

In PowerShell, call the environment's programs directly:

```powershell
py -m venv .venv
.venv\Scripts\python -m pip install --no-index --find-links https://delta9000.github.io/x3d-cpp/download/ x3d-c x3drc
.venv\Scripts\python -c "import x3d_c; print(x3d_c.Library().build_info)"
```

Keep `--no-index`. The packages are not on PyPI, and without it pip would install an unrelated
package that takes one of these names there. Add `--upgrade` for a newer build.

## Give an agent a world

With both installed, `x3drc-mcp` finds `x3drc-serve` on `PATH`:

```sh
x3drc-mcp --serve scene.x3d --role editor
```

[Connect an MCP agent](x3drc-mcp-agent.md) has the client configuration and the roles.

## If it does not work

| You see | Do |
|---|---|
| ``version `GLIBC_2.35' not found`` | The system is older than the packages support: [build from source](build-and-install.md) |
| `No matching distribution found for x3d-c` | There is no package for this system or for Python before 3.10. Build the library and [install the binding](use-x3d-cpp-from-python.md#build-the-library-yourself) |
| macOS says the program cannot be checked | A web browser marks its downloads. Fetch the archive with `curl`, or run `xattr -dr com.apple.quarantine` on the folder |
| A command does something else than these pages say | The pages describe the newest source; get the newest build |

## Next steps

- [Tour the x3d command line](../tutorials/cli-tour.md)
- [Write a scene with an agent](write-a-scene-with-an-agent.md)
- [Use x3d-cpp from Python](use-x3d-cpp-from-python.md)
