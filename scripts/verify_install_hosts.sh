#!/usr/bin/env bash
# Runs one small host per language against an installed prefix, as a program
# outside this repository uses it (tests/install_hosts). Each host loads the
# same world with a resource callback, ticks it, reads what it shows and must
# print expected.txt. Hosts: dlopen (C), python, rust, swift, node.
# verify_install_embed.sh has the C hosts that link the library.
# Without names, a host whose tools are missing is skipped; a named one must run.
# Python and Rust fetch build tools (hatchling, bindgen) from the network.
set -euo pipefail

if [ "$#" -lt 2 ]; then
  echo "usage: $0 <prefix> <work-dir> [host...]" >&2
  exit 2
fi
repo_root="$(cd "$(dirname "$0")/.." && pwd)"
prefix="$(cd "$1" && pwd)"
mkdir -p "$2"
work="$(cd "$2" && pwd)"
shift 2
hosts=("$@")
required=1
if [ "${#hosts[@]}" -eq 0 ]; then
  hosts=(dlopen python rust swift node)
  required=0
fi

src="$repo_root/tests/install_hosts"
fail() { echo "install hosts: $*" >&2; exit 1; }
have() { command -v "$1" >/dev/null 2>&1; }

library="$(find "$prefix" -name 'libx3d_c.so' -o -name 'libx3d_c.dylib' | head -n 1)"
[ -n "$library" ] || fail "no libx3d_c under $prefix"
libdir="$(dirname "$library")"
cc="${CC:-cc}"
header="$prefix/include/x3d/x3d_c.h"
version_of() { sed -n "s/^#define $1 \([0-9]*\).*/\1/p" "$header"; }
major="$(version_of X3D_C_API_VERSION)"
minor="$(version_of X3D_C_API_MINOR)"

node_include() {
  local root
  root="$(node -p 'require("node:path").resolve(process.execPath, "../../include/node")')"
  [ -f "$root/node_api.h" ] && echo "$root"
}

# What a host needs on this machine; prints what is missing.
missing() {
  case "$1" in
    dlopen) ;;
    python) python3 -m pip --version >/dev/null 2>&1 || echo "python3 with pip" ;;
    rust) have cargo || echo cargo ;;
    swift) have swiftc || echo swiftc ;;
    node) { have node && node_include >/dev/null; } || echo "node with its headers" ;;
    *) fail "unknown host $1" ;;
  esac
}

run_dlopen() {
  local dl=()
  [ "$(uname)" = Darwin ] || dl=(-ldl)
  "$cc" -std=gnu99 -Wall -Wextra -Werror "-I$prefix/include" "$src/host.c" \
    -o "$work/host" ${dl[@]+"${dl[@]}"}
  "$work/host" "$src" "$library"
}
run_python() {
  rm -rf "$work/python"
  # pip builds inside the source directory it is given.
  cp -R "$repo_root/adapters/c_api/python" "$work/python"
  python3 -m pip install --quiet --disable-pip-version-check --no-deps --target "$work/python/site" "$work/python" >&2
  PYTHONPATH="$work/python/site" X3D_C_LIBRARY="$library" python3 "$src/host.py" "$src"
}
run_rust() {
  rm -rf "$work/rust/x3d" "$work/rust/host"
  mkdir -p "$work/rust"
  cp -R "$repo_root/adapters/c_api/rust" "$work/rust/x3d"
  cp -R "$src/rust" "$work/rust/host"
  (cd "$work/rust/host" &&
    X3D_C_PREFIX="$prefix" CARGO_TARGET_DIR="$work/rust/target" cargo build --quiet --locked >&2)
  "$work/rust/target/debug/x3d-install-host" "$src"
  # The same with what pkg-config says, and with Cargo in place of the run path.
  rm "$work/rust/host/build.rs"
  (cd "$work/rust/host" &&
    env -u X3D_C_PREFIX -u X3D_C_LIB_DIR -u X3D_C_INCLUDE_DIR PKG_CONFIG_PATH="$libdir/pkgconfig" \
      CARGO_TARGET_DIR="$work/rust/target" cargo run --quiet --locked -- "$src") >"$work/rust/cargo_run.txt"
  "$work/rust/target/debug/x3d-install-host" "$src" >/dev/null 2>&1 &&
    fail "the program without a run path starts without Cargo, so cargo run proves nothing"
  diff -u "$work/rust.txt" "$work/rust/cargo_run.txt"
}
run_swift() {
  swiftc -warnings-as-errors -module-cache-path "$work/swift-modules" "$src/swift/main.swift" -o "$work/host_swift" \
    -I "$prefix/include" -L "$libdir" -Xlinker -rpath -Xlinker "$libdir"
  "$work/host_swift" "$src"
}
run_node() {
  local shared=(-shared -fPIC)
  [ "$(uname)" != Darwin ] || shared=(-bundle -undefined dynamic_lookup)
  "$cc" -std=c11 -Wall -Wextra -Werror "${shared[@]}" -isystem "$(node_include)" "-I$prefix/include" \
    "$src/node/addon.c" -o "$work/addon.node" "-L$libdir" -lx3d_c "-Wl,-rpath,$libdir"
  node "$src/node/host.mjs" "$src" "$work/addon.node"
}

ran="" running=""
trap '[ -z "$running" ] || echo "install hosts: $running failed" >&2' EXIT
for host in "${hosts[@]}"; do
  lacks="$(missing "$host")"
  if [ -n "$lacks" ]; then
    [ "$required" = 0 ] || fail "$host needs $lacks"
    echo "install hosts: $host skipped, no $lacks"
    continue
  fi
  # Not in a condition, which would turn off `set -e` inside the function.
  running="$host"
  "run_$host" >"$work/$host.txt"
  running=""
  # The first line is the library's ABI, which has to be the header's.
  diff -u <(printf 'abi %s.%s\n' "$major" "$minor"; cat "$src/expected.txt") "$work/$host.txt" ||
    fail "$host printed something else than expected.txt"
  ran="$ran${ran:+, }$host"
done
[ -n "$ran" ] || fail "no host ran"
echo "install hosts: passed ($ran)"
