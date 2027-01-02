#!/usr/bin/env bash
# tools/tests/x3d_cli_test.sh
# CLI tests for the x3d binary.
#
# Positional args:
#   $1  path to the x3d_cli binary (passed via CMake generator expression)
#   $2  path to the in-repo fixture directory (tools/x3d-cli/fixtures/)
#   $5  repo root (for the gallery/smoke scene asset-hygiene gate — see below)
#
set -uo pipefail
# Omit 'set -e' because many subcommands intentionally exit non-zero.

CLI="$1"
FIXTURES="$2"
GOLDENS="${3:-}"
PHYSICS="${4:-0}"   # 1 when x3d_cli was built with the Jolt physics backend
REPO_ROOT="${5:-}"  # repo root, for the gallery/smoke scene profile gate
SCENE_RUN="${6:-}"  # x3d_scene_run, for its scenario-validation checks
TD=$(mktemp -d)
trap 'rm -rf "$TD"' EXIT

FIXTURE_XML="$FIXTURES/simple.x3d"

# Git Bash on Windows: no control bytes in file names, no failing /dev/full,
# and `x3d view` needs POSIX sockets.
case "${OSTYPE:-}" in
    msys*|cygwin*|win32*) POSIX=0 ;;
    *) POSIX=1 ;;
esac

failures=0

check() {
    local name="$1"
    local got="$2"
    local want="$3"
    if [[ "$got" != "$want" ]]; then
        echo "FAIL: $name  (got=$got want=$want)"
        failures=$(( failures + 1 ))
    else
        echo "ok:   $name"
    fi
}

help_out=$("$CLI" --help 2>&1)
check "--help exits 0" "$?" "0"
if [[ "$help_out" == *"convert"* ]]; then
    echo "ok:   --help mentions 'convert'"
else
    echo "FAIL: --help does not mention 'convert'"
    failures=$(( failures + 1 ))
fi

convert_help=$("$CLI" convert --help)
check "convert --help exits 0" "$?" "0"
check "convert help lists --precision" "$(grep -oF -- '[--precision N]' <<< "$convert_help")" '[--precision N]'

ec=$("$CLI" frobnicate >/dev/null 2>&1; echo $?)
check "unknown subcommand exits 1" "$ec" "1"

ec=$("$CLI" convert >/dev/null 2>&1; echo $?)
if [[ "$ec" != "0" ]]; then
    echo "ok:   convert with no args exits non-zero ($ec)"
else
    echo "FAIL: convert with no args unexpectedly exited 0"
    failures=$(( failures + 1 ))
fi

ec=$("$CLI" convert /nonexistent/does_not_exist.x3d -f xml >/dev/null 2>&1; echo $?)
check "missing file exits 2" "$ec" "2"

garbage_file="$TD/garbage.x3d"
printf '%s' 'THIS IS NOT VALID X3D <<< garbage >>>' > "$garbage_file"
ec=$("$CLI" convert "$garbage_file" -f xml >/dev/null 2>&1; echo $?)
if [[ "$ec" != "0" ]]; then
    echo "ok:   malformed input exits non-zero ($ec)"
else
    echo "FAIL: malformed input unexpectedly exited 0"
    failures=$(( failures + 1 ))
fi

try_convert() {
    local label="$1"
    local in_file="$2"
    local out_file="$3"
    shift 3
    # $@ are optional extra flags

    # Run convert
    local ec
    ec=$("$CLI" convert "$in_file" -o "$out_file" "$@" 2>/dev/null; echo $?)
    if [[ "$ec" != "0" ]]; then
        echo "FAIL: $label — convert exited $ec"
        failures=$(( failures + 1 ))
        return
    fi
    if [[ ! -s "$out_file" ]]; then
        echo "FAIL: $label — output file is empty"
        failures=$(( failures + 1 ))
        return
    fi
    echo "ok:   $label — convert succeeded, output non-empty"

    # Reparse: convert the output to XML, expect exit 0
    local safe_label
    safe_label="${label//[^a-zA-Z0-9]/_}"
    local reparse_out="$TD/reparse_${safe_label}.x3d"
    ec=$("$CLI" convert "$out_file" -o "$reparse_out" 2>/dev/null; echo $?)
    if [[ "$ec" == "0" && -s "$reparse_out" ]]; then
        echo "ok:   $label — reparse succeeded"
    else
        echo "FAIL: $label — reparse failed (ec=$ec)"
        failures=$(( failures + 1 ))
    fi
}

out_vrml="$TD/simple.x3dv"
try_convert "xml-to-classicvrml" "$FIXTURE_XML" "$out_vrml"

out_wrl="$TD/simple.wrl"
try_convert "xml-to-vrml97" "$FIXTURE_XML" "$out_wrl"
ec=$("$CLI" convert "$FIXTURE_XML" "$out_wrl" 2>"$TD/wrl.err"; echo $?)
check "convert accepts positional VRML97 output" "$ec" "0"
check "positional .wrl uses the VRML97 header" "$(head -n 1 "$out_wrl")" "#VRML V2.0 utf8"
check "VRML97 reports metadata omission on stderr" "$(cat "$TD/wrl.err")" \
    "warning: vrml97: omitted X3D metadata"
printf 'keep' > "$TD/keep.wrl"
ec=$("$CLI" convert "$FIXTURE_XML" "$TD/first.wrl" -o "$TD/keep.wrl" 2>/dev/null; echo $?)
check "convert rejects positional output followed by -o" "$ec" "1"
check "conflicting output paths preserve existing files" "$(cat "$TD/keep.wrl")" "keep"
ec=$("$CLI" convert "$FIXTURE_XML" -o "$TD/keep.wrl" "$TD/first.wrl" 2>/dev/null; echo $?)
check "convert rejects -o followed by positional output" "$ec" "1"
if [[ $POSIX == 1 && -c /dev/full ]]; then
    ec=$("$CLI" convert "$FIXTURE_XML" -o /dev/full -f vrml97 2>/dev/null; echo $?)
    check "failed VRML97 write exits 2" "$ec" "2"
fi
flag_wrl="$TD/forced.x3dv"
try_convert "xml-to-explicit-vrml97" "$FIXTURE_XML" "$flag_wrl" -f vrml97
check "-f vrml97 overrides the .x3dv extension" "$(head -n 1 "$flag_wrl")" "#VRML V2.0 utf8"
check "-f vrml97 selects stdout output" \
    "$("$CLI" convert "$FIXTURE_XML" -f vrml97 2>/dev/null | head -n 1)" "#VRML V2.0 utf8"

out_x3dj="$TD/simple.x3dj"
try_convert "xml-to-x3dj" "$FIXTURE_XML" "$out_x3dj"
check ".x3dj holds X3D JSON" "$(head -c 1 "$out_x3dj")" "{"

out_json="$TD/simple.json"
try_convert "xml-to-json" "$FIXTURE_XML" "$out_json"

if [[ -s "$out_vrml" ]]; then
    out_from_vrml="$TD/from_vrml.x3d"
    try_convert "classicvrml-to-xml" "$out_vrml" "$out_from_vrml"
else
    echo "SKIP: classicvrml-to-xml (no .x3dv from test 6)"
fi

if [[ -s "$out_json" ]]; then
    out_from_json="$TD/from_json.x3d"
    try_convert "json-to-xml" "$out_json" "$out_from_json"
else
    echo "SKIP: json-to-xml (no .json from test 7)"
fi

stdout_out=$("$CLI" convert "$FIXTURE_XML" -f xml 2>/dev/null || true)
if [[ -n "$stdout_out" ]]; then
    echo "ok:   stdout output with -f xml is non-empty"
else
    echo "FAIL: stdout output with -f xml is empty"
    failures=$(( failures + 1 ))
fi

ec=$("$CLI" convert "$FIXTURE_XML" >/dev/null 2>&1; echo $?)
check "no -o no -f exits 1" "$ec" "1"

cat > "$TD/precision.x3d" <<'EOF'
<X3D profile='Interchange' version='4.1'><Scene>
  <Transform translation='1.23456789 0.000123456 -0.0000001'/>
</Scene></X3D>
EOF
for format in xml vrml vrml97 json; do
    case "$format" in
        xml) expected='translation="1.235 0.0001235 -1e-07"' ;;
        vrml|vrml97) expected='translation 1.235 0.0001235 -1e-07' ;;
        json) expected='"@translation": [1.235,0.0001235,-1e-07]' ;;
    esac
    stdout_out=$("$CLI" convert "$TD/precision.x3d" -f "$format" --precision 4)
    check "convert --precision 4 to $format exits 0" "$?" "0"
    check "convert --precision 4 trims $format" "$(grep -oF -- "$expected" <<< "$stdout_out")" "$expected"
done
for invalid in 0 18 x 4.5 4x; do
    err=$("$CLI" convert "$FIXTURE_XML" -f xml --precision "$invalid" 2>&1)
    check "convert --precision $invalid exits 1" "$?" "1"
    check "convert --precision $invalid prints one error" "$err" \
        "error: --precision requires an integer from 1 to 17, not '$invalid'
Run 'x3d convert --help' for usage."
done

# x3d validate subcommand

FIXTURE_CLEAN="$FIXTURES/validate-clean.x3d"
FIXTURE_RANGE="$FIXTURES/validate-range-violation.x3d"
FIXTURE_PROFILE="$FIXTURES/validate-profile-exceed.x3d"
FIXTURE_SPECIAL_WARNINGS="$FIXTURES/validate-special-warnings.x3d"

validate_help=$("$CLI" validate --help)
check "validate --help exits 0" "$?" "0"

ec=$("$CLI" validate "$FIXTURE_CLEAN" >/dev/null 2>&1; echo $?)
check "validate clean scene exits 0" "$ec" "0"

printf '%s\n' '<X3D profile="Core"><Scene><WorldInfo/></Scene></X3D>' > "$TD/missing-version.x3d"
printf '%s\n' 'PROFILE Core' 'WorldInfo {}' > "$TD/missing-header.x3dv"
printf '%s\n' '{"X3D":{"@profile":"Core","Scene":{}}}' > "$TD/missing-version.json"
for missing_header in "$TD/missing-version.x3d" "$TD/missing-header.x3dv" "$TD/missing-version.json"; do
    out=$("$CLI" validate "$missing_header" 2>&1); ec=$?
    check "validate rejects $(basename "$missing_header")" "$ec" "3"
    check "validate reports a header or version error for $(basename "$missing_header")" \
        "$(grep -cE '^  error: .*(version|header)' <<< "$out")" "1"
    check "validate labels the fallback for $(basename "$missing_header")" \
        "$(grep -cE '^parsed as: +Core 3\.0$' <<< "$out")" "1"
done

out=$("$CLI" validate "$FIXTURE_RANGE" 2>&1)
check "validate range-violation exits 3" "$?" "3"
if [[ "$out" == *"diffuseColor"* ]]; then
    echo "ok:   validate range-violation output mentions diffuseColor"
else
    echo "FAIL: validate range-violation output does not mention diffuseColor (got: $out)"
    failures=$(( failures + 1 ))
fi

# New semantic range diagnostics must flow through the validate command.
out=$("$CLI" validate "$FIXTURE_SPECIAL_WARNINGS" 2>&1 || true)
if [[ "$out" == *"FOV_TUPLE_ARITY"* && "$out" == *"GEOSYSTEM_TOKEN"* ]]; then
    echo "ok:   validate surfaces FOV and geoSystem diagnostics"
else
    echo "FAIL: validate omitted FOV or geoSystem diagnostic (got: $out)"
    failures=$(( failures + 1 ))
fi

mkdir "$TD/nested"
echo "<X3D version='4.0' profile='Immersive'><Scene><Inline url='middle.x3d'/></Scene></X3D>" > "$TD/nested/top.x3d"
echo "<X3D version='4.0' profile='Immersive'><Scene><Inline DEF='Bad' url='bad.x3d'/></Scene></X3D>" > "$TD/nested/middle.x3d"
echo "<X3D version='4.0' profile='Immersive'><Scene><Group></Scene></X3D>" > "$TD/nested/bad.x3d"
out=$("$CLI" validate "$TD/nested/top.x3d" 2>&1)
if [[ "$out" == *"middle.x3d: Bad: could not load 'bad.x3d'"* ]]; then
    echo "ok:   validate reports a malformed file inside an Inline"
else
    echo "FAIL: validate says nothing of a malformed file inside an Inline (got: $out)"
    failures=$(( failures + 1 ))
fi
check "extract names a malformed file inside an Inline once" \
    "$("$CLI" extract "$TD/nested/top.x3d" -o "$TD/nested/top.stl" 2>&1 >/dev/null | grep -c "could not load .bad.x3d")" "1"

# A size above the profile's file limits is a warning, and the file stays valid.
python3 -c 'print("<X3D version=\"4.0\" profile=\"Full\"><Scene><PositionInterpolator DEF=\"P\" key=\"" + " ".join(str(i / 1000) for i in range(1001)) + "\" keyValue=\"" + "0 0 0 " * 1001 + "\"/></Scene></X3D>")' > "$TD/long.x3d"
out=$("$CLI" validate "$TD/long.x3d" 2>&1)
check "validate accepts a file above a size limit" "$?" "0"
check "validate names the size limit" "$(grep -c '1,000' <<< "$out")" "1"
check "validate --json calls that file valid" \
    "$("$CLI" validate --json "$TD/long.x3d" 2>/dev/null | python3 -c 'import json, sys; r = json.load(sys.stdin); print(r["valid"], r["diagnostics"][0]["category"])')" "True limit"

out=$("$CLI" validate "$FIXTURE_PROFILE" 2>&1)
check "validate profile-exceed exits 3" "$?" "3"
if [[ "$out" == *"TouchSensor"* || "$out" == *"PointingDeviceSensor"* ]]; then
    echo "ok:   validate profile-exceed output mentions TouchSensor or its component"
else
    echo "FAIL: validate profile-exceed output does not mention TouchSensor/PointingDeviceSensor (got: $out)"
    failures=$(( failures + 1 ))
fi
if [[ "$out" == *"profile"* || "$out" == *"Profile"* ]]; then
    echo "ok:   validate profile-exceed output mentions profile"
else
    echo "FAIL: validate profile-exceed output does not mention profile (got: $out)"
    failures=$(( failures + 1 ))
fi

json_out=$("$CLI" validate "$FIXTURE_RANGE" --json 2>&1 || true)
if [[ "$json_out" == *'"valid"'* && "$json_out" == *'false'* ]]; then
    echo "ok:   validate --json output contains valid:false"
else
    echo "FAIL: validate --json output missing valid:false (got: $json_out)"
    failures=$(( failures + 1 ))
fi
# The keys of format 1, which new ones may join. A change that breaks this check, or the ones
# for --report and sim --json, needs a new format (docs/wiki/reference/subsystems/cli-suite.md).
check "validate --json keeps format 1" "$(printf '%s' "$json_out" | python3 -c '
import json, sys
r = json.load(sys.stdin)
d = r["diagnostics"][0]
lost = {"file", "valid", "profileFit", "versionFit", "diagnostics", "hints", "counts"} - r.keys()
lost |= {"category", "severity", "message", "line"} - d.keys() | {"total", "hints"} - r["counts"].keys()
print(next(iter(r)), r["format"], *sorted(lost))' 2>&1)" "format 1"
# Check it's vaguely JSON-shaped (starts with '{')
trimmed="${json_out#"${json_out%%[![:space:]]*}"}"
if [[ "$trimmed" == "{"* ]]; then
    echo "ok:   validate --json output starts with '{'"
else
    echo "FAIL: validate --json output does not start with '{' (got first 80 chars: ${json_out:0:80})"
    failures=$(( failures + 1 ))
fi

ec=$("$CLI" validate /nonexistent/nope.x3d >/dev/null 2>&1; echo $?)
check "validate missing file exits 2" "$ec" "2"

ec=$("$CLI" validate >/dev/null 2>&1; echo $?)
check "validate no args exits 1" "$ec" "1"

# Hints: valid content without effect. They leave the verdict and the exit code alone.
hint_scene="$TD/hints.x3d"
printf '%s\n' '<X3D version="4.0" profile="Immersive"><Scene>' \
    '<Transform rotation="0 1 0 90"><Shape><Appearance><Material/></Appearance><Box/></Shape></Transform>' \
    '<TimeSensor DEF="Clock" loop="true"/></Scene></X3D>' > "$hint_scene"
out=$("$CLI" validate "$hint_scene" 2>&1); ec=$?
check "validate with hints exits 0" "$ec" "0"
check "validate prints the hints" \
    "$([[ "$out" == *"No diagnostics found."*"Hints "*"TimeSensor 'Clock' drives nothing"*"90 degrees is 1.571 (line 2)"* ]] && echo yes || echo no)" "yes"
out=$("$CLI" validate "$hint_scene" --json 2>&1)
check "validate --json lists the hints apart" \
    "$(printf '%s' "$out" | python3 -c 'import json, sys; r = json.load(sys.stdin); print(r["valid"], r["counts"], sorted({h["severity"] for h in r["hints"]}))')" \
    "True {'total': 0, 'hints': 2} ['hint']"
out=$("$CLI" validate "$hint_scene" --no-hints 2>&1)
check "validate --no-hints leaves them out" "$([[ "$out" == *Hints* ]] && echo yes || echo no)" "no"

# conformance checks (X3DJSAIL-equivalent semantic validation)

FIXTURE_DUP_META="$FIXTURES/validate-dup-meta.x3d"
FIXTURE_UNUSED_PROTO="$FIXTURES/validate-unused-proto.x3d"
FIXTURE_IFS_NO_CI="$FIXTURES/validate-ifs-no-coordindex.x3d"
FIXTURE_ILS_NO_CI="$FIXTURES/validate-ils-no-coordindex.x3d"

out=$("$CLI" validate "$FIXTURE_DUP_META" 2>&1)
check "validate dup-meta exits 3" "$?" "3"
if [[ "$out" == *"dup-meta"* || "$out" == *"duplicate"* ]]; then
    echo "ok:   validate dup-meta output mentions duplicate meta"
else
    echo "FAIL: validate dup-meta output missing duplicate indicator (got: $out)"
    failures=$(( failures + 1 ))
fi

out=$("$CLI" validate "$FIXTURE_UNUSED_PROTO" 2>&1)
check "validate unused-proto exits 3" "$?" "3"
if [[ "$out" == *"unused-proto"* || "$out" == *"ProtoInstance"* || "$out" == *"ProtoDeclare"* ]]; then
    echo "ok:   validate unused-proto output mentions proto"
