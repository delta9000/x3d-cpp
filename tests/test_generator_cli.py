"""x3d-cpp-gen end to end: errors, the output directory and the smoke test."""

import shutil
from pathlib import Path

import pytest

from x3d_cpp_gen import cli
from x3d_cpp_gen.smoke_test import compile_and_run_test, find_compiler

SPEC = Path(__file__).parent / "fixtures" / "X3dUnifiedObjectModel-4.1-synthetic.xml"


def run(*args, out, spec=SPEC, test=False):
    return cli.main(["--spec", str(spec), "--out", str(out), "--clang-format", "",
                     *([] if test else ["--no-test"]), *args])


@pytest.mark.parametrize("content, message", [
    ("<X3dUnifiedObjectModel version='4.1'><a", "cannot read the UOM spec"),
    ("<html version='5'/>", "its root element is <html>"),
    ("<X3dUnifiedObjectModel/>", "Pass --spec-version explicitly"),
    ("<X3dUnifiedObjectModel version='4'/>", "'4' is not MAJOR.MINOR"),
])
def test_an_unusable_spec_is_named_with_its_cause(tmp_path, capsys, content, message):
    spec = tmp_path / "spec.xml"
    spec.write_text(content)
    assert run(out=tmp_path / "out", spec=spec) == 2
    err = capsys.readouterr().err
    assert err.startswith("ERROR: ") and message in err and str(spec) in err
    assert not (tmp_path / "out").exists()


@pytest.mark.parametrize("version", ["banana", "4", "4.1.0"])
def test_spec_version_must_be_major_minor(tmp_path, capsys, version):
    with pytest.raises(SystemExit) as stop:
        run("--spec-version", version, out=tmp_path)
    assert stop.value.code == 2
    assert f"{version!r} is not MAJOR.MINOR" in capsys.readouterr().err


def test_output_path_that_is_a_file(tmp_path, capsys):
    target = tmp_path / "file"
    target.touch()
    assert run(out=target) == 2
    assert "not a directory" in capsys.readouterr().err


def test_missing_compiler_is_reported_before_generating(tmp_path, capsys):
    assert run("--compiler", "no-such-compiler", out=tmp_path / "out", test=True) == 2
    assert "--no-test" in capsys.readouterr().err
    assert not (tmp_path / "out").exists()


def test_failures_while_generating_keep_the_old_output(tmp_path, capsys):
    out = tmp_path / "out"
    assert run(out=out) == 0
    before = {p: p.read_bytes() for p in out.rglob("*") if p.is_file()}

    assert run("--templates", str(tmp_path), out=out) == 1
    assert "template error" in capsys.readouterr().err
    failing = tmp_path / "clang-format"
    failing.write_text("#!/bin/sh\necho broken style >&2\nexit 1\n")
    failing.chmod(0o755)
    assert run("--clang-format", str(failing), out=out) == 1
    assert "broken style" in capsys.readouterr().err
    assert {p: p.read_bytes() for p in out.rglob("*") if p.is_file()} == before


def test_unchanged_files_are_not_rewritten_and_leftovers_are_named(tmp_path, capsys):
    out = tmp_path / "out"
    assert run(out=out) == 0
    nodes = out / "x3d" / "nodes"
    header, source = nodes / "QuantumWidget.hpp", nodes / "QuantumWidget.cpp"
    written = header.stat().st_mtime_ns
    source.write_text("edited")
    (nodes / "Gone.cpp").write_text("#error stale\n")
    capsys.readouterr()

    assert run("--verbose", out=out) == 0
    result = capsys.readouterr()
    assert "(1 new or changed)" in result.out
    assert "x3d/nodes/QuantumWidget.cpp" in result.out
    assert header.stat().st_mtime_ns == written
    assert source.read_text() != "edited"
    assert "x3d/nodes/Gone.cpp" in result.err
    assert (nodes / "Gone.cpp").exists()


def test_smoke_test_compiles_and_runs_this_runs_sources(tmp_path, capsys):
    if find_compiler("g++") is None:
        pytest.skip("g++ not installed")
    nodes = tmp_path / "x3d" / "nodes"
    nodes.mkdir(parents=True)
    (nodes / "Gone.cpp").write_text("#error stale\n")
    assert run("--compiler", "g++", out=tmp_path, test=True) == 0
    assert "3 default-value assertions passed" in capsys.readouterr().out
    assert not list(tmp_path.rglob("*.o"))


@pytest.mark.parametrize("main, message", [
    ("int main() { return 3; }", "failed (exit 3)"),
    ("int main() { return missing; }", "does not compile"),
    ("int f(); int main() { return f(); }", "does not compile"),
])
def test_a_failing_smoke_test_is_reported(tmp_path, capsys, main, message):
    if find_compiler("g++") is None:
        pytest.skip("g++ not installed")
    nodes = tmp_path / "x3d" / "nodes"
    nodes.mkdir(parents=True)
    (nodes / "test.cpp").write_text(main + "\n")
    assert not compile_and_run_test(str(tmp_path), "g++")
    assert message in capsys.readouterr().err


def test_compiler_may_be_a_command_with_arguments():
    shell = shutil.which("sh")
    assert find_compiler(f"{shell} -x") == [shell, "-x"]
    assert find_compiler("") is None
    assert find_compiler("no-such-compiler -x") is None
