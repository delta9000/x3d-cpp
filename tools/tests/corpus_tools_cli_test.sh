#!/usr/bin/env bash
# tools/tests/corpus_tools_cli_test.sh
# CLI regression test for corpus_sweep, corpus_audit and runtime_tick_profile.
# Verifies: graceful handling of bad numeric args (no abort), empty dirs,
# missing positional args, and usage-text completeness.
set -euo pipefail

SWEEP="$1"
AUDIT="$2"
PROFILE="$3"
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

# 1. Bad numeric args must trigger a clean usage exit (64), not abort (134).
check "sweep bad limit"           "$(run "$SWEEP" /tmp/nonexistent --limit abc)"           "64"
check "sweep bad ratio"           "$(run "$SWEEP" /tmp/nonexistent --min-success-ratio abc)" "64"
check "sweep bad list-errors"     "$(run "$SWEEP" /tmp/nonexistent --list-errors abc)"     "64"
check "audit bad limit"           "$(run "$AUDIT" /tmp/nonexistent --limit abc)"           "64"
check "audit bad roundtrip-limit" "$(run "$AUDIT" /tmp/nonexistent --roundtrip-limit abc)" "64"

# 2. Numeric overflow must be caught (stol throws out_of_range on 64-bit).
check "sweep limit overflow" "$(run "$SWEEP" /tmp/nonexistent --limit 999999999999999999999)" "64"
check "audit limit overflow" "$(run "$AUDIT" /tmp/nonexistent --limit 999999999999999999999)" "64"

# 3. Missing positional argument.
check "sweep no args"             "$(run "$SWEEP")" "64"
check "audit no args"             "$(run "$AUDIT")" "64"

# 3b. Unknown flags, a second directory and a missing flag value are usage
# errors, so a misspelt gate threshold cannot silently switch the gate off.
check "sweep unknown flag"        "$(run "$SWEEP" /tmp/nonexistent --min-sucess-ratio 0.9)" "64"
check "sweep second positional"   "$(run "$SWEEP" /tmp/nonexistent /tmp/other)"              "64"
check "sweep missing value"       "$(run "$SWEEP" /tmp/nonexistent --min-success-ratio)"     "64"
check "audit unknown flag"        "$(run "$AUDIT" /tmp/nonexistent --roundtrip-limt 5)"      "64"
check "audit missing --out value" "$(run "$AUDIT" /tmp/nonexistent --out)"                   "64"

# 4. Empty directories are handled gracefully (exit 0).
mkdir -p "$TMPDIR/empty_sweep" "$TMPDIR/empty_audit"
check "sweep empty dir"           "$(run "$SWEEP" "$TMPDIR/empty_sweep")"                    "0"
check "audit empty dir"           "$(run "$AUDIT" "$TMPDIR/empty_audit" --out "$TMPDIR/out.jsonl")" "0"

# 4b. The tick profiler names a bad tick count instead of a bare "stoi".
msg=$("$PROFILE" /tmp/nonexistent.x3d abc 2>&1 >/dev/null; echo "ec=$?")
if [[ "$msg" == *"N_TICKS must be a positive integer"*"ec=2" ]]; then
    echo "ok: tick profile names a non-numeric N_TICKS"
else
    echo "FAIL: tick profile non-numeric N_TICKS: $msg"
    ((failures++))
fi
check "tick profile overflow N_TICKS" "$(run "$PROFILE" /tmp/nonexistent.x3d 99999999999)" "2"

# 5. Usage text for sweep must mention --trace.
usage=$("$SWEEP" 2>&1 || true)
if [[ "$usage" == *"--trace"* ]]; then
    echo "ok: sweep usage mentions --trace"
else
    echo "FAIL: sweep usage omits --trace"
    ((failures++))
fi

if (( failures )); then
    echo ""
    echo "corpus_tools_cli_test: $failures failure(s)"
    exit 1
fi
echo "corpus_tools_cli_test: all checks passed"
exit 0