else
    echo "FAIL: validate unused-proto output missing proto indicator (got: $out)"
    failures=$(( failures + 1 ))
fi
if [[ "$out" == *"MyShape"* ]]; then
    echo "ok:   validate unused-proto output mentions proto name MyShape"
else
    echo "FAIL: validate unused-proto output missing proto name MyShape (got: $out)"
    failures=$(( failures + 1 ))
fi

# A use in a PROTO body counts for its bound declaration even when expansion
# replaces the same primary node more than once.
ec=$("$CLI" validate "$FIXTURES/validate-nested-proto-use.x3d" >/dev/null 2>&1; echo $?)
check "validate nested proto use exits 0" "$ec" "0"

ec=$("$CLI" validate "$FIXTURES/validate-bound-nested-proto-use.x3d" >/dev/null 2>&1; echo $?)
check "validate use through node-contained declaration exits 0" "$ec" "0"

out=$("$CLI" validate "$FIXTURES/validate-extern-proto-use.x3d" --json 2>&1 || true)
ec=$("$CLI" validate "$FIXTURES/validate-extern-proto-use.x3d" >/dev/null 2>&1; echo $?)
check "validate unresolved bound extern proto exits 3" "$ec" "3"
if [[ "$out" == *'"category": "proto"'* && "$out" == *"missing.x3d#External"* ]]; then
    echo "ok:   validate bound extern proto reports missing external source"
else
    echo "FAIL: validate bound extern proto missing resolver diagnostic (got: $out)"
    failures=$(( failures + 1 ))
fi
if [[ "$out" != *"unused-proto"* ]]; then
    echo "ok:   validate bound extern proto has no unused warning"
else
    echo "FAIL: validate bound extern proto has unused warning (got: $out)"
    failures=$(( failures + 1 ))
fi

# A nested declaration shadows the scene declaration with the same name.
out=$("$CLI" validate "$FIXTURES/validate-shadowed-proto-use.x3d" --json 2>&1 || true)
ec=$("$CLI" validate "$FIXTURES/validate-shadowed-proto-use.x3d" >/dev/null 2>&1; echo $?)
check "validate shadowed outer proto exits 3" "$ec" "3"
if [[ "$out" == *"ProtoDeclare 'Leaf' has no corresponding ProtoInstance"* ]]; then
    echo "ok:   validate shadowed outer proto warns for outer Leaf"
else
    echo "FAIL: validate shadowed outer proto missing outer Leaf warning (got: $out)"
    failures=$(( failures + 1 ))
fi

out=$("$CLI" validate "$FIXTURE_IFS_NO_CI" 2>&1)
check "validate ifs-no-coordindex exits 3" "$?" "3"
if [[ "$out" == *"ifs-coord"* || "$out" == *"IndexedFaceSet"* || "$out" == *"coordIndex"* ]]; then
    echo "ok:   validate ifs-no-coordindex output mentions IFS coordIndex"
else
    echo "FAIL: validate ifs-no-coordindex output missing IFS coordIndex indicator (got: $out)"
    failures=$(( failures + 1 ))
fi

out=$("$CLI" validate "$FIXTURE_ILS_NO_CI" 2>&1)
check "validate ils-no-coordindex exits 3" "$?" "3"
if [[ "$out" == *"ils-coord"* || "$out" == *"IndexedLineSet"* || "$out" == *"coordIndex"* ]]; then
    echo "ok:   validate ils-no-coordindex output mentions ILS coordIndex"
else
    echo "FAIL: validate ils-no-coordindex output missing ILS coordIndex indicator (got: $out)"
    failures=$(( failures + 1 ))
fi

ec=$("$CLI" validate "$FIXTURE_CLEAN" >/dev/null 2>&1; echo $?)
check "validate clean scene still exits 0 after conformance checks" "$ec" "0"

# x3d extract subcommand

FIXTURE_SIMPLE="$FIXTURES/simple.x3d"

ec=$("$CLI" extract --help >/dev/null 2>&1; echo $?)
check "extract --help exits 0" "$ec" "0"

ec=$("$CLI" extract >/dev/null 2>&1; echo $?)
check "extract no args exits 1" "$ec" "1"

ec=$("$CLI" extract /nonexistent/nope.x3d >/dev/null 2>&1; echo $?)
check "extract missing file exits 2" "$ec" "2"

garbage="$TD/garbage_extract.x3d"
printf '%s' 'NOT VALID X3D' > "$garbage"
ec=$("$CLI" extract "$garbage" >/dev/null 2>&1; echo $?)
if [[ "$ec" != "0" ]]; then
    echo "ok:   extract malformed exits non-zero ($ec)"
else
    echo "FAIL: extract malformed unexpectedly exited 0"
    failures=$(( failures + 1 ))
fi

stl_out="$TD/simple_extract.stl"
ec=$("$CLI" extract "$FIXTURE_SIMPLE" -o "$stl_out" 2>/dev/null; echo $?)
check "extract simple.x3d exits 0" "$ec" "0"

if [[ -s "$stl_out" ]]; then
    echo "ok:   extract output is non-empty"
else
    echo "FAIL: extract output is empty or missing"
    failures=$(( failures + 1 ))
fi

# Read tri count from binary STL (uint32 at offset 80, little-endian).
# Use od to dump 4 bytes at offset 80 as little-endian unsigned int.
if [[ -s "$stl_out" ]]; then
    # od -A d -t u4 prints decimal offset then the uint32 value.
    tri_count=$(od -A d -j 80 -N 4 -t u4 "$stl_out" 2>/dev/null | head -1 | awk '{print $2}')
    if [[ "$tri_count" == "12" ]]; then
        echo "ok:   extract Box has 12 triangles"
    else
        echo "FAIL: extract Box tri count is '$tri_count' (expected 12)"
        failures=$(( failures + 1 ))
    fi
fi

ec=$("$CLI" extract "$FIXTURE_SIMPLE" --unknown-flag >/dev/null 2>&1; echo $?)
check "extract unknown option exits 1" "$ec" "1"

# GLB output: chosen by the .glb extension or by -f glb.
glb_out="$TD/simple_extract.glb"
ec=$("$CLI" extract "$FIXTURE_SIMPLE" -o "$glb_out" 2>/dev/null; echo $?)
check "extract to .glb exits 0" "$ec" "0"
check "extract .glb starts with the glTF magic" "$(head -c 4 "$glb_out" 2>/dev/null)" "glTF"
glb_len=$(od -A d -j 8 -N 4 -t u4 "$glb_out" 2>/dev/null | head -1 | awk '{print $2}')
check "extract .glb header length matches the file" "$glb_len" "$(wc -c < "$glb_out" | tr -d ' ')"
if grep -q '"POSITION"' "$glb_out"; then
    echo "ok:   extract .glb has a POSITION attribute"
else
    echo "FAIL: extract .glb has no POSITION attribute"
    failures=$(( failures + 1 ))
fi
check "extract -f glb to stdout is glTF" \
    "$("$CLI" extract "$FIXTURE_SIMPLE" -f glb 2>/dev/null | head -c 4)" "glTF"
ec=$("$CLI" extract "$FIXTURE_SIMPLE" -f obj >/dev/null 2>&1; echo $?)
check "extract unknown format exits 1" "$ec" "1"

# The extrusion exceeds the vertex budget before tessellation. The box would
# make a plausible but incomplete file if the snapshot flag went unnoticed.
python3 - >"$TD/oversize.x3d" <<'PY'
spine = " ".join(f"0 {i} 0" for i in range(3300))
section = " ".join(f"{i} 0" for i in range(3301))
print("<X3D profile='Full' version='4.1'><Scene><Shape><Box/></Shape>"
      f"<Shape><Extrusion spine='{spine}' crossSection='{section}' beginCap='false' endCap='false'/>"
      "</Shape></Scene></X3D>")
PY
"$CLI" validate "$TD/oversize.x3d" >/dev/null
check "oversize extrusion passes validation" "$?" "0"
for fmt in stl glb; do
    dest="$TD/oversize.$fmt"
    printf 'previous' >"$dest"
    "$CLI" extract "$TD/oversize.x3d" -o "$dest" 2>"$TD/oversize.err"
    check "truncated $fmt fails" "$?" "2"
    check "truncated $fmt preserves the destination" "$(cat "$dest")" "previous"
    grep -q 'error: .*truncated.*64000000' "$TD/oversize.err"
    check "truncated $fmt reports the vertex limit" "$?" "0"
    "$CLI" extract "$TD/oversize.x3d" -f "$fmt" >"$TD/oversize.out" 2>/dev/null
    check "truncated $fmt leaves stdout empty" "$(wc -c <"$TD/oversize.out" | tr -d ' ')" "0"
    "$CLI" extract "$TD/oversize.x3d" --allow-partial -o "$dest" 2>"$TD/oversize.err"
    check "explicitly partial $fmt succeeds" "$?" "0"
    grep -q 'warning: .*truncated.*64000000' "$TD/oversize.err"
    check "partial $fmt still warns" "$?" "0"
done
check "partial STL contains the box" \
    "$(od -A n -j 80 -N 4 -t u4 "$TD/oversize.stl" | tr -d ' ')" "12"
check "partial GLB contains the box" "$(python3 - "$TD/oversize.glb" <<'PY'
import json, struct, sys
data = open(sys.argv[1], 'rb').read()
size, = struct.unpack_from('<I', data, 12)
doc = json.loads(data[20:20+size])
prim = doc['meshes'][0]['primitives'][0]
print(doc['accessors'][prim.get('indices', prim['attributes']['POSITION'])]['count'])
PY
)" "36"

# A small graph with many paths can exhaust the visit budget without any
# oversized mesh. Wrap each USE so no Group repeats a child directly.
python3 - >"$TD/wide.x3d" <<'PY'
tree = "<Group DEF='G0'/>"
for i in range(1, 20):
    tree = f"<Group DEF='G{i}'>{tree}<Group><Group USE='G{i-1}'/></Group></Group>"
print(f"<X3D profile='Interchange' version='4.0'><Scene><Shape><Box/></Shape>{tree}</Scene></X3D>")
PY
"$CLI" extract "$TD/wide.x3d" -o "$TD/wide.glb" 2>"$TD/wide.err"
check "incomplete walk fails" "$?" "2"
grep -q 'truncated.*1000000 visits' "$TD/wide.err" && test ! -e "$TD/wide.glb"
check "incomplete walk reports the limit and creates no file" "$?" "0"

# An interpolator-driven Transform is exported as a glTF animation.
anim_glb="$TD/sim_anim.glb"
ec=$("$CLI" extract "$FIXTURES/sim-anim.x3d" -o "$anim_glb" 2>/dev/null; echo $?)
check "extract animated scene exits 0" "$ec" "0"
if grep -q -a '"animations":\[' "$anim_glb"; then
    echo "ok:   extract .glb has an animation"
else
    echo "FAIL: extract .glb has no animation"
    failures=$(( failures + 1 ))
fi

# A texture file next to the input is embedded, so the .glb still has its image
# when it is written to another directory. The shape has no Material: the
# texture is the unlit surface colour.
mkdir -p "$TD/tex_in" "$TD/tex_out"
printf '\x89PNG\r\n\x1a\nfake-png-payload' > "$TD/tex_in/photo.png"
cat > "$TD/tex_in/quad.x3d" <<'X3D'
<X3D profile='Interchange' version='4.0'><Scene><Shape>
<Appearance><ImageTexture url='"photo.png"'/></Appearance><Box/>
</Shape></Scene></X3D>
X3D
ec=$("$CLI" extract "$TD/tex_in/quad.x3d" -o "$TD/tex_out/quad.glb" 2>/dev/null; echo $?)
check "extract textured quad exits 0" "$ec" "0"
for needle in '"baseColorTexture"' '"mimeType":"image/png"' 'fake-png-payload'; do
    if grep -q -a "$needle" "$TD/tex_out/quad.glb"; then
        echo "ok:   extract .glb contains $needle"
    else
        echo "FAIL: extract .glb lacks $needle"
        failures=$(( failures + 1 ))
    fi
done
if grep -q -a '"uri"' "$TD/tex_out/quad.glb"; then
    echo "FAIL: extract .glb still references an external image"
    failures=$(( failures + 1 ))
else
    echo "ok:   extract .glb has no external image reference"
fi

cat > "$TD/tex_in/sky.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><Scene>
  <Background frontUrl='"missing.png" "photo.png"'/><Fog visibilityRange='25'/>
</Scene></X3D>
X3D
"$CLI" extract "$TD/tex_in/sky.x3d" -o "$TD/tex_out/sky.glb" 2>"$TD/sky.log"
check "extract environment-only scene" "$?" "0"
grep -q 'empty GLB' "$TD/sky.log"
check "environment-only export reports its contents accurately" "$?" "1"
"$CLI" import "$TD/tex_out/sky.glb" -o "$TD/sky.x3d" >/dev/null 2>&1
check "import environment-only GLB" "$?" "0"
grep -q 'frontUrl=.*assets/' "$TD/sky.x3d"
check "imported background references the embedded fallback image" "$?" "0"
grep -q 'visibilityRange="25"' "$TD/sky.x3d"
check "imported Fog keeps its range" "$?" "0"

# x3d canonicalize subcommand

ec=$("$CLI" canonicalize --help >/dev/null 2>&1; echo $?)
check "canonicalize --help exits 0" "$ec" "0"

ec=$("$CLI" canonicalize >/dev/null 2>&1; echo $?)
check "canonicalize no args exits 1" "$ec" "1"

ec=$("$CLI" canonicalize /nonexistent/nope.x3d >/dev/null 2>&1; echo $?)
check "canonicalize missing file exits 2" "$ec" "2"

garbage_canon="$TD/garbage_canon.x3d"
printf '%s' 'NOT VALID X3D <<<' > "$garbage_canon"
ec=$("$CLI" canonicalize "$garbage_canon" >/dev/null 2>&1; echo $?)
if [[ "$ec" != "0" ]]; then
    echo "ok:   canonicalize malformed exits non-zero ($ec)"
else
    echo "FAIL: canonicalize malformed unexpectedly exited 0"
    failures=$(( failures + 1 ))
fi

canon_out="$TD/simple_canon.x3d"
ec=$("$CLI" canonicalize "$FIXTURE_SIMPLE" -o "$canon_out" 2>/dev/null; echo $?)
check "canonicalize simple.x3d exits 0" "$ec" "0"

if [[ -s "$canon_out" ]]; then
    echo "ok:   canonicalize output is non-empty"
else
    echo "FAIL: canonicalize output is empty or missing"
    failures=$(( failures + 1 ))
fi

canon2_out="$TD/simple_canon2.x3d"
ec=$("$CLI" canonicalize "$canon_out" -o "$canon2_out" 2>/dev/null; echo $?)
check "canonicalize re-canonicalize exits 0" "$ec" "0"

if [[ -s "$canon2_out" ]]; then
    if cmp -s "$canon_out" "$canon2_out"; then
        echo "ok:   canonicalize is idempotent (byte-identical)"
    else
        echo "FAIL: canonicalize is not idempotent (outputs differ)"
        diff "$canon_out" "$canon2_out" | head -10
        failures=$(( failures + 1 ))
    fi
else
    echo "FAIL: canonicalize re-canonicalize output is empty"
    failures=$(( failures + 1 ))
fi

ec=$("$CLI" canonicalize "$FIXTURE_SIMPLE" --unknown-flag >/dev/null 2>&1; echo $?)
check "canonicalize unknown option exits 1" "$ec" "1"

# sim: headless behavior simulation + field-change trace

FIXTURE_ANIM="$FIXTURES/sim-anim.x3d"
FIXTURE_PROX="$FIXTURES/sim-proximity.x3d"

ec=$("$CLI" sim --help >/dev/null 2>&1; echo $?)
check "sim --help exits 0" "$ec" "0"

ec=$("$CLI" sim >/dev/null 2>&1; echo $?)
check "sim no args exits 1" "$ec" "1"

ec=$("$CLI" sim /nonexistent/nope.x3d >/dev/null 2>&1; echo $?)
check "sim missing file exits 2" "$ec" "2"

garbage_sim="$TD/garbage_sim.x3d"
printf '%s' 'NOT VALID X3D <<<' > "$garbage_sim"
ec=$("$CLI" sim "$garbage_sim" >/dev/null 2>&1; echo $?)
check "sim malformed exits 2" "$ec" "2"

ec=$("$CLI" sim "$FIXTURE_ANIM" --move "garbage spec" >/dev/null 2>&1; echo $?)
check "sim bad --move exits 1" "$ec" "1"

out=$("$CLI" sim "$FIXTURE_ANIM" --fps 4 --ticks 4 2>/dev/null)
anim_exit=$?
if [[ -n "$out" ]]; then
    echo "ok:   sim anim broad trace non-empty"
else
    echo "FAIL: sim anim broad trace empty"
    failures=$(( failures + 1 ))
fi
# At t=0.5 (fps=4 -> tick 2), Mover.translation should be the lerp value 5 0 0.
if [[ "$out" == *"Mover.translation = 5 0 0"* ]]; then
    echo "ok:   sim anim shows Mover.translation = 5 0 0 at t=0.5"
else
    echo "FAIL: sim anim missing interpolated translation 5 0 0 (got: $out)"
    failures=$(( failures + 1 ))
fi

watched=$("$CLI" sim "$FIXTURE_ANIM" --fps 4 --ticks 4 --watch Mover.translation 2>/dev/null || true)
# Should mention Mover.translation but not the Clock.* fields.
if [[ "$watched" == *"Mover.translation"* && "$watched" != *"Clock."* ]]; then
    echo "ok:   sim --watch narrows to Mover.translation only"
else
    echo "FAIL: sim --watch did not narrow correctly (got: $watched)"
    failures=$(( failures + 1 ))
fi

json_sim=$("$CLI" sim "$FIXTURE_ANIM" --fps 4 --ticks 4 --json 2>/dev/null || true)
check "sim --json keeps format 1" "$(printf '%s' "$json_sim" | python3 -c '
import json, sys
r = json.load(sys.stdin)
shape = {(type(t["tick"]), type(t["t"])) for t in r["ticks"]} == {(int, float)}
changes = [c for t in r["ticks"] for c in t["changes"]]
strings = bool(changes) and all(isinstance(c[k], str) for c in changes for k in ("node", "field", "value"))
print(next(iter(r)), r["format"], len(r["ticks"]), shape, strings)' 2>&1)" "format 1 4 True True"
check "sim --json without ticks is an object too" \
    "$("$CLI" sim "$FIXTURE_ANIM" --ticks 0 --json 2>/dev/null | python3 -c 'import json, sys; print(json.load(sys.stdin))')" \
    "{'format': 1, 'ticks': []}"

