"""Record and check the data layout of the C ABI's public structs.

Every `typedef struct x3d_... { ... } x3d_...;` in adapters/c_api/include/x3d/x3d_c.h
is compiled with the host C compiler, and the size, alignment and member offsets
are compared with adapters/c_api/abi/x3d_c_layout.json, which records them for an
LP64 target under the header's ABI major (ADR-0089).

Every struct has one growth rule, recorded with it:

  struct_size    the host fills it, or receives it zeroed: the first member says
                 how much of it the filling side knows
  size_argument  the library fills it: the call takes sizeof as an argument
  callback       only host callbacks receive it, by pointer
  frozen         it never changes within a major (FROZEN below)

All but frozen structs may gain members at the end within a major. A new member
starts at or past the recorded size, because either side copies whole structs
and the old tail padding holds no value. Only a frozen struct may sit inside
another struct or in an array the library owns. Any other change of a size,
an alignment, an existing member's offset or the growth rule, and any removed
struct or function, needs a new ABI major; then rewrite the record with --update.

The record also keeps X3D_C_API_MINOR and the declared functions. An additive
change (a new function, a new struct or an appended member) needs a higher minor
than the record's before --update accepts it.

  uv run python scripts/c_abi_layout.py           # check
  uv run python scripts/c_abi_layout.py --update  # rewrite the record
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "adapters/c_api/include/x3d/x3d_c.h"
RECORD = ROOT / "adapters/c_api/abi/x3d_c_layout.json"

FROZEN = {"x3d_string", "x3d_buffer", "x3d_value", "x3d_image", "x3d_item_ids", "x3d_bounds",
          "x3d_view_eye", "x3d_ray", "x3d_pick_step", "x3d_packed_attribute",
          "x3d_browser_option", "x3d_text_quad"}
CALLBACK = {"x3d_anchor_activation", "x3d_browser_request", "x3d_glyph_request", "x3d_text_request",
            "x3d_external_geometry_request"}

# First constants of the enumerations with more than one prefix: X3D_OK, X3D_PENDING and X3D_ERR_*
# of x3d_status, X3D_SF* and X3D_MF* of x3d_field_type.
UNPREFIXED = {"X3D_OK", "X3D_SFBOOL"}


def abi_major(text: str) -> int:
    match = re.search(r"#define X3D_C_API_VERSION (\d+)u", text)
    if not match:
        raise SystemExit("X3D_C_API_VERSION not found in the header")
    return int(match.group(1))


def abi_minor(text: str) -> int:
    match = re.search(r"#define X3D_C_API_MINOR (\d+)u", text)
    if not match:
        raise SystemExit("X3D_C_API_MINOR not found in the header")
    return int(match.group(1))


def functions(text: str) -> list[str]:
    """Declared X3D_C_API functions, sorted."""
    return sorted(set(re.findall(r"^X3D_C_API\b[^;(]*?\b(x3d_\w+)\s*\(", text, re.M)))


def struct_bodies(text: str) -> dict[str, str]:
    """Public struct name -> member declarations, without comments."""
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)
    return dict(re.findall(r"typedef struct (x3d_\w+) \{(.*?)\} \1;", text, re.S))


def growth(text: str) -> dict[str, str]:
    """Public struct name -> growth rule. Exits on a struct without exactly one."""
    bodies = struct_bodies(text)
    plain = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    sized = set(re.findall(r"\b(x3d_\w+)\s*\*\s*\w+,\s*size_t\s+\w+_size\b", plain))
    rules, faults = {}, []
    for name, body in bodies.items():
        found = [rule for rule, holds in (
            ("struct_size", re.match(r"\s*uint32_t struct_size;", body)),
            ("size_argument", name in sized),
            ("callback", name in CALLBACK),
            ("frozen", name in FROZEN)) if holds]
        if len(found) != 1:
            faults.append(f"{name}: needs exactly one growth rule, has {found or 'none'}")
        rules[name] = found[0] if found else ""
    for name, body in bodies.items():
        for decl in body.split(";"):
            nested = re.match(r"\s*(?:const\s+)?(x3d_\w+)\s+\w", decl)
            if nested and rules.get(nested[1], "frozen") != "frozen":
                faults.append(f"{name}: holds {nested[1]} by value, which may grow")
    if faults:
        raise SystemExit("\n".join(f"c_abi_layout: {fault}" for fault in faults))
    return rules


def shared_prefixes(text: str) -> list[str]:
    """Constants whose name starts with the common prefix of another enumeration."""
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    enums = [re.findall(r"\b(X3D_\w+)\s*=", body)
             for body in re.findall(r"\benum\b[^{};]*\{([^}]*)\}", text)]
    faults = []
    for names in enums:
        if names[0] in UNPREFIXED:
            continue
        prefix = os.path.commonprefix(names)
        prefix = prefix[:prefix.rindex("_") + 1]
        faults += [f"{other} has the prefix {prefix} of {names[0]}" for others in enums
                   if others is not names for other in others if other.startswith(prefix)]
    return faults


def structs(text: str) -> dict[str, list[str]]:
    """Public struct name -> member names, in declaration order."""
    out: dict[str, list[str]] = {}
    for name, body in struct_bodies(text).items():
        members: list[str] = []
        for decl in body.split(";"):
            decl = " ".join(decl.split())
            if not decl:
                continue
            for declarator in decl.split(","):
                declarator = re.sub(r"\[[^\]]*\]", "", declarator).strip()
                ident = re.findall(r"[A-Za-z_]\w*", declarator)
                if not ident:
                    raise SystemExit(f"{name}: cannot read member declaration {decl!r}")
                members.append(ident[-1])
        out[name] = members
    return out


def measure(text: str) -> dict[str, dict]:
    compiler = os.environ.get("CC") or shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
    if not compiler:
        raise FileNotFoundError("no C compiler")
    found, rules = structs(text), growth(text)
    lines = ["#include <stddef.h>", "#include <stdio.h>", '#include "x3d/x3d_c.h"',
             "int main(void) {", '  printf("{\\"pointer\\": %zu", sizeof(void *));']
    for name, members in found.items():
        lines.append(f'  printf(", \\"{name}\\": {{\\"size\\": %zu, \\"align\\": %zu, \\"members\\": {{", '
                     f"sizeof({name}), _Alignof({name}));")
        for i, member in enumerate(members):
            sep = ", " if i else ""
            lines.append(f'  printf("{sep}\\"{member}\\": %zu", offsetof({name}, {member}));')
        lines.append('  printf("}}");')
    lines += ['  printf("}\\n");', "  return 0;", "}"]
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "layout.c"
        exe = Path(tmp) / "layout"
        src.write_text("\n".join(lines) + "\n", encoding="utf-8")
        subprocess.run([compiler, "-std=c11", "-I", str(HEADER.parent.parent), str(src), "-o", str(exe)],
                       check=True, capture_output=True, text=True)
        result = json.loads(subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout)
    pointer = result.pop("pointer")
    return {"pointer": pointer, "structs": {
        name: {"growth": rules[name], "size": v["size"], "align": v["align"], "members": [[m, v["members"][m]] for m in found[name]]}
        for name, v in result.items()}}


def describe(text: str) -> dict:
    """The header's minor, functions and measured struct layouts."""
    return {"minor": abi_minor(text), "functions": functions(text), **measure(text)}


