"""Generate the ctypes declarations used by the binding from the public C ABI."""
import argparse
import json
from pathlib import Path
import re

HERE = Path(__file__).resolve().parent
RECORD = HERE.parent / "abi/x3d_c_layout.json"
HEADER = HERE.parent / "include/x3d/x3d_c.h"
OUTPUT = HERE / "x3d_c/_layout.py"
# Enumerations the package uses as Python types: name, C type, the prefix (a pattern) they
# drop and a docstring.
ENUMS = (
    ("Status", "x3d_status", "X3D_(?:ERR_)?", "How a native call ended: the X3D_ERR_* values."),
    ("FieldType", "x3d_field_type", "X3D_", "The type of an X3D field."),
    ("ResourceKind", "x3d_resource_kind", "X3D_RESOURCE_KIND_", "What a resolver is asked for."),
    ("PickSource", "x3d_pick_source", "X3D_PICK_", "Where a pick ray comes from."),
    ("ResourceStatus", "x3d_resource_status", "X3D_RESOURCE_STATUS_", "The answer of a C resource callback."),
)
SCALARS = {"char": "C.c_char", "int": "C.c_int", "float": "C.c_float", "double": "C.c_double",
           "size_t": "C.c_size_t", "int8_t": "C.c_int8", "uint8_t": "C.c_uint8",
           "int16_t": "C.c_int16", "uint16_t": "C.c_uint16", "int32_t": "C.c_int32",
           "uint32_t": "C.c_uint32", "int64_t": "C.c_int64", "uint64_t": "C.c_uint64"}


def scalar(header, base):
    """The ctypes name of a scalar C type or a typedef of one, else None."""
    alias = re.search(rf"typedef (?:enum )?(\w+) (?:\{{[^}}]*\}} )?{base};", header)
    # An enumeration has the size of an unsigned int in every ABI the record covers.
    base = ("uint32_t" if alias[0].startswith("typedef enum") else alias[1]) if alias else base
    return SCALARS.get(base)


def declared(header):
    """Every struct and callback type in header order: name -> member text, or (result, parameters)."""
    found = {}
    for match in re.finditer(r"typedef struct (x3d_\w+) \{([^}]*)\} \1;|"
                             r"typedef ((?:const )?\w+(?: \*)?) ?\(\*(x3d_\w+)\)\(([^;]*)\);", header):
        struct, body, result, callback, params = match.groups()
        found[struct or callback] = body if struct else (result, params)
    return found


def ctype(header, types, decl):
    """The ctypes type for one member, parameter or return declaration."""
    decl = re.sub(r"\bconst\b", "", decl).strip()
    array = decl.endswith("]")
    decl = re.sub(r"\s*\[\d*\]$", "", decl)
    match = re.fullmatch(r"(\w+)\s*((?:\*\s*)*)(\w*)", decl)
    if not match:
        raise ValueError(f"unsupported C declaration: {decl!r}")
    base, stars, _ = match.groups()
    depth = stars.count("*") + array
    if isinstance(types.get(base), tuple):
        if depth:
            raise ValueError(f"pointer to a callback pointer: {decl!r}")
        return base
    if depth == 0:
        if base == "void":
            return "None"
        found = base if base in types else scalar(header, base)
        if found is None:
            raise ValueError(f"unsupported by-value C type: {decl!r}")
        return found
    if depth == 1:
        if base == "char":
            return "C.c_char_p"
        found = base if base in types else scalar(header, base)
        return f"C.POINTER({found})" if found else "C.c_void_p"
    if depth == 2:
        return "C.POINTER(C.c_char_p)" if base == "char" else "C.POINTER(C.c_void_p)"
    raise ValueError(f"unsupported pointer depth: {decl!r}")


def member_types(header, types, name):
    """The members of a struct, name -> ctypes type, in declaration order."""
    members = {}
    for decl in types[name].split(";"):
        if not decl.strip():
            continue
        base, fields = re.fullmatch(r"\s*(?:const\s+)?(\w+)\s+(.+?)\s*", decl, re.S).groups()
        for field in fields.split(","):
            stars, member, width = re.fullmatch(
                r"\s*((?:\*\s*(?:const\s*)?)*)(\w+)\s*(?:\[(\w+)\])?\s*", field).groups()
            kind = ctype(header, types, f"{base} {stars}{member}")
            if (name, member) == ("x3d_string", "data"):
                kind = "C.POINTER(C.c_char)"  # counted, and may hold NULs
            members[member] = f"{kind} * {width}" if width else kind
    return members