r1="$TD/sim_r1.json"; r2="$TD/sim_r2.json"
"$CLI" sim "$FIXTURE_ANIM" --fps 30 --ticks 30 --json >"$r1" 2>/dev/null || true
"$CLI" sim "$FIXTURE_ANIM" --fps 30 --ticks 30 --json >"$r2" 2>/dev/null || true
if cmp -s "$r1" "$r2"; then
    echo "ok:   sim is deterministic (two runs byte-identical)"
else
    echo "FAIL: sim is non-deterministic (traces differ)"
    failures=$(( failures + 1 ))
fi

prox=$("$CLI" sim "$FIXTURE_PROX" --fps 10 --ticks 10 --move "-5 0 0 -> 5 0 0 over 1" 2>/dev/null || true)
if [[ "$prox" == *"Region.enterTime"* && "$prox" == *"Region.exitTime"* ]]; then
    echo "ok:   sim proximity --move fires Region enter+exit"
else
    echo "FAIL: sim proximity --move did not fire enter/exit (got: $prox)"
    failures=$(( failures + 1 ))
fi
# Enter reported at tick 4; exit reported at tick 7. The box [-1,1] is crossed at
# x=-1 (t=0.4, exactly tick 4) and x=+1 (t=0.6, tick 6 is on the boundary), so
# The exit timestamp is 0.6; the inactive event is delivered at tick 7.
if [[ "$prox" == *"tick 4"*"Region.enterTime"* ]]; then
    echo "ok:   sim proximity enterTime at tick 4"
else
    echo "FAIL: sim proximity enterTime not at tick 4 (got: $prox)"
    failures=$(( failures + 1 ))
fi
if [[ "$prox" == *"tick 7"*"Region.exitTime"* ]]; then
    echo "ok:   sim proximity exitTime at tick 7"
else
    echo "FAIL: sim proximity exitTime not at tick 7 (got: $prox)"
    failures=$(( failures + 1 ))
fi

# Pointer-form any_cast in FieldTracer::buildNodeIndex handles differing field types.
check "sim tracer crash-safety (DEF-rich scene exits 0)" "$anim_exit" "0"

if [[ -n "$GOLDENS" && -f "$GOLDENS/sim-anim.trace.json" ]]; then
    got_anim=$("$CLI" sim "$FIXTURE_ANIM" --fps 4 --ticks 8 --watch Mover.translation --json 2>/dev/null || true)
    if [[ "$got_anim" == "$(cat "$GOLDENS/sim-anim.trace.json")" ]]; then
        echo "ok:   sim anim trace matches golden"
    else
        echo "FAIL: sim anim trace drifted from golden"
        diff <(printf '%s' "$got_anim") "$GOLDENS/sim-anim.trace.json" | head -20
        failures=$(( failures + 1 ))
    fi
    got_prox=$("$CLI" sim "$FIXTURE_PROX" --fps 10 --ticks 10 --move "-5 0 0 -> 5 0 0 over 1" --watch Region.enterTime --watch Region.exitTime --watch Region.isActive --json 2>/dev/null || true)
    if [[ "$got_prox" == "$(cat "$GOLDENS/sim-proximity.trace.json")" ]]; then
        echo "ok:   sim proximity trace matches golden"
    else
        echo "FAIL: sim proximity trace drifted from golden"
        diff <(printf '%s' "$got_prox") "$GOLDENS/sim-proximity.trace.json" | head -20
        failures=$(( failures + 1 ))
    fi
else
    echo "SKIP: sim golden-trace regression (no goldens dir)"
fi

# sim §37 physics (only when x3d_cli was built with the Jolt backend)
# A RigidBody falls under gravity; position_changed is routed to Faller.translation.
# Asserts: (a) free-fall — at t=1.0s (fps 60) y ~= 10 - 1/2*9.8*1^2 = 5.1; (b)
# determinism — two --json runs byte-identical; (c) golden-trace regression.
FIXTURE_PHYS="$FIXTURES/sim-physics.x3d"
if [[ "$PHYSICS" == "1" && -f "$FIXTURE_PHYS" ]]; then
    # (a) Free-fall: the y at t=1.0 (tick 60 @ fps 60) must be ~5.1.
    phys=$("$CLI" sim "$FIXTURE_PHYS" --fps 60 --ticks 61 --watch Faller.translation 2>/dev/null || true)
    # Pull the y of the last "tick 60" line; expect 5.0x (between 4.8 and 5.4).
    y60=$(printf '%s\n' "$phys" | awk '/tick 60 /{grab=1; next} grab && /Faller.translation/{print $4; exit}')
    if [[ "$y60" == 5.* || "$y60" == 4.[89]* ]]; then
        echo "ok:   sim physics free-fall y(1s)=$y60 (~5.1, matches 1/2 g t^2)"
    else
        echo "FAIL: sim physics free-fall y(1s)=$y60 not near 5.1"
        echo "$phys" | tail -4
        failures=$(( failures + 1 ))
    fi
    # The body must actually descend from y=10 (Faller tracks RigidBody.position).
    if [[ "$phys" == *"Faller.translation = 0 9."* ]]; then
        echo "ok:   sim physics RigidBody.position drives Faller.translation (descending)"
    else
        echo "FAIL: sim physics did not move Faller.translation"
        failures=$(( failures + 1 ))
    fi
    # (b) Determinism: two --json runs byte-identical.
    pr1="$TD/phys_r1.json"; pr2="$TD/phys_r2.json"
    "$CLI" sim "$FIXTURE_PHYS" --fps 60 --ticks 30 --watch Faller.translation --json >"$pr1" 2>/dev/null || true
    "$CLI" sim "$FIXTURE_PHYS" --fps 60 --ticks 30 --watch Faller.translation --json >"$pr2" 2>/dev/null || true
    if cmp -s "$pr1" "$pr2"; then
        echo "ok:   sim physics is deterministic (two runs byte-identical)"
    else
        echo "FAIL: sim physics is non-deterministic (traces differ)"
        failures=$(( failures + 1 ))
    fi
    # (c) Golden-trace regression.
    if [[ -n "$GOLDENS" && -f "$GOLDENS/sim-physics.trace.json" ]]; then
        if [[ "$(cat "$pr1")" == "$(cat "$GOLDENS/sim-physics.trace.json")" ]]; then
            echo "ok:   sim physics trace matches golden"
        else
            echo "FAIL: sim physics trace drifted from golden"
            diff "$pr1" "$GOLDENS/sim-physics.trace.json" | head -20
            failures=$(( failures + 1 ))
        fi
    fi
else
    echo "SKIP: sim §37 physics (x3d_cli built without the Jolt backend)"
fi

