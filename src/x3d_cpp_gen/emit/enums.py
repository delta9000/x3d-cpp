"""Generate X3Denums.hpp/.cpp: the bounded enumerations and their token conversions."""

from x3d_cpp_gen.emit.naming import cpp_comment, cpp_str


def gen_enums_header(enum_defs) -> str:
    """Generate X3Denums.hpp: one ``enum class`` per bounded SimpleType.

    ``enum_defs`` maps SimpleType name -> ``EnumDef``. Emitted in sorted order
    for deterministic output. Always emits a valid header, even for a model
    without bounded enums.
    """
    lines = [
        "#pragma once",
        "",
        "// Auto-generated C++ 'enum class' definitions for the bounded X3D",
        "// SimpleType enumerations (closed vocabularies) in the UOM spec.",
        "",
        "#include <cstddef>",
        "#include <string>",
        "",
        "namespace x3d::core {",
        "",
    ]
    for name in sorted(enum_defs):
        ed = enum_defs[name]
        if ed.description:
            lines.append(f"// {ed.cpp_name}: {cpp_comment(ed.description)}")
        lines.append(f"enum class {ed.cpp_name} {{")
        for m in ed.members:
            lines.append(f"    {m.cpp_name},  // \"{m.value}\"")
        lines.append("};")
        lines.append("")

    # Per-enum token <-> value conversions. These let node-agnostic codecs
    # serialize/parse an enum-class field by its X3D token (the raw spec value)
    # without compile-time knowledge of the concrete enum type: each node's
    # reflection FieldInfo binds these via string-form thunks. The X3D token is
    # the enumeration's raw spec spelling (quotes/whitespace stripped).
    lines.append("// X3D-token <-> enum-value conversions for the bounded enums above.")
    lines.extend(_enum_conversions(enum_defs, header=True))

    # Every token of each enum, in specification order, for reflection.
    lines.append("// The X3D tokens of each bounded enum, in specification order.")
    lines.append("template <class E> struct EnumTokens;")
    for name in sorted(enum_defs):
        ed = enum_defs[name]
        tokens = ", ".join(_cpp_str_literal(_enum_token(m.value)) for m in ed.members)
        lines.append(f"template <> struct EnumTokens<{ed.cpp_name}> {{")
        lines.append(f"    static constexpr const char *values[] = {{{tokens}}};")
        lines.append("};")
    lines.append("")

    lines.extend(_respelling_functions(enum_defs))
    lines.append("} // namespace x3d::core")
    lines.append("")
    return "\n".join(lines)


def gen_enums_source(enum_defs) -> str:
    """Emit the compiled token conversions in the node library."""
    return "\n".join([
        '#include "x3d/core/X3Denums.hpp"',
        "",
        "namespace x3d::core {",
        "",
        *_enum_conversions(enum_defs, header=False),
        "} // namespace x3d::core",
        "",
    ])


def _enum_conversions(enum_defs, *, header: bool) -> list[str]:
    """Share signatures and token spelling between declarations and definitions."""
    lines = []
    for name in sorted(enum_defs):
        ed = enum_defs[name]
        cpp = ed.cpp_name
        # Keep two-value choices inline. Compile the longer conversions once.
        inline = len(ed.members) <= 2
        encode = f"std::string to_string({cpp} value)"
        decode = f"bool from_string(const std::string& token, {cpp}& out)"
        if header and not inline:
            lines.extend([encode + ";", decode + ";", ""])
            continue
        if inline and not header:
            continue
        prefix = "inline " if inline else ""
        lines.append(prefix + encode + " {")
        lines.append("    switch (value) {")
        for m in ed.members:
            token = _enum_token(m.value)
            lines.append(f"    case {cpp}::{m.cpp_name}: return {_cpp_str_literal(token)};")
        lines.append("    }")
        lines.append("    return \"\";")
        lines.append("}")
        lines.append("")
        # from_string: X3D token string -> enum value (returns false if unknown).
        lines.append(prefix + decode + " {")
        for m in ed.members:
            token = _enum_token(m.value)
            lines.append(
                f"    if (token == {_cpp_str_literal(token)}) {{ out = {cpp}::{m.cpp_name}; return true; }}")
            for legacy, _ in m.legacy:
                lines.append(
                    f"    if (token == {_cpp_str_literal(legacy)}) {{ out = {cpp}::{m.cpp_name}; return true; }}")
        lines.append("    return false;")
        lines.append("}")
        lines.append("")

    return lines


