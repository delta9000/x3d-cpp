#!/usr/bin/env python3
"""Try the packages of package_tools.py as a machine without a compiler has them.

    test_tool_packages.py PACKAGES

Unpacks the tools into a new folder and runs them: a world is checked, simulated
with physics and shown by `x3d view`. Then it installs the wheels into a new
virtual environment without the network, runs the Python host of
tests/install_hosts and has the MCP adapter serve a world through x3drc-serve.
Needs Python 3.10 with venv; x3drc's wheel may be absent.
"""

import json
import os
import re
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
import venv
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PHYSICS = ROOT / "tools/x3d-cli/fixtures/sim-physics.x3d"
EXE = ".exe" if os.name == "nt" else ""


def run(*command, **options):
    options.setdefault("timeout", 120)
    done = subprocess.run([str(part) for part in command], capture_output=True, text=True, encoding="utf-8", **options)
    if done.returncode:
        sys.exit(f"{command} failed with {done.returncode}:\n{done.stdout}{done.stderr}")
    return done.stdout


def unpack(packages, folder):
    archive = next(path for path in packages.iterdir() if path.name.startswith("x3d-tools-"))
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as packed:
            packed.extractall(folder)
    else:
        with tarfile.open(archive) as packed:
            packed.extractall(folder)
    (tools,) = folder.iterdir()
    assert archive.name.startswith(tools.name + "."), f"{archive.name} holds {tools.name}"
    return tools


def try_tools(tools, env):
    x3d = tools / f"bin/x3d{EXE}"
    print(run(x3d, "--version", env=env).strip())
    run(x3d, "validate", PHYSICS, env=env)
    # Without a physics engine nothing moves the body.
    trace = run(x3d, "sim", PHYSICS, "--ticks", "10", env=env)
    assert "Faller" in trace, trace
    # The page and the data beside the program, not those of a checkout.
    view = subprocess.Popen([str(x3d), "view", str(PHYSICS), "--port", "0"], stdout=subprocess.PIPE, text=True, env=env)
    try:
        url, site = next(m.groups() for line in view.stdout if (m := re.search(r"(http://\S+)\s.*site ([^;]+);", line)))
        assert os.path.samefile(site, tools / "share/x3d_cpp/web"), site
        assert b"x3d-view.js" in urllib.request.urlopen(url, timeout=10).read()
    finally:
        view.kill()


def try_wheels(packages, tools, folder, env):
    venv.create(folder, with_pip=True)
    programs = folder / ("Scripts" if os.name == "nt" else "bin")
    python = programs / f"python{EXE}"
    names = ["x3d-c"] + (["x3drc"] if list(packages.glob("x3drc-*.whl")) else [])
    run(python, "-m", "pip", "install", "--quiet", "--no-index", "--find-links", packages, *names, env=env)
    hosts = ROOT / "tests/install_hosts"
    printed = run(python, hosts / "host.py", hosts, env=env)
    assert printed.split("\n", 1)[1] == (hosts / "expected.txt").read_text("utf-8"), printed
    if "x3drc" in names:
        requests = [
            {"method": "initialize", "params": {
                "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}},
            {"method": "tools/call", "params": {"name": "x3d_query", "arguments": {}}},
        ]
        lines = "".join(json.dumps({"jsonrpc": "2.0", "id": i, **r}) + "\n" for i, r in enumerate(requests))
        path = os.pathsep.join([str(tools / "bin"), env.get("PATH", "")])
        answers = run(programs / f"x3drc-mcp{EXE}", "--serve", PHYSICS, "--role", "editor", input=lines,
                      env={**env, "PATH": path})
        result = json.loads(answers.splitlines()[1])["result"]
        assert not result.get("isError") and "RigidBody" in json.dumps(result), result
    return names


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    packages = Path(sys.argv[1]).resolve()
    env = {k: v for k, v in os.environ.items() if not k.startswith(("X3D", "PYTHONPATH"))}
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        folder = Path(folder).resolve()
        (folder / "a folder").mkdir()
        tools = unpack(packages, folder / "a folder")
        try_tools(tools, env)
        names = try_wheels(packages, tools, folder / "venv", env)
    print(f"packages: the tools, `x3d view` and {', '.join(names)} work without the build")


if __name__ == "__main__":
    main()