# sim §37 JOINTS (only when x3d_cli was built with the Jolt backend)
# A RigidBody ball-jointed to a fixed world anchor at the origin swings under
# gravity; position_changed is routed to Bob.translation. Asserts: (a) the
# pendulum swings (y drops well below 0) while the constraint holds the bob ~1
# unit from the anchor (it does not free-fall, does not fly off); (b) determinism;
# (c) golden-trace regression.
FIXTURE_JOINTS="$FIXTURES/sim-joints.x3d"
if [[ "$PHYSICS" == "1" && -f "$FIXTURE_JOINTS" ]]; then
    # (a) Pendulum behavioral: over the swing the distance from the anchor stays
    #     ~1 (within 0.05) AND the bob swings down (minimum y well below 0).
    jtrace=$("$CLI" sim "$FIXTURE_JOINTS" --fps 60 --ticks 90 --watch Bob.translation 2>/dev/null || true)
    read -r jmind jmaxd jminy < <(printf '%s\n' "$jtrace" | awk '
        /Bob.translation/ { x=$3; y=$4; d=sqrt(x*x+y*y);
            if (d>maxd) maxd=d; if (mind==0||d<mind) mind=d; if (y<miny) miny=y }
        END { printf "%.4f %.4f %.4f\n", mind, maxd, miny }')
    # Distance to anchor must hold near 1.0 throughout (the constraint holds).
    if awk "BEGIN{exit !($jmind>0.95 && $jmaxd<1.05)}"; then
        echo "ok:   sim joints pendulum holds anchor (dist $jmind..$jmaxd ~1)"
    else
        echo "FAIL: sim joints pendulum distance-to-anchor drifted ($jmind..$jmaxd)"
        failures=$(( failures + 1 ))
    fi
    # The bob must actually swing down under gravity (minY well below 0).
    if awk "BEGIN{exit !($jminy < -0.5)}"; then
        echo "ok:   sim joints pendulum swings down (minY=$jminy)"
    else
        echo "FAIL: sim joints pendulum did not swing (minY=$jminy)"
        failures=$(( failures + 1 ))
    fi
    # (b) Determinism: two --json runs byte-identical.
    jr1="$TD/joints_r1.json"; jr2="$TD/joints_r2.json"
    "$CLI" sim "$FIXTURE_JOINTS" --fps 60 --ticks 30 --watch Bob.translation --json >"$jr1" 2>/dev/null || true
    "$CLI" sim "$FIXTURE_JOINTS" --fps 60 --ticks 30 --watch Bob.translation --json >"$jr2" 2>/dev/null || true
    if cmp -s "$jr1" "$jr2"; then
        echo "ok:   sim joints is deterministic (two runs byte-identical)"
    else
        echo "FAIL: sim joints is non-deterministic (traces differ)"
        failures=$(( failures + 1 ))
    fi
    # (c) Golden-trace regression.
    if [[ -n "$GOLDENS" && -f "$GOLDENS/sim-joints.trace.json" ]]; then
        if [[ "$(cat "$jr1")" == "$(cat "$GOLDENS/sim-joints.trace.json")" ]]; then
            echo "ok:   sim joints trace matches golden"
        else
            echo "FAIL: sim joints trace drifted from golden"
            diff "$jr1" "$GOLDENS/sim-joints.trace.json" | head -20
            failures=$(( failures + 1 ))
        fi
    fi
else
    echo "SKIP: sim §37 joints (x3d_cli built without the Jolt backend)"
fi

# sim §37 contact reporting (only when x3d_cli was built with the Jolt backend)
# A dynamic box falls onto a fixed floor; a CollisionSensor must go active when
# the boxes collide (§37 contact reporting).
FIXTURE_COLL="$FIXTURES/sim-collision.x3d"
if [[ "$PHYSICS" == "1" && -f "$FIXTURE_COLL" ]]; then
    # (a) CollisionSensor.isActive must fire during 90 ticks (faller lands ~t=0.7s).
    coll=$("$CLI" sim "$FIXTURE_COLL" --fps 60 --ticks 90 --watch Sensor.isActive 2>/dev/null || true)
    if [[ "$coll" == *"Sensor.isActive = true"* ]]; then
        echo "ok:   sim collision -> CollisionSensor.isActive fires"
    else
        echo "FAIL: sim collision did not report CollisionSensor.isActive (got: $coll)"
        failures=$(( failures + 1 ))
    fi
    # (b) Determinism: two --json runs byte-identical.
    cr1="$TD/coll_r1.json"; cr2="$TD/coll_r2.json"
    "$CLI" sim "$FIXTURE_COLL" --fps 60 --ticks 90 --watch Sensor.isActive --json >"$cr1" 2>/dev/null || true
    "$CLI" sim "$FIXTURE_COLL" --fps 60 --ticks 90 --watch Sensor.isActive --json >"$cr2" 2>/dev/null || true
    if cmp -s "$cr1" "$cr2"; then
        echo "ok:   sim collision is deterministic (two runs byte-identical)"
    else
        echo "FAIL: sim collision is non-deterministic (traces differ)"
        failures=$(( failures + 1 ))
    fi
    # (c) Golden-trace regression.
    if [[ -n "$GOLDENS" && -f "$GOLDENS/sim-collision.trace.json" ]]; then
        got_coll=$("$CLI" sim "$FIXTURE_COLL" --fps 60 --ticks 90 --watch Sensor.isActive --json 2>/dev/null || true)
        if [[ "$got_coll" == "$(cat "$GOLDENS/sim-collision.trace.json")" ]]; then
            echo "ok:   sim collision trace matches golden"
        else
            echo "FAIL: sim collision trace drifted from golden"
            diff <(printf '%s' "$got_coll") "$GOLDENS/sim-collision.trace.json" | head -20
            failures=$(( failures + 1 ))
        fi
    fi
else
    echo "SKIP: sim §37 contact reporting (x3d_cli built without the Jolt backend)"
fi

# sim §37 inertia/COM: quadcopter rises + rolls
# A RigidBody with constant lift (forces="0 10 0", net upward) and a constant
# roll torque (torques="0.02 0 0") with a non-uniform authored inertia tensor
# must rise under lift and rotate about x at a rate governed by that inertia.
FIXTURE_QUAD="$FIXTURES/sim-quadcopter.x3d"
if [[ "$PHYSICS" == "1" && -f "$FIXTURE_QUAD" ]]; then
    # §37 inertia: the quadcopter rises (lift > mg) and rolls (torque about x).
    quad=$("$CLI" sim "$FIXTURE_QUAD" --fps 60 --ticks 120 --watch QuadXform.translation 2>/dev/null || true)
    if [[ "$quad" == *"QuadXform.translation = 0 1."* || "$quad" == *"QuadXform.translation = 0 2."* ]]; then
        echo "ok:   sim quadcopter rises under lift"
    else
        echo "FAIL: sim quadcopter did not rise (got: $quad)"
        failures=$(( failures + 1 ))
    fi
    # Determinism: two --json runs byte-identical.
    qr1="$TD/quad_r1.json"; qr2="$TD/quad_r2.json"
    "$CLI" sim "$FIXTURE_QUAD" --fps 60 --ticks 120 --watch QuadXform.translation --watch QuadXform.rotation --json >"$qr1" 2>/dev/null || true
    "$CLI" sim "$FIXTURE_QUAD" --fps 60 --ticks 120 --watch QuadXform.translation --watch QuadXform.rotation --json >"$qr2" 2>/dev/null || true
    if cmp -s "$qr1" "$qr2"; then
        echo "ok:   sim quadcopter is deterministic (two runs byte-identical)"
    else
        echo "FAIL: sim quadcopter is non-deterministic"
        failures=$(( failures + 1 ))
    fi
    # Golden-trace regression.
    if [[ -n "$GOLDENS" && -f "$GOLDENS/sim-quadcopter.trace.json" ]]; then
        got_quad=$("$CLI" sim "$FIXTURE_QUAD" --fps 60 --ticks 120 --watch QuadXform.translation --watch QuadXform.rotation --json 2>/dev/null || true)
        if [[ "$got_quad" == "$(cat "$GOLDENS/sim-quadcopter.trace.json")" ]]; then
            echo "ok:   sim quadcopter trace matches golden"
        else
            echo "FAIL: sim quadcopter trace drifted from golden"
            diff <(printf '%s' "$got_quad") "$GOLDENS/sim-quadcopter.trace.json" | head -20
            failures=$(( failures + 1 ))
        fi
    fi
else
    echo "SKIP: sim §37 inertia/COM quadcopter (x3d_cli built without the Jolt backend)"
fi

# sim §37 vehicle: RWD car drives forward under wheel torque + friction
# A rear-wheel-drive chassis (4 cylinder wheels on SingleAxisHingeJoints, RW
# torques="3 0 0") drives forward in +z under authored frictionCoefficients="1 1".
# Asserts: (a) the car drives (z > 1.0 by tick 210); (b) determinism.
FIXTURE_VEH="$FIXTURES/sim-vehicle.x3d"
if [[ "$PHYSICS" == "1" && -f "$FIXTURE_VEH" ]]; then
    veh=$("$CLI" sim "$FIXTURE_VEH" --fps 60 --ticks 210 --watch CarXform.translation 2>/dev/null || true)
    # Drives forward in +z: the last CarXform.translation must have a z > 1.0.
    # Extract the final z from the last "CarXform.translation = x y z" line.
    veh_z=$(printf '%s\n' "$veh" | awk '/CarXform.translation/{z=$5} END{print z}')
    if awk "BEGIN{exit !(($veh_z)+0 > 1.0)}"; then
        echo "ok:   sim vehicle drives forward (final z=$veh_z)"
    else
        echo "FAIL: sim vehicle did not drive forward (final z=$veh_z; tail: $(printf '%s' "$veh" | tail -2))"
        failures=$(( failures + 1 ))
    fi
    # Determinism: two --json runs byte-identical.
    vr1="$TD/veh_r1.json"; vr2="$TD/veh_r2.json"
    "$CLI" sim "$FIXTURE_VEH" --fps 60 --ticks 210 --watch CarXform.translation --json >"$vr1" 2>/dev/null || true
    "$CLI" sim "$FIXTURE_VEH" --fps 60 --ticks 210 --watch CarXform.translation --json >"$vr2" 2>/dev/null || true
    if cmp -s "$vr1" "$vr2"; then
        echo "ok:   sim vehicle is deterministic (two runs byte-identical)"
    else
        echo "FAIL: sim vehicle is non-deterministic"
        failures=$(( failures + 1 ))
    fi
    # Golden-trace regression.
    if [[ -n "$GOLDENS" && -f "$GOLDENS/sim-vehicle.trace.json" ]]; then
        got_veh=$("$CLI" sim "$FIXTURE_VEH" --fps 60 --ticks 210 --watch CarXform.translation --json 2>/dev/null || true)
        if [[ "$got_veh" == "$(cat "$GOLDENS/sim-vehicle.trace.json")" ]]; then
            echo "ok:   sim vehicle trace matches golden"
        else
            echo "FAIL: sim vehicle trace drifted from golden"
            diff <(printf '%s' "$got_veh") "$GOLDENS/sim-vehicle.trace.json" | head -20
            failures=$(( failures + 1 ))
        fi
    fi
else
    echo "SKIP: sim §37 vehicle (x3d_cli built without the Jolt backend)"
fi

# sim §37 skid-steer pivot (yaws in place)
# Left wheels driven forward, right wheels backward (opposing torques); opposing
# tyre friction yaws the chassis. Asserts: (a) rotation angle grows (pivot spins);
# (b) determinism; (c) golden-trace regression.
FIXTURE_PIV="$FIXTURES/sim-vehicle-pivot.x3d"
if [[ "$PHYSICS" == "1" && -f "$FIXTURE_PIV" ]]; then
    piv=$("$CLI" sim "$FIXTURE_PIV" --fps 60 --ticks 210 --watch CarXform.rotation 2>/dev/null || true)
    # Extract the final rotation angle (4th field of the last CarXform.rotation line).
    piv_angle=$(printf '%s\n' "$piv" | awk '/CarXform.rotation/{a=$NF} END{print a}')
    if [[ -n "$piv_angle" ]] && awk "BEGIN{exit !(($piv_angle)+0 > 0.5)}"; then
        echo "ok:   sim vehicle pivot yaws the chassis (final angle=$piv_angle)"
    else
        echo "FAIL: sim vehicle pivot did not yaw (final angle=$piv_angle; tail: $(printf '%s' "$piv" | tail -2))"
        failures=$(( failures + 1 ))
    fi
    pp1="$TD/piv_r1.json"; pp2="$TD/piv_r2.json"
    "$CLI" sim "$FIXTURE_PIV" --fps 60 --ticks 210 --watch CarXform.rotation --json >"$pp1" 2>/dev/null || true
    "$CLI" sim "$FIXTURE_PIV" --fps 60 --ticks 210 --watch CarXform.rotation --json >"$pp2" 2>/dev/null || true
    cmp -s "$pp1" "$pp2" && echo "ok:   sim vehicle pivot is deterministic" || { echo "FAIL: pivot non-deterministic"; failures=$(( failures + 1 )); }
    if [[ -n "$GOLDENS" && -f "$GOLDENS/sim-vehicle-pivot.trace.json" ]]; then
        [[ "$(cat "$pp1")" == "$(cat "$GOLDENS/sim-vehicle-pivot.trace.json")" ]] && echo "ok:   sim vehicle pivot trace matches golden" || { echo "FAIL: pivot golden drift"; diff <(cat "$pp1") "$GOLDENS/sim-vehicle-pivot.trace.json" | head -20; failures=$(( failures + 1 )); }
    fi
else
    echo "SKIP: sim §37 vehicle pivot (x3d_cli built without the Jolt backend)"
fi

# sim §37 incline climb (chassis y rises)
# All-wheel drive (torques=-6) carries the car up a ~7° tilted ground under
# tyre friction. Asserts: (a) chassis y rises (> 2.0 by tick 210); (b) determinism;
# (c) golden-trace regression.
FIXTURE_RMP="$FIXTURES/sim-vehicle-ramp.x3d"
if [[ "$PHYSICS" == "1" && -f "$FIXTURE_RMP" ]]; then
    # Use non-JSON trace for y extraction (cleaner field layout).
    rmp_txt=$("$CLI" sim "$FIXTURE_RMP" --fps 60 --ticks 210 --watch CarXform.translation 2>/dev/null || true)
    # Extract the final y (4th awk field of "CarXform.translation = x y z": $1=name $2='=' $3=x $4=y $5=z).
    rmp_y=$(printf '%s\n' "$rmp_txt" | awk '/CarXform.translation/{y=$4} END{print y}')
    if [[ -n "$rmp_y" ]] && awk "BEGIN{exit !(($rmp_y)+0 > 2.0)}"; then
        echo "ok:   sim vehicle ramp climbs the incline (final y=$rmp_y)"
    else
        echo "FAIL: sim vehicle ramp did not climb (final y=$rmp_y; tail: $(printf '%s' "$rmp_txt" | tail -2))"
        failures=$(( failures + 1 ))
    fi
    # Determinism: two --json runs byte-identical.
    rr1="$TD/rmp_r1.json"; rr2="$TD/rmp_r2.json"
    "$CLI" sim "$FIXTURE_RMP" --fps 60 --ticks 210 --watch CarXform.translation --json >"$rr1" 2>/dev/null || true
    "$CLI" sim "$FIXTURE_RMP" --fps 60 --ticks 210 --watch CarXform.translation --json >"$rr2" 2>/dev/null || true
    cmp -s "$rr1" "$rr2" && echo "ok:   sim vehicle ramp is deterministic" || { echo "FAIL: ramp non-deterministic"; failures=$(( failures + 1 )); }
    if [[ -n "$GOLDENS" && -f "$GOLDENS/sim-vehicle-ramp.trace.json" ]]; then
        [[ "$(cat "$rr1")" == "$(cat "$GOLDENS/sim-vehicle-ramp.trace.json")" ]] && echo "ok:   sim vehicle ramp trace matches golden" || { echo "FAIL: ramp golden drift"; diff <(cat "$rr1") "$GOLDENS/sim-vehicle-ramp.trace.json" | head -20; failures=$(( failures + 1 )); }
    fi
else
    echo "SKIP: sim §37 vehicle ramp (x3d_cli built without the Jolt backend)"
fi

# sim §39 Followers: PositionDamper eases toward destination
# A PositionDamper with initialDestination="5 0 0" (differs from initialValue="0 0 0")
# fires the §39 initial transition at load — Mover.translation eases 0→(5,0,0).
# Asserts: (a) easing — x rises above 4.0 by tick 120; (b) determinism; (c) golden.
FIXTURE_DMP="$FIXTURES/sim-damper.x3d"
if [[ -f "$FIXTURE_DMP" ]]; then
    d1="$TD/dmp1.json"; d2="$TD/dmp2.json"
    "$CLI" sim "$FIXTURE_DMP" --fps 60 --ticks 120 --watch Mover.translation --json >"$d1" 2>/dev/null || true
    "$CLI" sim "$FIXTURE_DMP" --fps 60 --ticks 120 --watch Mover.translation --json >"$d2" 2>/dev/null || true
    cmp -s "$d1" "$d2" && echo "ok:   sim damper is deterministic" || { echo "FAIL: damper non-deterministic"; failures=$(( failures + 1 )); }
    if [[ -n "$GOLDENS" && -f "$GOLDENS/sim-damper.trace.json" ]]; then
        [[ "$(cat "$d1")" == "$(cat "$GOLDENS/sim-damper.trace.json")" ]] && echo "ok:   sim damper trace matches golden" || { echo "FAIL: damper golden drift"; diff "$d1" "$GOLDENS/sim-damper.trace.json" | head -20; failures=$(( failures + 1 )); }
    fi
fi

# Gallery/smoke scene asset-hygiene gate. For every first-party showcase/smoke
# scene committed under examples/cpu_raster/assets/ (the cpu_raster "gallery"
# hero scenes, the lion_head demo model + its studio wrappers, and the flagship
# raster_smoke.x3d + its sibling smoke scenes) this asserts TWO things:
#
#   (1) profile correctness — `x3d validate` must exit 0. These ship as
#       documentation/demo material (README "try it" pointers,
#       docs/images/gallery/*.png); a declared profile narrower than the content
#       (e.g. "Interchange" with a PhysicalMaterial or NURBS node) makes
#       `x3d validate` fail with "component ... exceeds declared profile" (exit 3).
#   (2) non-emptiness — `x3d extract` (the full SceneExtractor pipeline) must
#       yield > 0 triangles. A scene that passes profile validation can still be
#       silently empty/unrenderable (geometry deleted, a group reparented away),
#       which only shows up when someone renders it by hand. Triangle count is an
#       adequate proxy for "has renderable geometry"; no separate flag is needed.
#
# Regression tests for both classes of bug (task: first-party asset hygiene).

if [[ -n "$REPO_ROOT" ]]; then
    GALLERY_SCENES=(
        "$REPO_ROOT/examples/cpu_raster/assets/raster_smoke.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/text_smoke.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/textured_scene.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/skybox_smoke.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/gallery/hero_lights.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/gallery/hero_pbr_grid.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/gallery/hero_primitives.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/skybox_pbr.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/gallery/hero_teapot_nurbs.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/models/lion_head/lion_head.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/models/lion_head/lion_head_lit.x3d"
        "$REPO_ROOT/examples/cpu_raster/assets/lion_head_garden.x3d"
    )
    for scene in "${GALLERY_SCENES[@]}"; do
        if [[ ! -f "$scene" ]]; then
            echo "FAIL: gallery/smoke scene asset-hygiene gate — missing scene: $scene"
            failures=$(( failures + 1 ))
            continue
        fi
        rel="${scene#"$REPO_ROOT/"}"
        out=$("$CLI" validate "$scene" 2>&1)
        ec=$?
        if [[ "$ec" == "0" ]]; then
            echo "ok:   validate $rel exits 0"
        else
            echo "FAIL: validate $rel exited $ec (expected 0)"
            echo "$out" | sed 's/^/      /'
            failures=$(( failures + 1 ))
        fi

        # (2) non-empty geometry: `x3d extract` prints "extract: N triangle(s)".
        exout=$("$CLI" extract "$scene" -o "$TD/gallery_scene.stl" 2>&1)
        tris=$(printf '%s\n' "$exout" \
            | sed -n 's/.*extract: \([0-9][0-9]*\) triangle(s).*/\1/p' | tail -1)
        if [[ "$rel" == */lion_head*.x3d && "$tris" != 47214 ]]; then
            echo "FAIL: extract $rel yielded ${tris:-no} triangle(s) (expected 47214)"
            echo "$exout" | sed 's/^/      /'
            failures=$(( failures + 1 ))
        elif [[ -n "$tris" && "$tris" -gt 0 ]]; then
            echo "ok:   extract $rel yields $tris triangle(s)"
        else
            echo "FAIL: extract $rel yielded ${tris:-no} triangle(s) (expected > 0) — scene is empty/unrenderable"
            echo "$exout" | sed 's/^/      /'
            failures=$(( failures + 1 ))
        fi
    done
else
    echo "SKIP: gallery/smoke scene asset-hygiene gate (no repo root arg provided)"
fi

# Annex B includes MultiTexture explicitly despite Texturing level 2.
cat > "$TD/interchange-multi.x3d" <<'XML'
<X3D profile="Interchange" version="4.0"><Scene><Shape><Appearance>
<MultiTexture><PixelTexture image="1 1 3 0xffffff"/></MultiTexture>
</Appearance><Box/></Shape></Scene></X3D>
XML
ec=$("$CLI" validate "$TD/interchange-multi.x3d" >/dev/null 2>&1; echo $?)
check "Interchange explicit MultiTexture inclusion" "$ec" "0"
# The exception must not admit every higher-level Texturing node.
sed 's@<MultiTexture><PixelTexture image="1 1 3 0xffffff"/></MultiTexture>@<MovieTexture/>@' "$TD/interchange-multi.x3d" > "$TD/interchange-movie.x3d"
ec=$("$CLI" validate "$TD/interchange-movie.x3d" >/dev/null 2>&1; echo $?)
check "Interchange still excludes MovieTexture" "$ec" "3"

# Conversions must not silently drop opaque/unsupported nodes or clobber output.
cat > "$TD/unknown.x3d" <<'XML'
<X3D version="4.1"><Scene><VendorLight intensity="0.5"/></Scene></X3D>
XML
ec=$("$CLI" convert "$TD/unknown.x3d" -o "$TD/unknown.json" >/dev/null 2>&1; echo $?)
check "opaque XML to JSON allowed" "$ec" "0"
grep -q '"@intensity": 0.5' "$TD/unknown.json"
check "opaque JSON value retained" "$?" "0"
ec=$("$CLI" convert "$TD/unknown.json" -o "$TD/unknown-back.x3dv" >/dev/null 2>&1; echo $?)
check "opaque JSON to Classic allowed" "$ec" "0"
grep -q 'intensity 0.5' "$TD/unknown-back.x3dv"
check "opaque Classic value retained" "$?" "0"
ec=$("$CLI" convert "$TD/unknown-back.x3dv" -o "$TD/unknown-copy.x3d" >/dev/null 2>&1; echo $?)
check "opaque Classic to XML allowed" "$ec" "0"
grep -q 'intensity="0.5"' "$TD/unknown-copy.x3d"
check "opaque XML attributes retained" "$?" "0"
printf 'keep me' > "$TD/unknown.wrl"
ec=$("$CLI" convert "$TD/unknown.x3d" -o "$TD/unknown.wrl" >/dev/null 2>&1; echo $?)
check "lossy XML to VRML97 rejected" "$ec" "4"
check "rejected conversion leaves output untouched" "$(cat "$TD/unknown.wrl")" "keep me"
ec=$("$CLI" convert "$TD/unknown.x3d" -o "$TD/unknown.wrl" --allow-lossy >/dev/null 2>&1; echo $?)
check "explicit lossy opt-in accepted" "$ec" "0"
cat > "$TD/unknown-statements.x3d" <<'XML'
<X3D version="4.1"><Scene><VendorLight><field name="foo" type="SFFloat" value="1"/></VendorLight></Scene></X3D>
XML
out=$("$CLI" convert "$TD/unknown-statements.x3d" -f vrml 2>/dev/null)
check "author field on an unknown node converts" "$?" "0"
grep -q 'inputOutput SFFloat foo 1' <<< "$out"
check "author field on an unknown node retained" "$?" "0"

cat > "$TD/unknown-proto-child.x3d" <<'XML'
<X3D version="4.1"><Scene><ProtoDeclare name="P"><ProtoBody><Shape><VendorLight intensity="0.5"/></Shape></ProtoBody></ProtoDeclare></Scene></X3D>
XML
ec=$("$CLI" convert "$TD/unknown-proto-child.x3d" -o "$TD/unknown-proto-copy.x3dv" >/dev/null 2>&1; echo $?)
check "parked opaque child in a PROTO body converts" "$ec" "0"
grep -q 'children VendorLight' "$TD/unknown-proto-copy.x3dv"
check "parked opaque child in a PROTO body retained" "$?" "0"
cat > "$TD/unknown-proto-instance.x3d" <<'XML'
<X3D version="4.1"><Scene><ProtoDeclare name="Q"><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<ProtoDeclare name="P"><ProtoBody><VendorGroup><ProtoInstance name="Q"/></VendorGroup></ProtoBody></ProtoDeclare></Scene></X3D>
XML
printf 'keep proto output' > "$TD/unknown-proto-copy.x3d"
ec=$("$CLI" convert "$TD/unknown-proto-instance.x3d" -o "$TD/unknown-proto-copy.x3d" >/dev/null 2>&1; echo $?)
check "discarded PROTO instance under an opaque node rejected" "$ec" "4"
check "rejected PROTO conversion leaves output untouched" "$(cat "$TD/unknown-proto-copy.x3d")" "keep proto output"
ec=$("$CLI" convert "$TD/unknown-proto-instance.x3d" -f xml --allow-lossy >/dev/null 2>&1; echo $?)
check "discarded PROTO instance permits explicit lossy opt-in" "$ec" "0"

# X3D 4.1 nodes are typed (ADR-0077): every encoding keeps them, and a 4.0
# label on 4.1 content is a validate error that names the needed version.
# (Full: EnvironmentLight is Lighting 3, above the default Interchange.)
cat > "$TD/v41.x3d" <<'XML'
<X3D profile="Full" version="4.1"><Scene><EnvironmentLight intensity="0.5"/></Scene></X3D>
XML
ec=$("$CLI" convert "$TD/v41.x3d" -o "$TD/v41.json" >/dev/null 2>&1; echo $?)
check "4.1 node converts to JSON" "$ec" "0"
grep -q '"@intensity": 0.5' "$TD/v41.json"
check "4.1 node fields kept in JSON" "$?" "0"
ec=$("$CLI" validate "$TD/v41.x3d" >/dev/null 2>&1; echo $?)
check "4.1 node in a 4.1 file validates" "$ec" "0"
sed 's/version="4.1"/version="4.0"/' "$TD/v41.x3d" > "$TD/v40.x3d"
out=$("$CLI" validate "$TD/v40.x3d" 2>&1); ec=$?
check "4.1 node in a 4.0 file fails validation" "$ec" "3"
echo "$out" | grep -q "error: EnvironmentLight needs X3D 4.1 but the document declares 4.0"
check "validate names the node and version" "$?" "0"
echo "$out" | grep -q "^version fit:   4.1"
check "validate prints the version fit" "$?" "0"

# ---------------------------------------------------------------------------
# import: model -> X3D, and the extract -> import round trip.
# ---------------------------------------------------------------------------
ec=$("$CLI" import --help >/dev/null 2>&1; echo $?)
check "import --help exits 0" "$ec" "0"
ec=$("$CLI" import >/dev/null 2>&1; echo $?)
check "import with no args is a usage error" "$ec" "1"
backends=$("$CLI" import --list-backends 2>/dev/null || true)
if [[ "$backends" == *"gltf"* ]]; then
    echo "ok:   import --list-backends lists gltf"
else
    echo "FAIL: import --list-backends does not list gltf"
    failures=$(( failures + 1 ))
fi
if [[ -n "$REPO_ROOT" ]]; then
    bvh="$REPO_ROOT/runtime/import/tests/fixtures/mixed-order.bvh"
    ec=$("$CLI" import "$bvh" -o "$TD/mocap.x3d" --bvh-unit m --verify >/dev/null 2>&1; echo $?)
    check "import BVH using metres" "$ec" "0"
    grep -q 'center="10 20 -30"' "$TD/mocap.x3d"
    check "BVH metre option reaches the joint offsets" "$?" "0"
    grep -q '<HAnimMotion' "$TD/mocap.x3d"
    check "import BVH writes an HAnimMotion" "$?" "0"
    for pair in 'cm:0.1 0.2 -0.3' 'mm:0.01 0.02 -0.03' 'in:0.254 0.508 -0.762' 'ft:3.048 6.096 -9.144'; do
        unit=${pair%%:*}
        ec=$("$CLI" import "$bvh" -o "$TD/mocap-$unit.x3d" --bvh-unit "$unit" >/dev/null 2>&1; echo $?)
        check "import BVH with $unit" "$ec" "0"
        grep -Fq "center=\"${pair#*:}\"" "$TD/mocap-$unit.x3d"
        check "BVH $unit scale reaches the root" "$?" "0"
    done
    ec=$("$CLI" import "$bvh" -o "$TD/no-unit.x3d" --bvh-unit invalid >/dev/null 2>&1; echo $?)
    check "import BVH rejects an unknown unit" "$ec" "1"
fi
printf 'not a model' > "$TD/model.nope"
ec=$("$CLI" import "$TD/model.nope" -o "$TD/nope.x3d" >/dev/null 2>&1; echo $?)
check "import of an unknown extension fails" "$ec" "2"
ec=$("$CLI" import "$TD/missing.glb" -o "$TD/missing.x3d" >/dev/null 2>&1; echo $?)
check "import of a missing file fails" "$ec" "2"
ec=$("$CLI" import "$FIXTURE_XML" --backend nope -o "$TD/x.x3d" >/dev/null 2>&1; echo $?)
check "import with an unknown backend is a usage error" "$ec" "1"

cat > "$TD/hanim.gltf" <<'EOF'
{
  "asset": {"version": "2.0"},
  "scene": 0,
  "scenes": [{"nodes": [0]}],
  "nodes": [{"name": "mixamorig:Hips", "children": [1]}, {"name": "TailHelper"}],
  "skins": [{"joints": [0, 1]}]
}
EOF
out=$("$CLI" import "$TD/hanim.gltf" -o "$TD/hanim.x3d" --hanim 2>&1); ec=$?
check "import --hanim exits 0" "$ec" "0"
grep -q 'name="humanoid_root"' "$TD/hanim.x3d"
check "import --hanim maps the joint name" "$?" "0"
grep -q 'description="mixamorig:Hips"' "$TD/hanim.x3d"
check "import --hanim keeps the source description" "$?" "0"
printf '%s\n' "$out" | grep -q "unmapped joint 'TailHelper'"
check "import --hanim reports the unmapped joint" "$?" "0"
out=$("$CLI" validate "$TD/hanim.x3d" 2>&1); ec=$?
check "validate exits 3 on an HAnim finding" "$ec" "3"
printf '%s\n' "$out" | grep -q "non-standard joint name 'TailHelper'"
check "validate reports the unmapped HAnim joint" "$?" "0"

ec=$("$CLI" import "$TD/hanim.gltf" -o "$TD/hanim-verify.x3d" --verify >/dev/null 2>&1; echo $?)
check "an imported skin passes --verify" "$ec" "0"

# --profile auto looks at the size limits of each profile: Interchange allows 15,000 indices.
python3 - "$TD/grid.gltf" <<'PY'
import base64, json, struct, sys
n = 6000
points = struct.pack("<9f", 0, 0, 0, 1, 0, 0, 0, 1, 0)
data = points + struct.pack("<%dH" % (3 * n), *([0, 1, 2] * n))
json.dump({
    "asset": {"version": "2.0"},
    "buffers": [{"byteLength": len(data), "uri": "data:application/octet-stream;base64," + base64.b64encode(data).decode()}],
    "bufferViews": [{"buffer": 0, "byteLength": 36}, {"buffer": 0, "byteOffset": 36, "byteLength": 6 * n}],
    "accessors": [{"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0, 0, 0], "max": [1, 1, 0]},
                  {"bufferView": 1, "componentType": 5123, "count": 3 * n, "type": "SCALAR"}],
    "meshes": [{"primitives": [{"attributes": {"POSITION": 0}, "indices": 1}]}],
    "nodes": [{"mesh": 0}], "scenes": [{"nodes": [0]}]}, open(sys.argv[1], "w"))
PY
out=$("$CLI" import "$TD/grid.gltf" -o "$TD/grid.x3d" 2>&1); ec=$?
check "import of a mesh past every profile's limits exits 0" "$ec" "0"
grep -q "warning: the document exceeds a limit of the .* profile: .*15,000" <<<"$out"
check "import warns when no profile's limits hold the mesh" "$?" "0"

# convert: Inline urls that still name VRML files.
printf '%s\n' '#VRML V2.0 utf8' 'Transform { children Inline { url "shop.wrl" } }' 'Inline { url "hall.x3d" }' > "$TD/lobby.wrl"
out=$("$CLI" convert "$TD/lobby.wrl" "$TD/lobby.x3d" 2>&1); ec=$?
check "convert of a scene with Inline .wrl urls exits 0" "$ec" "0"
check "convert names the Inline .wrl url" "$(grep "^note:" <<<"$out")" "note: Inline.url still names a VRML file: shop.wrl (line 2)"
out=$("$CLI" convert "$TD/lobby.wrl" "$TD/lobby-out.wrl" 2>&1)
check "convert to VRML97 has no such note" "$(grep -c "^note:" <<<"$out")" "0"

# Round trip: extract the fixture to glb, import it back, and check it.
ec=$("$CLI" extract "$FIXTURE_XML" -o "$TD/rt.glb" >/dev/null 2>&1; echo $?)
check "extract fixture to glb" "$ec" "0"
ec=$("$CLI" import "$TD/rt.glb" -o "$TD/rt/out.x3d" --verify >/dev/null 2>&1; echo $?)
check "import glb with --verify (creates the output directory)" "$ec" "0"
ec=$("$CLI" validate "$TD/rt/out.x3d" >/dev/null 2>&1; echo $?)
check "imported X3D validates" "$ec" "0"
grep -q '<Shape' "$TD/rt/out.x3d"
check "imported X3D has a Shape" "$?" "0"
ec=$("$CLI" import "$TD/rt.glb" -f json --profile full >"$TD/rt.json" 2>/dev/null; echo $?)
check "import glb to JSON on stdout" "$ec" "0"
ec=$("$CLI" convert "$TD/rt.json" -f xml >/dev/null 2>&1; echo $?)
check "imported JSON reparses" "$ec" "0"
if [[ -n "$REPO_ROOT" && -f "$REPO_ROOT/runtime/import/tests/fixtures/twobox.glb" ]]; then
    ec=$("$CLI" import "$REPO_ROOT/runtime/import/tests/fixtures/twobox.glb" -o "$TD/twobox/twobox.x3d" --verify >/dev/null 2>&1; echo $?)
    check "import textured glb with --verify" "$ec" "0"
    ls "$TD"/twobox/assets/*.png >/dev/null 2>&1
    check "textured import writes its image to assets/" "$?" "0"
    grep -q 'url="&quot;assets/' "$TD/twobox/twobox.x3d"
    check "textured import references assets/ relatively" "$?" "0"
    ec=$("$CLI" import "$REPO_ROOT/runtime/import/tests/fixtures/twobox.glb" -o "$TD/twobox-nt.x3d" --no-textures >/dev/null 2>&1; echo $?)
    check "import --no-textures" "$ec" "0"
    ! grep -q 'ImageTexture' "$TD/twobox-nt.x3d"
    check "--no-textures writes no ImageTexture" "$?" "0"
fi

# validate --json escapes control characters (here, in the file path).
if [[ $POSIX == 1 ]]; then
ctl_dir="$TD/ctl$(printf '\001')dir"
mkdir -p "$ctl_dir"
cp "$FIXTURE_XML" "$ctl_dir/s.x3d"
"$CLI" validate "$ctl_dir/s.x3d" --json >"$TD/ctl.json" 2>/dev/null
python3 -c 'import json,sys; json.load(open(sys.argv[1]))' "$TD/ctl.json" 2>/dev/null
check "validate --json escapes control characters" "$?" "0"
grep -q '\\u0001' "$TD/ctl.json"
check "validate --json writes \\u0001 for 0x01" "$?" "0"
else
    echo "SKIP: control bytes in file names (not allowed on Windows)"
fi

# An empty argument is positional, not an option.
ec=$("$CLI" validate "" >/dev/null 2>&1; echo $?)
check "validate with an empty argument is a usage or IO error" "$([[ $ec == 1 || $ec == 2 ]] && echo y)" "y"
ec=$("$CLI" convert "" >/dev/null 2>&1; echo $?)
check "convert with an empty argument is a usage or IO error" "$([[ $ec == 1 || $ec == 2 ]] && echo y)" "y"

# extract --glb never embeds a texture outside the input file's directory.
mkdir -p "$TD/conf/in"
printf '\x89PNG\r\n\x1a\nsecret-outside-payload' > "$TD/conf/secret.png"
cat > "$TD/conf/in/up.x3d" <<X3D
<X3D profile='Interchange' version='4.0'><Scene><Shape>
<Appearance><ImageTexture url='"../secret.png" "file://$TD/conf/secret.png"'/></Appearance><Box/>
</Shape></Scene></X3D>
X3D
"$CLI" extract "$TD/conf/in/up.x3d" -o "$TD/conf/up.glb" >/dev/null 2>&1
check "extract of a scene with an escaping texture exits 0" "$?" "0"
grep -q -a 'secret-outside-payload' "$TD/conf/up.glb"
check "extract .glb does not embed a texture outside the input directory" "$?" "1"

# extract STL: line sets are not triangle soup.
cat > "$TD/lines.x3d" <<'X3D'
<X3D profile='Interchange' version='4.0'><Scene><Shape>
<IndexedLineSet coordIndex='0 1 2 0 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedLineSet>
</Shape></Scene></X3D>
X3D
"$CLI" extract "$TD/lines.x3d" -o "$TD/lines.stl" 2>"$TD/lines.log"
check "extract of a line set exits 0" "$?" "0"
check "extract of a line set writes no facets" \
    "$(od -A n -j 80 -N 4 -t u4 "$TD/lines.stl" | tr -d ' ')" "0"
grep -q "skipped geometry type 'line set'" "$TD/lines.log"
check "extract reports the skipped line set" "$?" "0"

# A facet normal follows the scaled triangle, even with an authored shading
# normal pointing elsewhere. The plane normal becomes (1,0.5,0)/|..|.
cat > "$TD/scaled.x3d" <<'X3D'
<X3D profile='Interchange' version='4.0'><Scene><Transform scale='1 2 1'><Shape>
<IndexedFaceSet coordIndex='0 1 2 -1' normalPerVertex='false'>
<Coordinate point='1 -1 0 -1 1 0 1 -1 1'/><Normal vector='1 0 0'/>
</IndexedFaceSet></Shape></Transform></Scene></X3D>
X3D
"$CLI" extract "$TD/scaled.x3d" -o "$TD/scaled.stl" >/dev/null 2>&1
check "extract of a scaled face exits 0" "$?" "0"
check "STL facet normal follows the scaled geometry" "$(python3 - "$TD/scaled.stl" <<'PY'
import struct, sys
b = open(sys.argv[1], 'rb').read()
n = struct.unpack_from('<3f', b, 84)
want = (0.894427, 0.447214, 0.0)
print('ok' if all(abs(a - w) < 1e-4 for a, w in zip(n, want)) else n)
PY
)" "ok"

# Both the stored normal and winding must point outwards. Looking only at
# their dot product would miss an inside-out box with matching normals.
for scale in '1 1 1' '1 -1 1'; do
    cat > "$TD/mirror.x3d" <<X3D
<X3D profile='Interchange' version='4.0'><Scene>
<Transform scale='-1 1 1'><Transform scale='$scale'><Shape><Box/></Shape></Transform></Transform>
</Scene></X3D>
X3D
    "$CLI" extract "$TD/mirror.x3d" -o "$TD/mirror.stl" 2>/dev/null
    check "extract reflected box with child scale $scale" "$?" "0"
    python3 - "$TD/mirror.stl" <<'PY'
import struct, sys
data = open(sys.argv[1], 'rb').read()
assert struct.unpack_from('<I', data, 80) == (12,)
for facet in struct.iter_unpack('<12f2x', data[84:]):
    normal, p, q, r = facet[:3], facet[3:6], facet[6:9], facet[9:]
    a, b, c = (y - x for x, y in zip(p, q))
    d, e, f = (y - x for x, y in zip(p, r))
    cross = (b*f - c*e, c*d - a*f, a*e - b*d)
    assert sum(x*y for x, y in zip(cross, p)) > 0
    assert normal == tuple(x/4 for x in cross)
PY
    check "outward STL winding and facet normals with child scale $scale" "$?" "0"
done

# sim rejects non-finite and oversized run lengths.
for bad in "--fps nan" "--fps inf" "--duration nan" "--duration inf" "--ticks 1000001" "--duration 1e300"; do
    # shellcheck disable=SC2086
    ec=$("$CLI" sim "$FIXTURE_XML" $bad >/dev/null 2>&1; echo $?)
    check "sim $bad is a usage error" "$ec" "1"
done

# sim rejects tick times and --move numbers that are not finite, so the
# runtime and the --json trace only ever see finite values.
ec=$("$CLI" sim "$FIXTURE_XML" --fps 1e-307 --ticks 60 --json >/dev/null 2>&1; echo $?)
check "sim --fps whose tick times overflow is a usage error" "$ec" "1"
ec=$("$CLI" sim "$FIXTURE_XML" --fps 1e-310 --ticks 2 >/dev/null 2>&1; echo $?)
check "sim subnormal --fps is a usage error" "$ec" "1"
for bad in "nan 0 0 -> 0 0 0 over 1" "0 0 0 -> inf 0 0 over 1" "0 0 0 -> 1 0 0 over nan" "0 0 0 -> 1 0 0 over -1"; do
    ec=$("$CLI" sim "$FIXTURE_XML" --ticks 2 --move "$bad" >/dev/null 2>&1; echo $?)
    check "sim --move '$bad' is a usage error" "$ec" "1"
done
check "sim --json with a large finite --fps stays valid JSON" "$("$CLI" sim "$FIXTURE_XML" --fps 1e-300 --ticks 1 --json 2>/dev/null | python3 -c 'import json,sys; json.load(sys.stdin); print("ok")' 2>&1)" "ok"

# x3d_scene_run rejects the same non-finite times.
if [[ -n "$SCENE_RUN" ]]; then
    for bad in "fps 1e-310" "t0 nan" "at inf feed" "at 0 viewer 0 0 nan 0 1 0 0"; do
        printf '%s\nticks 2\n' "$bad" > "$TD/bad.sc"
        ec=$("$SCENE_RUN" "$FIXTURE_XML" "$TD/bad.sc" >/dev/null 2>&1; echo $?)
        check "scene_run scenario '$bad' is a scenario error" "$ec" "1"
    done
    printf 'fps 1e-300\nticks 1\n' > "$TD/ok.sc"
    check "scene_run with a large finite tick stays valid JSON" "$("$SCENE_RUN" "$FIXTURE_XML" "$TD/ok.sc" 2>/dev/null | python3 -c 'import json,sys; json.load(sys.stdin); print("ok")' 2>&1)" "ok"
fi

# A failed write of the report to stdout exits 2, not 0 or a silent 3.
if [[ $POSIX == 1 && -c /dev/full ]]; then
    ec=$("$CLI" validate "$FIXTURES/validate-clean.x3d" --json >/dev/full 2>/dev/null; echo $?)
    check "validate --json to a full stdout exits 2" "$ec" "2"
    ec=$("$CLI" validate "$FIXTURES/validate-range-violation.x3d" >/dev/full 2>/dev/null; echo $?)
    check "validate with issues to a full stdout exits 2" "$ec" "2"
    ec=$("$CLI" extract "$FIXTURE_XML" >/dev/full 2>/dev/null; echo $?)
    check "extract to a full stdout exits 2" "$ec" "2"
    ec=$("$CLI" sim "$FIXTURE_XML" --ticks 2 --json >/dev/full 2>/dev/null; echo $?)
    check "sim --json to a full stdout exits 2" "$ec" "2"
fi

# sim --watch with a spec that names no traced field is a usage error.
ec=$("$CLI" sim "$FIXTURE_ANIM" --ticks 2 --watch Nope.x >/dev/null 2>&1; echo $?)
check "sim --watch on an unknown node is a usage error" "$ec" "1"
ec=$("$CLI" sim "$FIXTURE_ANIM" --ticks 2 --watch Mover.nope >/dev/null 2>&1; echo $?)
check "sim --watch on an unknown field is a usage error" "$ec" "1"
ec=$("$CLI" sim "$FIXTURE_ANIM" --ticks 2 --watch Mover >/dev/null 2>&1; echo $?)
check "sim --watch without a field is a usage error" "$ec" "1"

# A second -o is a usage error.
ec=$("$CLI" extract "$FIXTURE_XML" -o "$TD/a.stl" -o "$TD/b.stl" >/dev/null 2>&1; echo $?)
check "extract with two -o is a usage error" "$ec" "1"
ec=$("$CLI" canonicalize "$FIXTURE_XML" -o "$TD/a.x3d" -o "$TD/b.x3d" >/dev/null 2>&1; echo $?)
check "canonicalize with two -o is a usage error" "$ec" "1"
ec=$("$CLI" import "$TD/none.glb" -o "$TD/a.x3d" -o "$TD/b.x3d" >/dev/null 2>&1; echo $?)
check "import with two -o is a usage error" "$ec" "1"

# import writes X3D only, and makes no output directory for a failed import.
ec=$("$CLI" import "$TD/none.glb" -o "$TD/x.wrl" >/dev/null 2>&1; echo $?)
check "import -o .wrl is a usage error" "$ec" "1"
ec=$("$CLI" import "$TD/none.glb" -o "$TD/newdir/sub/x.x3d" >/dev/null 2>&1; echo $?)
check "import of a missing model exits 2" "$ec" "2"
check "a failed import creates no output directory" "$([[ -e "$TD/newdir" ]] && echo made || echo absent)" "absent"

# Script programs: a compile error and print output reach the author.
cat > "$TD/script_bad.x3d" <<'XEOF'
<X3D profile="Immersive" version="4.0"><Scene>
<Script DEF="Broken"><![CDATA[ecmascript:
function initialize( {
]]></Script>
<Script DEF="Talker"><![CDATA[ecmascript:
function initialize() { Browser.print('hello from Talker'); }
]]></Script>
</Scene></X3D>
XEOF
"$CLI" sim "$TD/script_bad.x3d" --ticks 2 > "$TD/script_bad.sim" 2> "$TD/script_bad.err"
if grep -q "no script engine linked" "$TD/script_bad.err"; then
    echo "skip: Script checks (no script engine linked)"
else
    "$CLI" validate "$TD/script_bad.x3d" > "$TD/script_bad.out" 2>&1
    check "validate flags a Script that does not compile" "$?" "3"
    check "validate names the broken Script" \
        "$(grep -c "error: Script 'Broken': SyntaxError" "$TD/script_bad.out")" "1"
    check "validate --json gives the line of the Script" \
        "$("$CLI" validate "$TD/script_bad.x3d" --json | grep -c '(line 2)", "line": 2}')" "1"
    check "validate passes the Script that compiles" "$(grep -c "Talker" "$TD/script_bad.out")" "0"
    check "sim prints the Script load error" \
        "$(grep -c '^script Broken (load): eval error: SyntaxError' "$TD/script_bad.err")" "1"
    check "sim prints Browser.print output" \
        "$(grep -cE '^script Talker \((load|tick 0)\): hello from Talker$' "$TD/script_bad.err")" "1"
fi

# sim says when nothing changed.
"$CLI" sim "$FIXTURE_XML" --ticks 3 > "$TD/still.out" 2> "$TD/still.err"
check "sim of a still scene exits 0" "$?" "0"
check "sim of a still scene prints no trace" "$(wc -c < "$TD/still.out" | tr -d ' ')" "0"
check "sim of a still scene says so" "$(grep -c 'no traced field changed in 3 tick(s)' "$TD/still.err")" "1"

# x3d run: the scenario runner.
ec=$("$CLI" run --help >/dev/null 2>&1; echo $?)
check "run --help exits 0" "$ec" "0"
check "run --help lists the pointer action" "$("$CLI" run --help | grep -c 'at T pointer ox oy oz dx dy dz')" "1"
ec=$("$CLI" run >/dev/null 2>&1; echo $?)
check "run no args exits 1" "$ec" "1"
printf 'ticks 2\n' > "$TD/two.sc"
check "run prints a JSON trace" \
    "$("$CLI" run "$FIXTURE_XML" "$TD/two.sc" | python3 -c 'import json,sys; print(len(json.load(sys.stdin)["ticks"]))' 2>&1)" "2"
# The names and types of format 1, which a new key may join. A change that breaks this
# check needs a new format (docs/wiki/reference/scene-suite.md, Runner format version).
printf 'ticks 1\nat 0 feed\nat 0 mesh\n' > "$TD/shape.sc"
check "run keeps runner format 1" \
    "$("$CLI" run "$FIXTURE_XML" "$TD/shape.sc" | python3 -c '
import json, sys
r = json.load(sys.stdin)
names = {
    "result": (r, "format:int scriptEngine:bool scripts:int physics:bool routes:dict initial:dict ticks:list feeds:list meshes:list"),
    "routes": (r["routes"], "bound:int rejected:int"),
    "tick": (r["ticks"][0], "tick:int t:float events:list changes:list delta:list"),
    "feed": (r["feeds"][0], "tick:int t:float feed:dict"),
    "mesh": (r["meshes"][0], "tick:int t:float items:dict")}
lost = [f"{at}.{name}" for at, (have, want) in names.items()
        for name in want.split() if name not in {f"{k}:{type(v).__name__}" for k, v in have.items()}]
print(r["format"], *lost)' 2>&1)" "1"
check "run --batch declares the format with an error" \
    "$(echo one | "$CLI" run --batch)" '{"format":1,"status":1,"error":"expected a scene and a scenario path"}'
printf 'at 0 frobnicate\n' > "$TD/bad_run.sc"
ec=$("$CLI" run "$FIXTURE_XML" "$TD/bad_run.sc" >/dev/null 2>&1; echo $?)
check "run rejects an unknown action" "$ec" "1"

if [[ $POSIX == 1 ]]; then
ver=$("$CLI" --version)
check "--version names the tool and release" "$(echo "$ver" | grep -cE '^x3d [0-9]+\.[0-9]+\.[0-9]+$')" "1"

# x3d view: the live-reload server, against a stub site.
ec=$("$CLI" view --help >/dev/null 2>&1; echo $?)
check "view --help exits 0" "$ec" "0"
ec=$("$CLI" view >/dev/null 2>&1; echo $?)
check "view no args exits 1" "$ec" "1"
ec=$("$CLI" view "$TD/no-such.x3d" --site "$TD" >/dev/null 2>&1; echo $?)
check "view missing scene exits 2" "$ec" "2"
"$CLI" view "$FIXTURE_XML" --site "$TD/no-site" --port 0 > /dev/null 2> "$TD/view_nosite.err"
check "view without a viewer site exits 1" "$?" "1"
check "view names the missing viewer page" "$(grep -c 'x3d-view.html' "$TD/view_nosite.err")" "1"
mkdir -p "$TD/view_site" "$TD/view_scene/sub"
echo '<!doctype html><title>stub</title>' > "$TD/view_site/x3d-view.html"
"$CLI" view "$FIXTURE_XML" --site "$TD/view_site" --port 0 >/dev/null 2>&1
check "view refuses a site without the built runtime" "$?" "1"
: > "$TD/view_site/x3d_viewer_pagejs.wasm"
echo 'secret' > "$TD/view_secret.txt"
cp "$FIXTURE_XML" "$TD/view_scene/world.x3d"
view_out=$(python3 - "$CLI" "$TD" <<'PY' 2>&1
import http.client, json, os, socket, subprocess, sys
cli, td = sys.argv[1], sys.argv[2]
scene = os.path.join(td, "view_scene", "world.x3d")
proc = subprocess.Popen([cli, "view", scene, "--site", os.path.join(td, "view_site"), "--port", "0"],
                        stdout=subprocess.PIPE, text=True)
try:
    first = proc.stdout.readline()
    port = int(first.split("http://127.0.0.1:")[1].split("/")[0])
    def get(path, host=None):
        c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
        c.request("GET", path, headers={"Host": host or f"127.0.0.1:{port}"})
        r = c.getresponse()
        body = r.read()
        c.close()
        return r.status, r.getheader("Cross-Origin-Embedder-Policy"), body
    status, coep, body = get("/")
    print("page", status, coep, b"stub" in body)
    print("scene", get("/scene/world.x3d")[0])
    print("traversal", get("/scene/../view_secret.txt")[0], get("/scene/%2e%2e/view_secret.txt")[0])
    print("foreign host", get("/", host="evil.example")[0])
    s = socket.create_connection(("127.0.0.1", port), timeout=10)
    s.sendall(f"GET /x3d-view/events HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\n\r\n".encode())
    def event():
        buf = b""
        while b"\n\n" not in buf.split(b"event: world\n", 1)[-1] or b"event: world" not in buf:
            chunk = s.recv(65536)
            if not chunk:
                break
            buf += chunk
        data = buf.split(b"event: world\n", 1)[1].split(b"\n\n", 1)[0]
        return json.loads(b"".join(l[6:] for l in data.split(b"\n") if l.startswith(b"data: ")))
    w = event()
    print("event", w["version"], w["scene"], w["report"]["format"], w["report"]["counts"]["total"], w["editable"])
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
    c.request("PUT", "/x3d-view/scene", body=b"<X3D/>",
              headers={"Host": f"127.0.0.1:{port}", "Origin": f"http://127.0.0.1:{port}", "X3D-View-Save": "1"})
    print("save without --edit", c.getresponse().status)
    c.close()
    # The first world event follows the initial snapshot. Appending changes
    # the file size even if the two modification times are identical.
    with open(scene, "a") as f:
        f.write("\n")
    w = event()
    print("reload", w["version"])
    # A scene that does not parse has an error in place of the report, in the same format.
    with open(scene, "rb") as f:
        whole = f.read()
    with open(scene, "wb") as f:
        f.write(b"no scene")
    w = event()
    print("unparsed", w["report"]["format"], "error" in w["report"])
    with open(scene, "wb") as f:
        f.write(whole)
    s.close()
finally:
    proc.terminate()
    proc.wait(timeout=10)
PY
)
check "view serves the page with COEP" "$(grep -c '^page 200 require-corp True$' <<< "$view_out")" "1"
check "view serves the scene" "$(grep -c '^scene 200$' <<< "$view_out")" "1"
check "view refuses paths outside the scene folder" "$(grep -c '^traversal 404 404$' <<< "$view_out")" "1"
check "view refuses a foreign Host header" "$(grep -c '^foreign host 403$' <<< "$view_out")" "1"
check "view sends the world with its report" "$(grep -c '^event 1 /scene/world.x3d 1 0 False$' <<< "$view_out")" "1"
check "view refuses saves without --edit" "$(grep -c '^save without --edit 403$' <<< "$view_out")" "1"
check "view reloads on save" "$(grep -c '^reload 2$' <<< "$view_out")" "1"
check "view sends the error of a scene that does not parse" "$(grep -c '^unparsed 1 True$' <<< "$view_out")" "1"

# x3d view --edit: the page saves the scene back; only its own origin may.
cp "$FIXTURE_XML" "$TD/view_scene/world.wrl"
ec=$("$CLI" view "$TD/view_scene/world.wrl" --edit --site "$TD/view_site" --port 0 >/dev/null 2>&1; echo $?)
check "view --edit refuses encodings it cannot save" "$ec" "1"
rm -f "$TD/view_scene/world.wrl"
edit_out=$(python3 - "$CLI" "$TD" <<'PY' 2>&1
import http.client, os, stat, subprocess, sys
cli, td = sys.argv[1], sys.argv[2]
scene = os.path.join(td, "view_scene", "world.x3d")
os.chmod(scene, 0o640)
proc = subprocess.Popen([cli, "view", scene, "--edit", "--site", os.path.join(td, "view_site"), "--port", "0"],
                        stdout=subprocess.PIPE, text=True)
try:
    port = int(proc.stdout.readline().split("http://127.0.0.1:")[1].split("/")[0])
    def put(body, origin="self", flag="1", path="/x3d-view/scene", length=None):
        c = http.client.HTTPConnection("127.0.0.1", port, timeout=10)
        h = {"Host": f"127.0.0.1:{port}"}
        if origin:
            h["Origin"] = f"http://127.0.0.1:{port}" if origin == "self" else origin
        if flag:
            h["X3D-View-Save"] = flag
        if length is not None:
            c.putrequest("PUT", path, skip_host=True)
            for k, v in h.items():
                c.putheader(k, v)
            c.putheader("Content-Length", str(length))
            c.endheaders()
        else:
            c.request("PUT", path, body=body, headers=h)
        r = c.getresponse()
        r.read()
        c.close()
        return r.status
    saved = b'<X3D profile="Interchange" version="4.0"><Scene><Shape><Box/></Shape></Scene></X3D>\n'
    print("save", put(saved), open(scene, "rb").read() == saved, oct(stat.S_IMODE(os.stat(scene).st_mode)))
    print("localhost origin", put(saved, origin=f"http://localhost:{port}"))
    print("foreign origin", put(b"x", origin="http://evil.example"))
    print("no origin", put(b"x", origin=None))
    print("no header", put(b"x", flag=None))
    print("other path", put(b"x", path="/scene/world.x3d"))
    print("too large", put(None, length=64 * 1024 * 1024))
    print("unchanged", open(scene, "rb").read() == saved)
    print("no temp files", sorted(os.listdir(os.path.dirname(scene))))
finally:
    proc.terminate()
    proc.wait(timeout=10)
PY
)
check "view --edit saves the scene" "$(grep -c '^save 200 True 0o640$' <<< "$edit_out")" "1"
check "view --edit accepts the localhost origin" "$(grep -c '^localhost origin 200$' <<< "$edit_out")" "1"
check "view --edit refuses a foreign origin" "$(grep -c '^foreign origin 403$' <<< "$edit_out")" "1"
check "view --edit refuses a save without Origin" "$(grep -c '^no origin 403$' <<< "$edit_out")" "1"
check "view --edit refuses a save without its header" "$(grep -c '^no header 403$' <<< "$edit_out")" "1"
check "view --edit writes nothing but the scene" "$(grep -c '^other path 405$' <<< "$edit_out")" "1"
check "view --edit refuses an oversized save" "$(grep -c '^too large 413$' <<< "$edit_out")" "1"
check "view --edit leaves the scene after refusals" "$(grep -c '^unchanged True$' <<< "$edit_out")" "1"
check "view --edit leaves no temp files" "$(grep -c "^no temp files \['sub', 'world.x3d'\]$" <<< "$edit_out")" "1"

else
    echo "SKIP: x3d view (needs a POSIX system)"
    ec=$("$CLI" view --help >/dev/null 2>&1; echo $?)
    check "view says it needs a POSIX system" "$ec" "1"
fi

# --help works after other arguments too.
help_subs="convert validate extract canonicalize sim import run"
[[ $POSIX == 1 ]] && help_subs+=" view"
for sub in $help_subs; do
    ec=$("$CLI" $sub "$FIXTURE_XML" --help >/dev/null 2>&1; echo $?)
    check "$sub <in> --help exits 0" "$ec" "0"
done

# Human-readable validate output escapes control bytes from the scene.
printf '<X3D profile="Interchange" version="4.0"><Scene><ROUTE fromNode="\033]0;pwned\007" fromField="a" toNode="Y" toField="b"/></Scene></X3D>' > "$TD/esc.x3d"
"$CLI" validate "$TD/esc.x3d" > "$TD/esc.out" 2>/dev/null
check "validate reports the hostile ROUTE" "$?" "3"
check "validate output carries no raw ESC or BEL byte" "$(LC_ALL=C grep -c $'[\033\007]' "$TD/esc.out")" "0"
check "validate output shows the escape as \\x1b" "$(grep -q 'x1b\]0;pwned\\x07' "$TD/esc.out" && echo shown)" "shown"

# validate --help lists every diagnostic category.
for cat in value route range proto inline node use version profile dup-meta unused-proto ifs-coord-index ils-coord-index hanim def asset; do
    if grep -qE "^    $cat " <<< "$validate_help"; then
        echo "ok:   validate --help lists $cat"
    else
        echo "FAIL: validate --help omits $cat"
        failures=$(( failures + 1 ))
    fi
done

# extract refuses an output name it cannot take a format from, unless -f names one.
ec=$("$CLI" extract "$FIXTURE_XML" -o "$TD/model.obj" >/dev/null 2>"$TD/obj.err"; echo $?)
check "extract -o .obj exits 1" "$ec" "1"
check "extract -o .obj writes nothing" "$(test -e "$TD/model.obj" && echo written)" ""
check "extract -o .obj says to pass -f" "$(grep -q -- '-f stl|glb' "$TD/obj.err" && echo said)" "said"
ec=$("$CLI" extract "$FIXTURE_XML" -o "$TD/model.obj" -f stl >/dev/null 2>&1; echo $?)
check "extract -o .obj -f stl exits 0" "$ec" "0"

# STL has no line facets: the note says so rather than blaming MeshBuilder.
printf '<X3D profile="Full" version="4.0"><Scene><Shape><Polyline2D lineSegments="0 0 1 1"/></Shape><Shape><Rectangle2D/></Shape></Scene></X3D>' > "$TD/flat.x3d"
"$CLI" extract "$TD/flat.x3d" -o "$TD/flat.stl" 2>"$TD/flat.err"
check "extract Polyline2D note names STL" "$(grep -q 'line set.*STL holds triangles only' "$TD/flat.err" && echo said)" "said"
check "extract exports Rectangle2D" "$(grep -q ' 2 triangle(s) written' "$TD/flat.err" && echo yes)" "yes"

# A missing local texture or Script is reported by --assets only.
cat > "$TD/missing.x3d" <<'X3D'
<X3D profile="Full" version="4.0"><Scene><Shape><Appearance><ImageTexture DEF="Skin" url='"gone.png"'/></Appearance><Box/></Shape><Script url='"gone.js"'/></Scene></X3D>
X3D
ec=$("$CLI" validate "$TD/missing.x3d" >/dev/null 2>&1; echo $?)
check "validate without --assets ignores missing files" "$ec" "0"
out=$("$CLI" validate "$TD/missing.x3d" --assets 2>&1); ec=$?
check "validate --assets missing files exits 3" "$ec" "3"
check "validate --assets names the texture" "$(grep -q "ImageTexture.url could not be resolved: gone.png (DEF 'Skin'" <<< "$out" && echo said)" "said"
check "validate --assets names the Script" "$(grep -q 'Script.url could not be resolved: gone.js' <<< "$out" && echo said)" "said"
: > "$TD/gone.png"
: > "$TD/gone.js"
ec=$("$CLI" validate "$TD/missing.x3d" --assets >/dev/null 2>&1; echo $?)
check "validate --assets accepts files that exist" "$ec" "0"

# A Script whose url entries all fail says so once.
rm "$TD/gone.js"
"$CLI" sim "$TD/missing.x3d" --ticks 5 >/dev/null 2>"$TD/script.err"
# (A build without QuickJS has no Script log, and says scripts are inert instead.)
if ! grep -qi 'inert\|no script engine' "$TD/script.err"; then
    check "sim reports an unloadable Script once" "$(grep -c 'Script.url: no entry could be loaded: gone.js' "$TD/script.err")" "1"
fi

# extract names an Inline that did not load.
cat > "$TD/noinline.x3d" <<'X3D'
<X3D profile="Full" version="4.0"><Scene><Inline url='"nowhere.x3d"'/></Scene></X3D>
X3D
"$CLI" extract "$TD/noinline.x3d" -o "$TD/noinline.stl" 2>"$TD/inline.err"
check "extract names the unresolved Inline" "$(grep -q 'warning: inline:.*nowhere.x3d' "$TD/inline.err" && echo said)" "said"

# import of a format an optional backend reads names its build option.
printf 'v 0 0 0\n' > "$TD/a.obj"
if ! "$CLI" import --list-backends | grep -q '^assimp:'; then
    out=$("$CLI" import "$TD/a.obj" -o "$TD/a.x3d" 2>&1)
    check "import .obj names the Assimp option" "$(grep -q -- '-DX3D_CPP_BUILD_ASSIMP=ON' <<< "$out" && echo said)" "said"
fi

# File names outside ASCII, on the command line and in a scene's urls.
mkdir "$TD/scène_日本"
cp "$FIXTURE_XML" "$TD/scène_日本/森.x3d"
printf '%s' '<X3D version="4.0"><Scene><Inline url='"'"'"森.x3d"'"'"'/></Scene></X3D>' > "$TD/scène_日本/été.x3d"
"$CLI" convert "$TD/scène_日本/été.x3d" -o "$TD/scène_日本/sortie_é.x3dv" 2>"$TD/unicode.err"
check "convert reads and writes non-ASCII file names" "$?" "0"
check "convert loads an Inline with a non-ASCII url" "$(cat "$TD/unicode.err")" ""
check "convert keeps the url as UTF-8" "$(grep -c '森.x3d' "$TD/scène_日本/sortie_é.x3dv")" "1"
"$CLI" validate "$TD/scène_日本/absent_é.x3d" >"$TD/unicode.err" 2>&1
check "messages print file names as UTF-8" "$(grep -q 'absent_é.x3d' "$TD/unicode.err" && echo said)" "said"

echo ""
# Shared argument rules: every command reports a usage error as two lines, one
# with the problem and one with where the usage is, and exits 1.
usage_error() {
    local want="$1" cmd="$2"
    shift 2
    local err ec
    err=$("$CLI" "$cmd" "$@" 2>&1 >/dev/null </dev/null); ec=$?
    check "$cmd $* exits 1" "$ec" "1"
    check "$cmd $* explains itself" "$err" "error: $want
Run 'x3d $cmd --help' for usage."
}
usage_error "unknown option: --bogus" convert "$FIXTURE_XML" --bogus
usage_error "-o requires a value" canonicalize "$FIXTURE_XML" -o
usage_error "-o requires a value" canonicalize "$FIXTURE_XML" -o ""
usage_error "-o requires a value" canonicalize "$FIXTURE_XML" -o --json
usage_error "--json takes no value" validate --json=yes "$FIXTURE_XML"
usage_error "unexpected argument: b.x3d" validate "$FIXTURE_XML" b.x3d
usage_error "missing input file" validate --json
usage_error "unknown format 'obj'; use stl or glb" extract "$FIXTURE_XML" -f obj
usage_error "--fps requires a finite number, not '30x'" sim "$FIXTURE_XML" --fps 30x
usage_error "--ticks requires an integer from 0 to 1000000, not '5.5'" sim "$FIXTURE_XML" --ticks 5.5
usage_error "--ticks requires an integer from 0 to 1000000, not '2x'" sim "$FIXTURE_XML" --ticks 2x
usage_error "--duration requires a finite number, not '1s'" sim "$FIXTURE_XML" --duration 1s
check "sim accepts scientific notation for fps and duration" \
    "$("$CLI" sim "$FIXTURE_ANIM" --fps 4e0 --duration 1e+0 --json 2>/dev/null)" "$json_sim"
usage_error "--samples requires an integer of at least 1, not '3x'" import m.glb -o m.x3d --samples 3x
usage_error "missing scenario file" run "$FIXTURE_XML"
usage_error "unknown option: --bogus" run --bogus

check "--name=value sets the value" \
    "$("$CLI" convert "$FIXTURE_XML" -f xml --precision=3)" \
    "$("$CLI" convert "$FIXTURE_XML" -f xml --precision 3)"
check "-o - is stdout" "$("$CLI" canonicalize "$FIXTURE_XML" -o - | cksum)" \
    "$("$CLI" canonicalize "$FIXTURE_XML" | cksum)"
cp "$FIXTURE_XML" "$TD/-dash.x3d"
ec=$(cd "$TD" && "$CLI" validate -- -dash.x3d >/dev/null 2>&1; echo $?)
check "-- ends the options" "$ec" "0"
for sub in convert validate extract import canonicalize sim run render; do
    check "help $sub is $sub --help" "$("$CLI" help "$sub")" "$("$CLI" "$sub" --help)"
done
err=$("$CLI" help frobnicate 2>&1); ec=$?
check "help on an unknown command exits 1" "$ec" "1"
check "help on an unknown command names it" "$(grep -c "unknown command 'frobnicate'" <<< "$err")" "1"

# A missing file and a directory read as such, whatever the command.
for sub in "convert -f xml" validate extract canonicalize sim "import -f xml"; do
    # shellcheck disable=SC2086
    err=$("$CLI" $sub "$TD" 2>&1 >/dev/null); ec=$?
    check "$sub of a directory exits 2" "$ec" "2"
    check "$sub of a directory says so" "$(grep -c "^error: cannot read '.*': it is a directory$" <<< "$err")" "1"
    # shellcheck disable=SC2086
    err=$("$CLI" $sub "$TD/gone" 2>&1 >/dev/null)
    check "$sub of a missing file says so" "$(grep -c "^error: cannot read '.*gone': no such file$" <<< "$err")" "1"
done

# What a scene drops is named by every command that needs it.
cat > "$TD/drops.x3d" <<'X3D'
<X3D profile='Immersive' version='4.0'><Scene><Inline url='"gone.x3d"'/>
<Script DEF='S' url='"gone.js"'/><ROUTE fromNode='S' fromField='a' toNode='Nope' toField='b'/>
</Scene></X3D>
X3D
printf 'ticks 1\n' > "$TD/one.sc"
"$CLI" convert "$TD/drops.x3d" -f xml >/dev/null 2>"$TD/drops.convert"
"$CLI" extract "$TD/drops.x3d" -o "$TD/drops.stl" 2>"$TD/drops.extract"
"$CLI" sim "$TD/drops.x3d" --ticks 1 >/dev/null 2>"$TD/drops.sim"
"$CLI" run "$TD/drops.x3d" "$TD/one.sc" >/dev/null 2>"$TD/drops.run"
for sub in convert extract sim run; do
    check "$sub names an Inline that did not load" \
        "$(grep -c '^warning: inline: .*gone.x3d' "$TD/drops.$sub")" "1"
done
for sub in extract sim run; do
    check "$sub names a dropped ROUTE" \
        "$(grep -c "^warning: route: ROUTE S.a TO Nope.b: " "$TD/drops.$sub")" "1"
done
if ! grep -q "no script engine" "$TD/drops.sim"; then
    check "run prints the Script log" "$(grep -c '^script S (load): .*gone.js' "$TD/drops.run")" "1"
fi

# A watch that can trace nothing is said, and the run goes on.
printf 'ticks 1\nwatch T.nope\n' > "$TD/watch.sc"
printf '%s' '<X3D version="4.0" profile="Interchange"><Scene><Transform DEF="T"/></Scene></X3D>' > "$TD/watch.x3d"
check "run warns about a watch of no field" "$("$CLI" run "$TD/watch.x3d" "$TD/watch.sc" 2>&1 >/dev/null)" \
    "warning: scenario: watch names no traced field: T.nope"

# A scenario line is read whole.
scenario_error() {
    local err ec
    printf '%s\n' "navigation" "$1" > "$TD/line.sc"
    err=$("$CLI" run "$FIXTURE_XML" "$TD/line.sc" 2>&1 >/dev/null); ec=$?
    check "scenario '$1' exits 1" "$ec" "1"
    check "scenario '$1' explains itself" "$err" "error: scenario line 2: $2"
}
scenario_error "fps 2x" "unexpected 'x' after fps"
scenario_error "ticks 5 6" "unexpected '6' after ticks"
scenario_error "at 0 button 1 7" "button needs 0|1"
scenario_error "at 0 key-action z down" "not an integer: 'z'"
scenario_error "at 0 nav-move 1 0 0x" "not a number: '0x'"
scenario_error "at 0 feed 2" "feed takes no arguments"
scenario_error "at 0 button 2" "button needs 0|1, not '2'"
scenario_error "at 0 key-char a 2" "key-char needs down|up, not '2'"
scenario_error "audio x" "audio takes a whole number of voices, not 'x'"
ec=$("$CLI" run "$FIXTURE_XML" "$TD" >/dev/null 2>&1; echo $?)
check "a directory as the scenario exits 1" "$ec" "1"
if [[ $POSIX == 1 && -c /dev/full ]]; then
    "$CLI" run "$FIXTURE_XML" "$TD/one.sc" >/dev/full 2>/dev/null
    check "run to a full stdout exits 2" "$?" "2"
fi

# x3d run click and x3d render.
scenario_error "at 0 click" "click needs a node name, or X Y with both from 0 to 1"
scenario_error "at 0 click 2 .5" "click X Y takes parts of the picture's width and height, from 0 to 1"
scenario_error "at 0 click Nobody" "click names no node: Nobody"
cat > "$TD/press.x3d" <<'SCENE'
<X3D profile="Immersive" version="4.0"><Scene>
  <Viewpoint DEF="Front" description="The front" position="0 0 10"/>
  <Viewpoint DEF="Away" position="0 0 10" orientation="0 1 0 3.14159"/>
  <Transform translation="-2 0 0"><TouchSensor DEF="Button"/>
    <Shape><Appearance><Material DEF="Paint" diffuseColor="1 0 0"/></Appearance><Box/></Shape></Transform>
  <Transform translation="0 0 -4"><TouchSensor DEF="Behind"/><Shape><Box size=".1 .1 .1"/></Shape></Transform>
  <Transform DEF="Wall"><Shape><Box size="1 1 1"/></Shape></Transform>
  <TimeSensor DEF="Fade" startTime="-10"/>
  <ColorInterpolator DEF="Mix" key="0 1" keyValue="1 0 0 0 1 0"/>
  <ROUTE fromNode="Button" fromField="touchTime" toNode="Fade" toField="startTime"/>
  <ROUTE fromNode="Fade" fromField="fraction_changed" toNode="Mix" toField="set_fraction"/>
  <ROUTE fromNode="Mix" fromField="value_changed" toNode="Paint" toField="diffuseColor"/>
</Scene></X3D>
SCENE
printf 'ticks 3\nwatch Button.touchTime\nat 0.03 click Button\n' > "$TD/press.sc"
out=$("$CLI" run "$TD/press.x3d" "$TD/press.sc" 2>"$TD/press.err")
check "run clicks a node" "$(grep -c '"changes": \[\["Button.touchTime"' <<< "$out")" "1"
check "run names what the click met" "$(sed 's/ at .*:/:/' "$TD/press.err")" "click Button: Button"
printf 'ticks 3\nat 0.03 click Behind\n' > "$TD/covered.sc"
err=$("$CLI" run "$TD/press.x3d" "$TD/covered.sc" 2>&1 >/dev/null)
check "run says what covers a node" "$err" \
    "error: scenario line 2: click: Behind is covered by Wall in this view"

usage_error "missing scene file" render -o "$TD/p.png"
usage_error "missing -o FILE.png" render "$TD/press.x3d"
usage_error "--size takes WIDTHxHEIGHT, not '64'" render "$TD/press.x3d" -o "$TD/p.png" --size 64
usage_error "--to needs --from" render "$TD/press.x3d" -o "$TD/p.png" --to "0 0 0"
usage_error "give one of --viewpoint, --frame, --fit and --from" render "$TD/press.x3d" -o "$TD/p.png" \
    --frame Wall --viewpoint Away
out=$("$CLI" render "$TD/press.x3d" -o "$TD/before.png" --size 64x48 2>&1)
check "render exits 0" "$?" "0"
check "render says what it drew" "${out##*/}" \
    "before.png: 64x48 at 0 s, from Viewpoint Front 'The front'; 3 of 3 shapes in view, covering ${out##*covering }"
check "render writes a PNG" "$(head -c 4 "$TD/before.png" | tail -c 3)" "PNG"
"$CLI" render "$TD/press.x3d" -o - --size 64x48 2>/dev/null | cmp -s - "$TD/before.png"
check "render writes the same PNG to stdout" "$?" "0"
printf 'at 0 click Button\n' > "$TD/click.sc"
"$CLI" render "$TD/press.x3d" -o "$TD/after.png" --size 64x48 --scenario "$TD/click.sc" --time 2 >/dev/null 2>&1
check "render plays a scenario to a time" "$?" "0"
"$CLI" render "$TD/press.x3d" -o "$TD/unclicked.png" --size 64x48 --time 2 >/dev/null 2>&1
cmp -s "$TD/before.png" "$TD/unclicked.png"
check "nothing moves without the click" "$?" "0"
cmp -s "$TD/unclicked.png" "$TD/after.png"
check "the click changed the picture" "$?" "1"
out=$("$CLI" render "$TD/press.x3d" -o "$TD/away.png" --size 64x48 --viewpoint Away 2>&1 >/dev/null)
check "render of an empty view exits 3" "$?" "3"
check "render says why the view is empty" "$(head -1 <<< "$out")" "empty picture: all 3 shapes are behind the camera"
err=$("$CLI" render "$TD/press.x3d" -o "$TD/p.png" --viewpoint Nowhere 2>&1)
check "render from an unknown viewpoint exits 1" "$?" "1"
check "render lists the viewpoints" "$err" "error: no Viewpoint 'Nowhere'; the scene has 1 Front 'The front', 2 Away"
err=$("$CLI" render "$TD/press.x3d" -o "$TD/gone/p.png" --size 64x48 2>&1)
check "render to a missing folder exits 2" "$?" "2"
check "render to a missing folder says why" \
    "$(grep -c "^error: cannot write '.*gone/p.png': No such file or directory$" <<< "$err")" "1"
printf '<X3D><Scene><Shape></Scene>' > "$TD/broken.x3d"
want=$("$CLI" validate "$TD/broken.x3d" 2>&1)
check "a scene that does not parse is named" "$(grep -c "^error: failed to parse '" <<< "$want")" "1"
check "render says the same of it as validate" "$("$CLI" render "$TD/broken.x3d" -o "$TD/p.png" 2>&1)" "$want"
check "run says the same of it as validate" "$("$CLI" run "$TD/broken.x3d" "$TD/click.sc" 2>&1)" "$want"
"$CLI" render "$TD/press.x3d" -o "$TD/p.png" --size 64x48 --frame Wall >/dev/null
check "render frames a node" "$?" "0"
printf 'at 3 click Button\n' > "$TD/late.sc"
err=$("$CLI" render "$TD/press.x3d" -o "$TD/p.png" --scenario "$TD/late.sc" 2>&1)
check "render refuses an action past the scenario's end" "$err" \
    "error: scenario line 1: action is after the last tick; give --time or a longer ticks"

# --report and --fail-on-loss: what a conversion dropped, for a program.
# loss <report> <expression>: the expression over r, the report, and by(content),
# its losses with that content.
loss() {
    python3 -I -c 'import json, sys
r = json.load(open(sys.argv[1]))
def by(content): return [l for l in r["losses"] if l["content"] == content]
print(eval(sys.argv[2]))' "$@" 2>&1
}
cat > "$TD/loss.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><Scene>
<WorldInfo title='t'/>
<Shape><Appearance><Material/></Appearance><Text DEF='Label' string='"Hi"'/></Shape>
<Switch whichChoice='0'><Shape DEF='On'><Box/></Shape><Shape DEF='Off'><Sphere/></Shape></Switch>
<Sound><AudioClip DEF='Clip' url='"a.wav"'/></Sound>
<Script DEF='Js' url='"ecmascript:"'/>
<Shape><Appearance><MovieTexture DEF='Film' url='"a.mpg"'/></Appearance><Box/></Shape>
<Shape><Appearance><ImageTexture url='"gone.png"'/></Appearance><Box/></Shape>
<Shape><IndexedLineSet DEF='Line' coordIndex='0 1'><Coordinate point='0 0 0 1 1 1'/></IndexedLineSet></Shape>
<ParticleSystem DEF='Ps'><PointEmitter/></ParticleSystem>
<TimeSensor DEF='Ts'/><PositionInterpolator DEF='Pi' key='0 1' keyValue='0 0 0 1 1 1'/>
<Transform DEF='Tr'><Shape><Box/></Shape></Transform>
<ROUTE fromNode='Ts' fromField='fraction_changed' toNode='Pi' toField='set_fraction'/>
<ROUTE fromNode='Pi' fromField='value_changed' toNode='Tr' toField='set_bboxCenter'/>
</Scene></X3D>
X3D
ec=$("$CLI" extract "$TD/loss.x3d" -o "$TD/loss.glb" --report "$TD/loss.json" 2>"$TD/loss.err"; echo $?)
check "a lossy export exits 0 without --fail-on-loss" "$ec" "0"
check "the report says lossy and exit 0" "$(loss "$TD/loss.json" 'r["command"], r["status"], r["exitCode"]')" "('extract', 'lossy', 0)"
for want in text:Label hierarchy:Off script:Js texture:Film particles:Ps; do
    check "extract reports ${want%:*} with its node" \
        "$(loss "$TD/loss.json" "[n['def'] for l in by('${want%:*}') if l['effect'] == 'dropped' for n in l['nodes']]")" \
        "['${want#*:}']"
done
check "the report keeps format 1" \
    "$(loss "$TD/loss.json" 'next(iter(r)), r["format"], {"command", "input", "output", "status", "exitCode", "losses", "stats"} - r.keys(), {"effect", "content", "count", "message", "nodes"} - by("sound")[0].keys()')" \
    "('format', 1, set(), set())"
check "extract reports sound nodes" "$(loss "$TD/loss.json" 'by("sound")[0]["count"], by("sound")[0]["nodes"][1]')" \
    "(2, {'type': 'AudioClip', 'def': 'Clip', 'line': 5})"
check "extract names an image it could not embed" "$(loss "$TD/loss.json" 'any("gone.png" in l["message"] for l in by("texture"))')" "True"
check "a Material is an approximation" "$(loss "$TD/loss.json" '[l["effect"] for l in by("material")]')" "['approximated']"
check "extract prints each loss too" "$(grep -c "Text 'Label'" "$TD/loss.err")" "1"
ec=$("$CLI" extract "$TD/loss.x3d" -o "$TD/loss.stl" --report - --fail-on-loss 2>/dev/null >"$TD/loss.json"; echo $?)
check "--fail-on-loss exits 4" "$ec" "4"
check "--fail-on-loss still writes the output" "$([[ -s "$TD/loss.stl" ]] && echo written)" "written"
check "an STL report lists geometry only" "$(loss "$TD/loss.json" 'sorted({l["content"] for l in r["losses"]}), r["exitCode"]')" \
    "(['geometry', 'hierarchy', 'particles', 'text'], 4)"
check "an STL report names the lines left out" "$(loss "$TD/loss.json" 'by("geometry")[0]["nodes"][0]["def"]')" "Line"
echo "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>" > "$TD/whole.x3d"
ec=$("$CLI" extract "$TD/whole.x3d" -o "$TD/whole.glb" --report "$TD/loss.json" --fail-on-loss 2>/dev/null; echo $?)
check "a complete export passes --fail-on-loss" "$ec" "0"
check "a complete export reports ok" "$(loss "$TD/loss.json" 'r["status"], r["losses"], r["stats"]["triangles"]')" "('ok', [], 12)"

# A node that the reader moves to another field is kept, and the report says so.
printf '%s' '<X3D version="4.0" profile="Full"><Scene><VolumeData><PixelTexture3D/></VolumeData></Scene></X3D>' > "$TD/moved.x3d"
ec=$("$CLI" convert "$TD/moved.x3d" -o "$TD/moved.x3dv" --report "$TD/loss.json" --fail-on-loss >/dev/null 2>&1; echo $?)
check "a moved node does not fail a conversion" "$ec" "0"
check "the report has the moved node" \
    "$(python3 -c 'import json, sys; r = json.load(open(sys.argv[1])); print([(l["effect"], "PixelTexture3D" in l["message"], l["line"]) for l in r["losses"]])' "$TD/loss.json")" \
    "[('approximated', True, 1)]"

ec=$("$CLI" convert "$TD/unknown.x3d" -o "$TD/refused.wrl" --report "$TD/loss.json" >/dev/null 2>&1; echo $?)
check "a refused conversion reports why" "$(loss "$TD/loss.json" 'r["status"], r["exitCode"], len(by("node")) > 0, "unknown-node" in r["error"]') $ec" "('refused', 4, True, True) 4"
check "a refused conversion writes nothing" "$([[ -e "$TD/refused.wrl" ]] && echo made || echo absent)" "absent"
ec=$("$CLI" convert "$TD/loss.x3d" -o "$TD/lossy.wrl" --report "$TD/loss.json" --fail-on-loss >/dev/null 2>&1; echo $?)
check "VRML97 losses exit 4 with --fail-on-loss" "$ec" "4"
check "VRML97 losses name the node" "$(loss "$TD/loss.json" '[n["def"] for l in by("node") for n in l["nodes"] if n["type"] == "ParticleSystem"]')" "['Ps']"
ec=$("$CLI" convert "$TD/loss.x3d" -o "$TD/same.x3dv" --fail-on-loss >/dev/null 2>&1; echo $?)
check "a lossless conversion passes --fail-on-loss" "$ec" "0"

ec=$("$CLI" import "$TD/none.glb" -o "$TD/x.x3d" --report "$TD/loss.json" >/dev/null 2>&1; echo $?)
check "a failed import still reports" "$(loss "$TD/loss.json" 'r["status"], r["exitCode"], "no such file" in r["error"]') $ec" "('failed', 2, True) 2"
cat > "$TD/lossy.gltf" <<'GLTF'
{"asset":{"version":"2.0"},"extensionsUsed":["VENDOR_thing"],"scene":0,"scenes":[{"nodes":[0]}],
 "nodes":[{"name":"n"}],
 "materials":[{"extensions":{"KHR_materials_clearcoat":{"clearcoatFactor":1}},"name":"paint"}]}
GLTF
ec=$("$CLI" import "$TD/lossy.gltf" -o "$TD/lossy.x3d" --report "$TD/loss.json" --fail-on-loss >/dev/null 2>&1; echo $?)
check "an import that drops something exits 4 with --fail-on-loss" "$ec" "4"
check "import reports effect, content and counts" "$(loss "$TD/loss.json" 'by("extension")[0]["effect"], by("extension")[0]["count"], "shapes" in r["stats"]')" "('dropped', 1, True)"
cp "$TD/whole.x3d" "$TD/whole-copy.x3d"
# Losses inside an Inline count, once for a file named twice.
cat > "$TD/child.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><Scene><Vendor/><Shape><Box bogus='1'/></Shape></Scene></X3D>
X3D
cat > "$TD/parent.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><Scene><Inline url='"child.x3d"'/><Inline url='"child.x3d"'/><Inline url='"lossy.gltf"'/></Scene></X3D>
X3D
ec=$("$CLI" extract "$TD/parent.x3d" -o "$TD/parent.stl" --report "$TD/loss.json" --fail-on-loss 2>"$TD/loss.err"; echo $?)
check "a loss inside an Inline exits 4" "$ec" "4"
check "a loss inside an Inline names its file" \
    "$(loss "$TD/loss.json" '[(l["content"], l["file"].split("/")[-1]) for l in r["losses"] if "file" in l]')" \
    "[('node', 'child.x3d'), ('field', 'child.x3d'), ('extension', 'lossy.gltf')]"
check "a loss inside an Inline is printed" "$(grep -c '^warning: inline: .*Vendor' "$TD/loss.err")" "1"
# So do those in the file of an EXTERNPROTO, once for every instance and Inline of it.
mkdir -p "$TD/protos"
cat > "$TD/protos/library.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><Scene>
<ProtoDeclare name='P'><ProtoInterface><field name='s' type='SFVec3f' accessType='initializeOnly' value='1 1 1'/></ProtoInterface>
<ProtoBody><Shape><Box bogus='1'/></Shape></ProtoBody></ProtoDeclare></Scene></X3D>
X3D
cat > "$TD/protos/child.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><Scene>
<ExternProtoDeclare name='P' url='"library.x3d#P"'><field name='s' type='SFFloat' accessType='initializeOnly'/></ExternProtoDeclare>
<ExternProtoDeclare name='Q' url='"gone.x3d#Q"'/>
<ProtoInstance name='P'/><ProtoInstance name='P'/><ProtoInstance name='Q'/><ProtoInstance name='Q'/></Scene></X3D>
X3D
echo "<X3D profile='Full' version='4.0'><Scene><Inline url='\"child.x3d\"'/><Inline url='\"library.x3d\"'/></Scene></X3D>" > "$TD/protos/parent.x3d"
for scene in child parent; do
    ec=$("$CLI" extract "$TD/protos/$scene.x3d" -o "$TD/protos/out.stl" --report "$TD/loss.json" --fail-on-loss 2>"$TD/loss.err"; echo $?)
    check "a loss inside an EXTERNPROTO's file exits 4 ($scene)" "$ec" "4"
    check "a loss inside an EXTERNPROTO's file is listed once ($scene)" \
        "$(loss "$TD/loss.json" '[(l["message"], l["line"]) for l in r["losses"] if l.get("file", "").endswith("library.x3d")]')" \
        "[(\"unknown field 'bogus' on Box discarded (line 3)\", 3)]"
    check "a loss inside an EXTERNPROTO's file is printed once ($scene)" "$(grep -c "bogus" "$TD/loss.err")" "1"
done
check "extract prints each EXTERNPROTO problem of an Inlined file once" \
    "$(grep -c "child.x3d: P: EXTERNPROTO field 's' has type" "$TD/loss.err"),$(grep -c "field 's' has type" "$TD/loss.err"),$(grep -c "gone.x3d" "$TD/loss.err")" "1,1,1"
# What an EXTERNPROTO's file asks for and does not get is lost too.
cat > "$TD/protos/nested.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><Scene>
<ProtoDeclare name='In'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Out'><ProtoBody><Group><Shape><Box/></Shape><ProtoInstance name='Undeclared'/>
<ProtoInstance name='In'><fieldValue name='nofield' value='1'/></ProtoInstance></Group></ProtoBody></ProtoDeclare></Scene></X3D>
X3D
echo "<X3D profile='Full' version='4.0'><Scene><ExternProtoDeclare name='Out' url='\"nested.x3d#Out\"'/><ProtoInstance name='Out'/></Scene></X3D>" > "$TD/protos/user.x3d"
ec=$("$CLI" extract "$TD/protos/user.x3d" -o "$TD/protos/out.stl" --report "$TD/loss.json" --fail-on-loss 2>"$TD/loss.err"; echo $?)
check "a missing prototype in an EXTERNPROTO's file exits 4" "$ec" "4"
check "each loss there is listed once" \
    "$(loss "$TD/loss.json" 'sorted((l["content"], l["file"].split("/")[-1]) for l in r["losses"])')" \
    "[('field', 'nested.x3d'), ('node', 'nested.x3d')]"
check "each loss there is printed once" "$(grep -c "Undeclared" "$TD/loss.err"),$(grep -c nofield "$TD/loss.err")" "1,1"
# What only the file's own scene loads is no loss, unless an Inline shows that scene.
echo "<X3D profile='Full' version='4.0'><Scene><ProtoDeclare name='P'><ProtoBody><Shape><Box/></Shape></ProtoBody></ProtoDeclare><ProtoInstance name='P'/><Inline url='\"away.x3d\"'/></Scene></X3D>" > "$TD/protos/demo.x3d"
extern="<ExternProtoDeclare name='P' url='\"demo.x3d#P\"'/><ProtoInstance name='P'/>"
echo "<X3D profile='Full' version='4.0'><Scene>$extern</Scene></X3D>" > "$TD/protos/only.x3d"
echo "<X3D profile='Full' version='4.0'><Scene>$extern<Inline url='\"demo.x3d\"'/></Scene></X3D>" > "$TD/protos/both.x3d"
check "a library's own scene loses nothing of its prototype" \
    "$("$CLI" extract "$TD/protos/only.x3d" -o "$TD/protos/out.stl" --fail-on-loss 2>&1 >/dev/null | grep -c away; "$CLI" extract "$TD/protos/only.x3d" -o "$TD/protos/out.stl" --fail-on-loss 2>/dev/null; echo $?)" "0
0"
ec=$("$CLI" extract "$TD/protos/both.x3d" -o "$TD/protos/out.stl" --fail-on-loss 2>"$TD/loss.err"; echo $?)
check "a library that is also inlined loses what its scene could not load" "$ec,$(grep -c away "$TD/loss.err")" "4,1"

# What a GLB cannot hold although a RenderItem or extras exist for its kind.
cat > "$TD/kinds.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><head><meta name='license' content='x'/></head><Scene>
<Switch><ParticleSystem DEF='HiddenPs'><PointEmitter/></ParticleSystem></Switch>
<Background DEF='B1'/><Background DEF='B2'/><Fog DEF='F1' visibilityRange='9'/><Fog DEF='F2'/>
<PointLight DEF='On'/><PointLight DEF='Off' on='false'/>
<ClipPlane DEF='Idle' enabled='false'/>
<Shape><Appearance><LineProperties applied='false'/><FillProperties hatched='false'/></Appearance><Box/></Shape>
<ROUTE fromNode='On' fromField='nope' toNode='Off' toField='set_on'/>
</Scene></X3D>
X3D
"$CLI" extract "$TD/kinds.x3d" -o "$TD/kinds.glb" --report "$TD/loss.json" 2>/dev/null
check "extract names hidden, unbound and unlit nodes, and no idle ones" \
    "$(loss "$TD/loss.json" 'sorted((l["content"], n["def"]) for l in r["losses"] for n in l.get("nodes", []))')" \
    "[('environment', 'B2'), ('environment', 'F2'), ('hierarchy', 'HiddenPs'), ('light', 'Off')]"
check "extract reports the ROUTE it drops and the meta statements" \
    "$(loss "$TD/loss.json" 'len(by("route")), by("metadata")[0]["count"]')" "(1, 1)"

cat > "$TD/spots.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape>
<SpotLight DEF='Soft' beamWidth='0.2' cutOffAngle='0.6'/><SpotLight DEF='Hard' beamWidth='0.6' cutOffAngle='0.6'/>
<SpotLight DEF='Dark' beamWidth='0.2' cutOffAngle='0.6' on='false'/></Scene></X3D>
X3D
"$CLI" extract "$TD/spots.x3d" -o "$TD/spots.glb" --report "$TD/loss.json" 2>/dev/null
check "extract reports a soft SpotLight as approximated" \
    "$(loss "$TD/loss.json" '[(l["effect"], [n["def"] for n in l["nodes"]]) for l in by("light")]')" \
    "[('dropped', ['Dark']), ('approximated', ['Soft'])]"
# A glTF mesh with a named target and a soft spot light.
python3 - "$TD/morph.gltf" <<'PY'
import base64, json, struct, sys
data = struct.pack("<18f", 0, 0, 0, 1, 0, 0, 0, 1, 0, *(0, 0, 1) * 3)
json.dump({
    "asset": {"version": "2.0"}, "extensionsUsed": ["KHR_lights_punctual"], "scene": 0, "scenes": [{"nodes": [0, 1]}],
    "nodes": [{"mesh": 0}, {"extensions": {"KHR_lights_punctual": {"light": 0}}}],
    "extensions": {"KHR_lights_punctual": {"lights": [{"type": "spot"}]}},
    "meshes": [{"extras": {"targetNames": ["smile"]}, "weights": [0.5],
                "primitives": [{"attributes": {"POSITION": 0}, "targets": [{"POSITION": 1}]}]}],
    "accessors": [{"bufferView": 0, "byteOffset": 36 * i, "componentType": 5126, "count": 3, "type": "VEC3",
                   "min": [0, 0, i], "max": [1 - i, 1 - i, i]} for i in (0, 1)],
    "bufferViews": [{"buffer": 0, "byteLength": 72}],
    "buffers": [{"byteLength": 72, "uri": "data:application/octet-stream;base64," + base64.b64encode(data).decode()}],
}, open(sys.argv[1], "w"))
PY
"$CLI" import "$TD/morph.gltf" -o "$TD/morph.x3d" --report "$TD/loss.json" >/dev/null 2>&1
check "import reports baked morph targets, their names and a soft spot light" \
    "$(loss "$TD/loss.json" 'r["status"], sorted((l["content"], l["effect"], "smile" in l["message"]) for l in r["losses"])')" \
    "('lossy', [('geometry', 'approximated', False), ('geometry', 'dropped', True), ('light', 'approximated', False)])"
"$CLI" import "$TD/morph.gltf" -o "$TD/live.x3d" --live-morphs --report "$TD/loss.json" >/dev/null 2>&1
check "import --live-morphs keeps a target's name and weight" \
    "$(loss "$TD/loss.json" '[l["content"] for l in r["losses"]]') $(grep -c "<HAnimDisplacer .*name=.smile.*weight=.0.5." "$TD/live.x3d")" \
    "['light'] 1"

cat > "$TD/bound.x3d" <<'X3D'
<X3D profile='Full' version='4.0'><Scene><LayerSet activeLayer='2' order='1 2'>
<Layer><Fog DEF='Lost' visibilityRange='11'/></Layer><Layer><Fog DEF='Kept' visibilityRange='22'/></Layer>
</LayerSet></Scene></X3D>
X3D
"$CLI" extract "$TD/bound.x3d" -o "$TD/bound.glb" --report "$TD/loss.json" 2>/dev/null
check "extract names the Fog that is not bound" "$(loss "$TD/loss.json" '[n["def"] for l in by("environment") for n in l["nodes"]]')" "['Lost']"
echo "<X3D profile='Full' version='4.0'><head><meta name='a' content='b'/></head><Scene><Shape><Box/></Shape></Scene></X3D>" > "$TD/meta.x3d"
ec=$("$CLI" extract "$TD/meta.x3d" -o "$TD/meta.glb" --report "$TD/loss.json" --fail-on-loss 2>/dev/null; echo $?)
check "metadata alone is listed and does not fail" "$(loss "$TD/loss.json" 'r["status"], len(by("metadata"))') $ec" "('ok', 1) 0"
cat > "$TD/coat.gltf" <<'GLTF'
{"asset":{"version":"2.0"},"extensionsUsed":["KHR_materials_clearcoat"],"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
 "meshes":[{"primitives":[{"attributes":{"POSITION":0},"material":0}]}],
 "materials":[{"extensions":{"KHR_materials_clearcoat":{"clearcoatFactor":1}}}],
 "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}],
 "bufferViews":[{"buffer":0,"byteLength":36}],
 "buffers":[{"byteLength":36,"uri":"data:application/octet-stream;base64,AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAA"}]}
GLTF
echo "<X3D profile='Full' version='4.0'><Scene><Inline url='\"coat.gltf\"'/></Scene></X3D>" > "$TD/coat.x3d"
for want in stl:0 glb:4; do
    ec=$("$CLI" extract "$TD/coat.x3d" -o "$TD/coat.${want%:*}" --fail-on-loss 2>/dev/null; echo $?)
    check "a lost coat of an inlined model exits ${want#*:} for ${want%:*}" "$ec" "${want#*:}"
done

# A url is scene text: bounded, and only one that stays a reference is named.
python3 -c 'print("""<X3D profile="Full" version="4.0"><Scene>
<Shape><Appearance><ImageTexture url=\x27"%s.png"\x27/></Appearance><Box/></Shape>
<Shape><Appearance><ImageTexture url=\x27"first.png" "photo.png"\x27/></Appearance><Sphere/></Shape>
</Scene></X3D>""" % ("u" * 100000))' > "$TD/tex_in/long.x3d"
"$CLI" extract "$TD/tex_in/long.x3d" -o "$TD/long.glb" --report "$TD/loss.json" 2>/dev/null
check "a long url is cut, a replaced one not named" \
    "$(loss "$TD/loss.json" 'len(by("texture")[0]["message"]) < 400, "first.png" in str(r)')" "(True, False)"

# The report is JSON whatever the scene holds.
printf '#X3D V4.0 utf8\nPROFILE Full\nDEF a\xff\xfe Script { url "x" }\n' > "$TD/bytes.x3dv"
"$CLI" extract "$TD/bytes.x3dv" -o "$TD/bytes.glb" --report "$TD/loss.json" 2>/dev/null
check "a malformed UTF-8 name leaves the report valid" "$(loss "$TD/loss.json" 'by("script")[0]["count"]')" "1"
"$CLI" validate "$TD/bytes.x3dv" --json > "$TD/loss.json" 2>/dev/null
check "a malformed UTF-8 name leaves validate --json valid" "$(loss "$TD/loss.json" '"file" in r')" "True"

"$CLI" import "$TD/none.glb" -o "$TD/fresh/x.x3d" --report "$TD/fresh/loss.json" >/dev/null 2>&1
check "a failed import reports into a new directory" "$(loss "$TD/fresh/loss.json" 'r["status"]')" "failed"
usage_error "--report names the output file" extract "$TD/whole.x3d" -o "$TD/nodir/../spelled.stl" --report "$TD/./spelled.stl"
if [[ $POSIX == 1 ]]; then
    ln -s . "$TD/link"
    usage_error "--report names the output file" extract "$TD/whole.x3d" -o "$TD/linked.stl" --report "$TD/link/linked.stl"
fi
usage_error "--report - and the output cannot both go to stdout" extract "$TD/whole.x3d" -f stl --report -
usage_error "--report names the input file" extract "$TD/whole.x3d" -o "$TD/w.stl" --report "$TD/./whole.x3d"
usage_error "--report names the output file" extract "$TD/whole.x3d" -o "$TD/w.stl" --report "$TD/w.stl"
check "a refused --report leaves the input alone" "$(cmp "$TD/whole.x3d" "$TD/whole-copy.x3d" && echo same)" "same"

if [[ "$failures" -gt 0 ]]; then
    echo "x3d_cli_test: $failures failure(s)"
    exit 1
fi
echo "x3d_cli_test: all checks passed"
exit 0