def functions(header, types):
    """Every exported function as (name, restype, argtypes) in header order."""
    def argument(decl):
        kind = ctype(header, types, decl)
        # c_void_p takes None and any callback object. A callback type takes neither None nor
        # another binding's object.
        return "C.c_void_p" if isinstance(types.get(kind), tuple) else kind
    found = []
    for result, name, params in re.findall(
            r"X3D_C_API\s+([^;(]*?)\b(x3d_\w+)\s*\(([^)]*)\)\s*;", header):
        params = " ".join(params.split())
        args = [] if params in ("", "void") else [argument(p) for p in params.split(",")]
        found.append((name, ctype(header, types, result), args))
    return found


def generate():
    record = json.loads(RECORD.read_text())
    header = re.sub(r"/\*.*?\*/", "", HEADER.read_text(), flags=re.S)
    version = int(re.search(r"#define X3D_C_API_VERSION (\d+)u", header)[1])
    if version != record["abi"]:
        raise ValueError("header and layout record declare different ABI versions")
    types = declared(header)
    lines = [
        "# Generated by generate.py from x3d_c.h and x3d_c_layout.json.",
        "import ctypes as C", "from enum import IntEnum", "",
        f"if C.sizeof(C.c_void_p) != {record['pointer']}:",
        '    raise ImportError("pointer size differs from the recorded x3d_c ABI")', "",
    ]
    for name, value in re.findall(r"#define (X3D_\w+) (\w+?)u?\n", header):
        lines.append(f"{name} = {value}")
    for body in re.findall(r"enum(?: \w+)? \{([^}]+)\}", header):
        for item in filter(None, map(str.strip, body.split(","))):
            name, value = re.fullmatch(r"(X3D_\w+)\s*=\s*(\d+)", item).groups()
            lines.append(f"{name} = {value}")
    lines += [
        "", "",
        "def _verify(cls, size, alignment, offsets):",
        "    actual = tuple(getattr(cls, name).offset for name, _ in cls._fields_)",
        "    if (C.sizeof(cls), C.alignment(cls), actual) != (size, alignment, offsets):",
        '        raise ImportError(f"{cls.__name__} differs from the recorded x3d_c ABI")',
    ]
    if {name for name, kind in types.items() if isinstance(kind, str)} != record["structs"].keys():
        raise ValueError("header structs differ from the layout record")
    for name, kind in types.items():
        if isinstance(kind, tuple):
            result, params = kind
            args = [ctype(header, types, " ".join(p.split())) for p in params.split(",")]
            lines += ["", "", f"{name} = C.CFUNCTYPE({', '.join([ctype(header, types, result), *args])})"]
            continue
        layout = record["structs"][name]
        kinds = member_types(header, types, name)
        members = dict(layout["members"])
        if members.keys() != kinds.keys():
            raise ValueError(f"{name} members differ between header and layout record")
        lines += ["", "", f"class {name}(C.Structure):", "    _fields_ = ["]
        lines.extend(f'        ("{member}", {kinds[member]}),' for member in members)
        offsets = tuple(members.values())
        lines += ["    ]", "", f"_verify({name}, {layout['size']}, {layout['align']}, {offsets})"]
    for enum, typedef, prefix, doc in ENUMS:
        body = re.search(rf"typedef u?int32_t {typedef};\s*enum \{{([^}}]+)\}};", header)[1]
        lines += ["", "", f"class {enum}(IntEnum):", f'    """{doc}"""']
        for item in body.strip().split(","):
            name, value = re.fullmatch(rf"\s*{prefix}(\w+)\s*=\s*(\d+)\s*", item).groups()
            lines.append(f"    {name} = {value}")
    lines += ["", "", "# Every exported function: name -> (restype, argtypes).", "FUNCTIONS = {"]
    exported = functions(header, types)
    names = [name for name, _, _ in exported]
    if sorted(names) != sorted(record["functions"]):
        raise ValueError("header functions differ from the layout record")
    for name, result, args in exported:
        lines.append(f'    "{name}": ({result}, [{", ".join(args)}]),')
    lines.append("}")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="check the committed declarations")
    if parser.parse_args().check:
        if generate() != OUTPUT.read_text():
            raise SystemExit(f"{OUTPUT.name} differs from the ABI sources: run generate.py")
        print("every ctypes layout and function signature matches the ABI sources")
    else:
        OUTPUT.write_text(generate())