def problems(record: dict, current: dict, major: int) -> list[str]:
    if record.get("abi") != major:
        return [f"the header declares ABI major {major} but the record is for {record.get('abi')}: "
                "rewrite it with --update"]
    issues = []
    removed = sorted(set(record.get("functions", [])) - set(current.get("functions", [])))
    if removed:
        issues.append(f"functions removed: {removed}")
    for name, old in record["structs"].items():
        new = current["structs"].get(name)
        if new is None:
            issues.append(f"{name} was removed")
            continue
        old_members, new_members = old["members"], new["members"]
        if new["growth"] != old["growth"]:
            issues.append(f"{name}: growth rule {old['growth']} -> {new['growth']}")
        if new_members[: len(old_members)] != old_members:
            issues.append(f"{name}: existing members moved, changed or were removed "
                          f"(was {old_members}, now {new_members[: len(old_members)]})")
        if new["align"] != old["align"]:
            issues.append(f"{name}: alignment {old['align']} -> {new['align']}")
        added = new_members[len(old_members):]
        if added and old["growth"] == "frozen":
            issues.append(f"{name}: members appended to a frozen struct")
        elif added and added[0][1] < old["size"]:
            issues.append(f"{name}: {added[0][0]} starts at {added[0][1]}, inside the recorded "
                          f"{old['size']} bytes: pad the struct before it")
        elif not added and new["size"] != old["size"]:
            issues.append(f"{name}: size {old['size']} -> {new['size']}")
    return issues


