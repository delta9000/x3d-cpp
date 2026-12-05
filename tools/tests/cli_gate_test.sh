#!/usr/bin/env bash
# x3d_cli_gate baseline handling (no corpus needed: the baseline is read first).
set -euo pipefail
CLI="$1"
GATE="$2"
TD=$(mktemp -d)
trap 'rm -rf "$TD"' EXIT
mkdir -p "$TD/goldens"
printf '# cli-gate baseline\n# validate: 0/0\ncheck_key\tresult\n' > "$TD/goldens/cli-gate-baseline.tsv"
if "$GATE" "$CLI" "$TD/corpus" "$TD/goldens" --gate > "$TD/gate.log" 2>&1; then
    echo "FAIL: a header-only baseline was accepted" >&2
    exit 1
fi
grep -q 'baseline not found or empty' "$TD/gate.log"
echo "ok: a header-only baseline counts as empty"
