#!/usr/bin/env bash
set -euo pipefail
CLI="$1"
GATE="$2"
TD=$(mktemp -d)
trap 'rm -rf "$TD"' EXIT
mkdir -p "$TD/corpus" "$TD/goldens"
cat > "$TD/corpus/case.x3d" <<'XML'
<X3D profile="Interchange" version="4.0"><Scene><Shape><Box/></Shape></Scene></X3D>
XML
printf 'case.x3d\n' > "$TD/goldens/subset.txt"
BASELINE="$TD/goldens/canon-gate-baseline.tsv"
printf 'check_key\tresult\ncanon-t2:case.x3d\tPASS\n' > "$BASELINE"
cp "$BASELINE" "$TD/before.tsv"
if "$GATE" "$CLI" "$TD/corpus" "$TD/goldens" --write-baseline > "$TD/write.log" 2>&1; then
    echo "FAIL: Tier-1-only refresh erased a Tier-2 baseline" >&2
    exit 1
fi
cmp "$TD/before.tsv" "$BASELINE"
echo "ok: Tier-1-only refresh preserves an existing Tier-2 baseline"

rm "$BASELINE"
"$GATE" "$CLI" "$TD/corpus" "$TD/goldens" --write-baseline > "$TD/write.log" 2>&1
"$GATE" "$CLI" "$TD/corpus" "$TD/goldens" --gate > "$TD/gate.log" 2>&1
echo "ok: Tier-1-only write then gate accepts a header-only baseline"

mkdir "$TD/goldens/canonical-goldens"
"$CLI" canonicalize "$TD/corpus/case.x3d" > "$TD/goldens/canonical-goldens/caseCanonical.xml"
rm "$BASELINE"
if "$GATE" "$CLI" "$TD/corpus" "$TD/goldens" --gate > "$TD/gate.log" 2>&1; then
    echo "FAIL: Tier-2 checks accepted a missing baseline" >&2
    exit 1
fi
printf '# canonical baseline\n# no differential checks\ncheck_key\tresult\n' > "$BASELINE"
if "$GATE" "$CLI" "$TD/corpus" "$TD/goldens" --gate > "$TD/gate.log" 2>&1; then
    echo "FAIL: Tier-2 checks accepted an empty baseline" >&2
    exit 1
fi
echo "ok: Tier-2 checks reject missing and empty baselines"

"$GATE" "$CLI" "$TD/corpus" "$TD/goldens" --write-baseline > "$TD/write.log" 2>&1
"$GATE" "$CLI" "$TD/corpus" "$TD/goldens" --gate > "$TD/gate.log" 2>&1
printf '<X3D><Scene/></X3D>\n' > "$TD/goldens/canonical-goldens/caseCanonical.xml"
if "$GATE" "$CLI" "$TD/corpus" "$TD/goldens" --gate > "$TD/gate.log" 2>&1; then
    echo "FAIL: Tier-2 baseline regression was accepted" >&2
    exit 1
fi
if "$GATE" "$CLI" "$TD/missing-corpus" "$TD/goldens" --gate > "$TD/gate.log" 2>&1; then
    echo "FAIL: a run with zero checks was accepted" >&2
    exit 1
fi
echo "ok: Tier-2 regressions and zero-check runs fail"

# A subset file that is present but cannot be canonicalized fails the gate.
mkdir -p "$TD/err/corpus" "$TD/err/goldens"
cp "$TD/corpus/case.x3d" "$TD/err/corpus/case.x3d"
printf '<X3D><Scene><Shape>' > "$TD/err/corpus/broken.x3d"
printf 'case.x3d\nbroken.x3d\n' > "$TD/err/goldens/subset.txt"
"$GATE" "$CLI" "$TD/err/corpus" "$TD/err/goldens" --write-baseline > "$TD/err-write.log" 2>&1 || true
if "$GATE" "$CLI" "$TD/err/corpus" "$TD/err/goldens" --gate > "$TD/err-gate.log" 2>&1; then
    echo "FAIL: a canonicalize error passed the gate" >&2
    exit 1
fi
if grep -q 'TIER 1 idempotence:.*(OK)' "$TD/err-gate.log"; then
    echo "FAIL: a canonicalize error still printed Tier-1 (OK)" >&2
    exit 1
fi
echo "ok: canonicalize errors fail the gate"

# Content after a CDATA section is compared: a golden that differs only after
# a Script's CDATA is a regression.
mkdir -p "$TD/cd/corpus" "$TD/cd/goldens/canonical-goldens"
cat > "$TD/cd/corpus/s.x3d" <<'XML'
<X3D profile="Immersive" version="4.0"><Scene><Script DEF="S"><![CDATA[ecmascript:
function initialize() {}
]]></Script><Shape><Box size="1 2 3"/></Shape></Scene></X3D>
XML
printf 's.x3d\n' > "$TD/cd/goldens/subset.txt"
"$CLI" canonicalize "$TD/cd/corpus/s.x3d" > "$TD/cd/goldens/canonical-goldens/sCanonical.xml"
"$GATE" "$CLI" "$TD/cd/corpus" "$TD/cd/goldens" --write-baseline > "$TD/cd-write.log" 2>&1
grep -q 'canon-t2:s.x3d	PASS' "$TD/cd/goldens/canon-gate-baseline.tsv"
sed 's/1 2 3/9 9 9/' "$TD/cd/goldens/canonical-goldens/sCanonical.xml" > "$TD/edited.xml"
mv "$TD/edited.xml" "$TD/cd/goldens/canonical-goldens/sCanonical.xml"
if "$GATE" "$CLI" "$TD/cd/corpus" "$TD/cd/goldens" --gate > "$TD/cd-gate.log" 2>&1; then
    echo "FAIL: a difference after CDATA was ignored" >&2
    exit 1
fi
echo "ok: content after CDATA is compared"

# Multi-token MFString values compare with their quotes stripped.
mkdir -p "$TD/mf/corpus" "$TD/mf/goldens/canonical-goldens"
cat > "$TD/mf/corpus/t.x3d" <<'XML'
<X3D profile="Immersive" version="4.0"><Scene><Shape><Text string='"a b" "c"'/></Shape></Scene></X3D>
XML
printf 't.x3d\n' > "$TD/mf/goldens/subset.txt"
"$CLI" canonicalize "$TD/mf/corpus/t.x3d" | sed 's/"a b" "c"/a b c/; s/&quot;a b&quot; &quot;c&quot;/a b c/' \
    > "$TD/mf/goldens/canonical-goldens/tCanonical.xml"
grep -q "string='a b c'\|string=\"a b c\"" "$TD/mf/goldens/canonical-goldens/tCanonical.xml"
"$GATE" "$CLI" "$TD/mf/corpus" "$TD/mf/goldens" --write-baseline > "$TD/mf-write.log" 2>&1
grep -q 'canon-t2:t.x3d	PASS' "$TD/mf/goldens/canon-gate-baseline.tsv"
echo "ok: multi-token MFString values tolerate quote differences"
