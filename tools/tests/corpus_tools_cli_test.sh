#!/usr/bin/env bash
# tools/tests/corpus_tools_cli_test.sh
# CLI regression test for x3d_corpus_sweep, x3d_corpus_audit,
# x3d_runtime_tick_profile and x3d_cave_bench.
# Verifies: graceful handling of bad numeric args (no abort), empty dirs,
# missing positional args, and usage-text completeness.
set -euo pipefail

SWEEP="$1"
AUDIT="$2"
PROFILE="$3"
CAVE="$4"
TMPDIR=$(mktemp -d)
trap 'rm -rf "$TMPDIR"' EXIT

failures=0
check() {
    local name="$1"
    local got="$2"
    local want="$3"
    if [[ "$got" != "$want" ]]; then
        echo "FAIL: $name (got=$got want=$want)"
        ((failures++))
    else
        echo "ok: $name"
    fi
}

# Run a command swallowing its output, print its exit code.
# This function itself always succeeds so callers can safely use command
# substitution without tripping set -e.
run() {
    "$@" >/dev/null 2>&1
    echo $?
}

# 1. Bad numeric args must trigger a clean usage exit (1), not abort (134).
check "sweep bad limit"           "$(run "$SWEEP" /tmp/nonexistent --limit abc)"           "1"
check "sweep bad ratio"           "$(run "$SWEEP" /tmp/nonexistent --min-success-ratio abc)" "1"
check "sweep bad list-errors"     "$(run "$SWEEP" /tmp/nonexistent --list-errors abc)"     "1"
check "audit bad limit"           "$(run "$AUDIT" /tmp/nonexistent --limit abc)"           "1"
check "audit bad roundtrip-limit" "$(run "$AUDIT" /tmp/nonexistent --roundtrip-limit abc)" "1"

# 2. Numeric overflow must be caught (stoi throws out_of_range).
check "sweep limit overflow" "$(run "$SWEEP" /tmp/nonexistent --limit 999999999999999999999)" "1"
check "audit limit overflow" "$(run "$AUDIT" /tmp/nonexistent --limit 999999999999999999999)" "1"

# 3. Missing positional argument.
check "sweep no args"             "$(run "$SWEEP")" "1"
check "audit no args"             "$(run "$AUDIT")" "1"

# 3b. Unknown flags, a second directory and a missing flag value are usage
# errors, so a misspelt gate threshold cannot silently switch the gate off.
check "sweep unknown flag"        "$(run "$SWEEP" /tmp/nonexistent --min-sucess-ratio 0.9)" "1"
check "sweep second positional"   "$(run "$SWEEP" /tmp/nonexistent /tmp/other)"              "1"
check "sweep missing value"       "$(run "$SWEEP" /tmp/nonexistent --min-success-ratio)"     "1"
check "audit unknown flag"        "$(run "$AUDIT" /tmp/nonexistent --roundtrip-limt 5)"      "1"
check "audit missing --out value" "$(run "$AUDIT" /tmp/nonexistent --out)"                   "1"

# 4. Empty directories are handled gracefully (exit 0).
mkdir -p "$TMPDIR/empty_sweep" "$TMPDIR/empty_audit"
check "sweep empty dir"           "$(run "$SWEEP" "$TMPDIR/empty_sweep")"                    "0"
check "audit empty dir"           "$(run "$AUDIT" "$TMPDIR/empty_audit" --out "$TMPDIR/out.jsonl")" "0"

# 5. Every tool: --help on stdout, exit 0; bare, the same text on stderr, exit 1;
# a usage error in two lines that name the problem and the tool.
SCENE="$TMPDIR/scene.x3d"
echo '<X3D version="4.0" profile="Interchange"><Scene><Shape><Box/></Shape></Scene></X3D>' > "$SCENE"
usage_error() { # expected message, then the command
    local want="$1" tool; shift
    tool=$(basename "$1" .exe)
    local got ec=0
    got=$("$@" 2>&1 >/dev/null) || ec=$?
    got=${got//$'\r'/}
    check "$tool: $want" "$ec|$got" "1|error: $want"$'\n'"Run '$tool --help' for usage."
}
for tool in "$SWEEP" "$AUDIT" "$PROFILE" "$CAVE"; do
    name=$(basename "$tool" .exe)
    help=$("$tool" --help 2>/dev/null) || help="exit $?"
    check "$name --help starts with its usage" "${help%% <*}" "usage: $name"
    check "$name bare prints the same usage" "$("$tool" 2>&1 >/dev/null || true)" "$help"
    usage_error "unknown option: --bogus" "$tool" "$SCENE" --bogus
done
usage_error "--limit requires an integer of at least 0, not '5x'" "$SWEEP" "$TMPDIR" --limit 5x
usage_error "--min-success-ratio must be from 0 to 1" "$SWEEP" "$TMPDIR" --min-success-ratio 80
usage_error "--limit requires an integer of at least 0, not '-1'" "$AUDIT" "$TMPDIR" --limit -1
usage_error "missing number of ticks" "$PROFILE" "$SCENE"
usage_error "<ticks> requires an integer of at least 1, not 'abc'" "$PROFILE" "$SCENE" abc
usage_error "--hz must be greater than 0" "$CAVE" "$SCENE" --hz 0

# 6. Failures after the command line is understood exit 2 and name the file.
check "audit unwritable --out" "$(run "$AUDIT" "$TMPDIR" --out "$TMPDIR/no/out.jsonl")" "2"
for args in "$PROFILE $TMPDIR/none.x3d 2" "$CAVE $TMPDIR/none.x3d"; do
    msg=$($args 2>&1 >/dev/null; echo "ec=$?")
    # Windows programs get the folder in another form.
    msg=$(sed "s|'.*/none|'none|" <<< "${msg//$'\r'/}")
    check "$(basename "${args%% *}") names a missing scene" "$msg" \
        "error: cannot read 'none.x3d': no such file"$'\n'"ec=2"
done
check "tick profile runs" "$(run "$PROFILE" "$SCENE" 2)" "0"

if (( failures )); then
    echo ""
    echo "corpus_tools_cli_test: $failures failure(s)"
    exit 1
fi
echo "corpus_tools_cli_test: all checks passed"
exit 0
