#!/usr/bin/env bash
# Build the GLSL compiler the browser renderer loads for authors' shaders: build.sh OUT.wasm [webgl].
# It writes WGSL, or GLSL ES for WebGL2.
# Needs cargo with the wasm32-unknown-unknown target, and wasm-opt from emsdk or Binaryen.
set -euo pipefail
out="$(realpath -m "$1")"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
target="${CARGO_TARGET_DIR:-$here/../../../build-web/cargo}"
optimizer="$(command -v wasm-opt || echo "${EMSDK:-}/upstream/bin/wasm-opt")"
[ -x "$optimizer" ] || { echo "glsl: wasm-opt not found (source emsdk_env.sh)"; exit 1; }
# A shader that needs more than 256 MiB to compile traps instead of growing the page.
RUSTFLAGS="-C link-arg=--max-memory=268435456" \
  cargo build --manifest-path "$here/Cargo.toml" --target-dir "$target" --release --locked --target wasm32-unknown-unknown ${2:+--features "$2"}
mkdir -p "$(dirname "$out")"
"$optimizer" -Oz --all-features "$target/wasm32-unknown-unknown/release/x3d_web_glsl.wasm" -o "$out"