def additions(record: dict, current: dict) -> list[str]:
    """Additive changes since the record, which need a higher X3D_C_API_MINOR."""
    found = [f"new function {name}"
             for name in sorted(set(current.get("functions", [])) - set(record.get("functions", [])))]
    for name, new in current["structs"].items():
        old = record["structs"].get(name)
        if old is None:
            found.append(f"new struct {name}")
        elif len(new["members"]) > len(old["members"]):
            found.append(f"{name}: members appended")
    return found


def stale_minor(record: dict, current: dict, major: int) -> list[str]:
    """Additions recorded under the same minor, or a minor that went back."""
    if record.get("abi") != major:
        return []
    old, new = record.get("minor", 0), current["minor"]
    if new < old:
        return [f"X3D_C_API_MINOR went back from {old} to {new}"]
    if new == old:
        return [f"{change}: bump X3D_C_API_MINOR" for change in additions(record, current)]
    return []


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--update", action="store_true", help="rewrite the record")
    args = parser.parse_args()
    text = HEADER.read_text(encoding="utf-8")
    major = abi_major(text)
    current = describe(text)
    if current["pointer"] != 8:
        print("c_abi_layout: the record is for LP64 targets; skipped", file=sys.stderr)
        return 0
    record = json.loads(RECORD.read_text(encoding="utf-8")) if RECORD.exists() else None
    if args.update:
        # Do not let regeneration erase evidence of an incompatible change.
        if record and record["abi"] == major and problems(record, current, major):
            print("c_abi_layout: breaking layout change, bump X3D_C_API_VERSION before --update",
                  file=sys.stderr)
            return 1
        if record:
            for issue in stale_minor(record, current, major):
                print(f"c_abi_layout: {issue}", file=sys.stderr)
            if stale_minor(record, current, major):
                return 1
        RECORD.write_text(json.dumps({"abi": major, **current}, indent=1) + "\n", encoding="utf-8")
        print(f"c_abi_layout: wrote {RECORD.relative_to(ROOT)} ({len(current['structs'])} structs)")
        return 0
    if record is None:
        raise SystemExit(f"missing ABI record: {RECORD}")
    issues = problems(record, current, major)
    if record.get("abi") == major and current["minor"] != record.get("minor", 0):
        issues.append(f"the header declares minor {current['minor']} but the record is for "
                      f"{record.get('minor', 0)}: rewrite it with --update")
    elif additions(record, current):
        issues += [f"{change} is not in the record: bump X3D_C_API_MINOR, then --update"
                   for change in additions(record, current)]
    for issue in issues:
        print(f"c_abi_layout: {issue}", file=sys.stderr)
    if not issues:
        print(f"c_abi_layout: OK ({len(current['structs'])} structs, "
              f"{len(current['functions'])} functions, ABI {major}.{current['minor']})")
    return 1 if issues else 0


if __name__ == "__main__":
    sys.exit(main())
