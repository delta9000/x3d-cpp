"""The Clang 14 check keeps the captures and drops the rest of -Wpre-c++20-compat."""

import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import check_clang14_captures as check  # noqa: E402

NOISE = """\
In file included from /x/a.cpp:1:
In file included from /x/b.hpp:2:
/x/types.hpp:34:27: warning: defaulted comparison operators are incompatible with C++ standards before C++20 [-Wpre-c++20-compat]
   34 |   bool operator==(const A &) const = default;
      |                           ^
"""
CAPTURE = """\
In file included from /x/a.cpp:3:
/x/c.hpp:287:15: warning: captured structured bindings are incompatible with C++ standards before C++20 [-Wpre-c++20-compat]
  287 |       CAPTURE(a0);
      |               ^
/x/c.hpp:284:21: note: 'a0' declared here
"""
ERROR = """\
In file included from /x/a.cpp:4:
/x/d.hpp:5:1: error: unknown type name 'foo'
    5 | foo bar;
      | ^
1 error generated.
"""


def run(text):
    captures = []
    return "".join(check.filter_output(text.splitlines(True), captures)), captures


def test_other_cxx20_features_are_dropped():
    out, captures = run(f"[1/2] Building a.o\n{NOISE}1 warning generated.\n[2/2] Linking a\nld: note\n")
    assert out == "[1/2] Building a.o\n[2/2] Linking a\nld: note\n"
    assert captures == []


def test_a_capture_is_kept_once_with_its_context():
    out, captures = run(NOISE + CAPTURE + NOISE + CAPTURE)
    assert out == CAPTURE
    assert len(captures) == 1


def test_errors_around_dropped_warnings_are_kept():
    assert run(NOISE + ERROR + NOISE)[0] == ERROR


def test_a_failed_build_fails(monkeypatch):
    monkeypatch.setattr(check, "probe", lambda: True)
    assert check.main([sys.executable, "-c", "raise SystemExit(3)"]) == 3


@pytest.mark.skipif(not shutil.which("clang++"), reason="needs clang++")
def test_clang_reports_the_probe():
    assert check.probe()


def test_the_ci_job_turns_the_warning_on():
    workflow = (ROOT / ".github/workflows/ci.yml").read_text()
    assert " ".join(check.FLAGS) in workflow
    assert "scripts/check_clang14_captures.py cmake --build" in workflow


def test_no_ranges_view_that_clang_14_cannot_compile():
    # With libstdc++, Clang 14 rejects std::views and the algorithms that return a subrange.
    views = re.compile(
        r"std::(ranges::)?views::|std::ranges::(subrange|unique|remove|remove_if|partition|stable_partition"
        r"|rotate|search|search_n|find_end|equal_range)\b"
    )
    files = subprocess.run(
        ["git", "ls-files", "-z", "*.cpp", "*.hpp"], cwd=ROOT, capture_output=True, text=True, check=True
    ).stdout.split("\0")
    found = [
        f"{name}:{number}: {line.strip()}"
        for name in filter(None, files)
        for number, line in enumerate((ROOT / name).read_text("utf-8", "replace").splitlines(), 1)
        if views.search(line)
    ]
    assert not found, "use the std:: algorithm or iterators instead:\n" + "\n".join(found)