def _respelling_functions(enum_defs) -> list:
    """Token respelling between X3D versions, from each member's ``legacy``
    spellings. ``enumTokensForVersion`` writes the spelling a document of an
    older version uses; ``canonicalEnumTokens`` maps an older spelling to the
    current one. Both take one token or a space-separated MFEnum list."""
    rows = []  # (current, legacy, (major, minor)), oldest version first
    for name in sorted(enum_defs):
        for m in enum_defs[name].members:
            for legacy, until in m.legacy:
                rows.append((_enum_token(m.value), legacy, until))
    currents = {}
    for cur, legacy, until in rows:
        prior = currents.setdefault((cur, until), legacy)
        if prior != legacy:
            raise ValueError(f"enum token {cur!r} has two {until} spellings: "
                             f"{prior!r} and {legacy!r}")
    lines = [
        "// Tokens an earlier X3D version spells differently (X3D 4.1 replaced",
        "// hyphens and run-together words with underscores). from_string accepts",
        "// both spellings. Each row is: current spelling, earlier spelling, and the",
        "// last version that used the earlier one.",
        "struct EnumRespelling {",
        "    const char* current;",
        "    const char* legacy;",
        "    int lastMajor;",
        "    int lastMinor;",
        "};",
        "inline constexpr EnumRespelling kEnumRespellings[] = {",
    ]
    for cur, legacy, (ma, mi) in rows:
        lines.append(f"    {{{_cpp_str_literal(cur)}, {_cpp_str_literal(legacy)}, {ma}, {mi}}},")
    if not rows:
        lines.append("    {\"\", \"\", 0, 0},")
    lines += [
        "};",
        "",
        "namespace enum_detail {",
        "template <class F>",
        "inline std::string mapTokens(const std::string& tokens, F&& one) {",
        "    std::string out;",
        "    std::size_t i = 0;",
        "    while (i < tokens.size()) {",
        "        const std::size_t j = tokens.find(' ', i);",
        "        const std::size_t end = j == std::string::npos ? tokens.size() : j;",
        "        out += one(tokens.substr(i, end - i));",
        "        if (j == std::string::npos) break;",
        "        out += ' ';",
        "        i = j + 1;",
        "    }",
        "    return out;",
        "}",
        "} // namespace enum_detail",
        "",
        "/// The spelling a document declaring X3D major.minor uses for each token.",
        "inline std::string enumTokensForVersion(const std::string& tokens, int major,",
        "                                        int minor) {",
        "    return enum_detail::mapTokens(tokens, [&](const std::string& t) {",
        "        for (const auto& r : kEnumRespellings)",
        "            if (t == r.current && (major < r.lastMajor ||",
        "                                   (major == r.lastMajor && minor <= r.lastMinor)))",
        "                return std::string(r.legacy);",
        "        return t;",
        "    });",
        "}",
        "",
        "/// Each token in its current spelling.",
        "inline std::string canonicalEnumTokens(const std::string& tokens) {",
        "    return enum_detail::mapTokens(tokens, [](const std::string& t) {",
        "        for (const auto& r : kEnumRespellings)",
        "            if (t == r.legacy) return std::string(r.current);",
        "        return t;",
        "    });",
        "}",
        "",
    ]
    return lines


def _enum_token(raw: str) -> str:
    """The X3D wire token for an enumeration value: raw spec spelling, with any
    surrounding quotes and whitespace stripped (some UOM values are quoted)."""
    return (raw or "").strip().strip('"')


def _cpp_str_literal(s: str) -> str:
    """A fully-quoted C++ string literal for ``s``."""
    return f'"{cpp_str(s)}"'
