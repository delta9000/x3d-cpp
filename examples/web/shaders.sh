#!/usr/bin/env bash
# Write the shaders of both renderers, and the GLSL compilers they load for authors' shaders, into
# a staged site: shaders.sh SITE. Needs Python, slangc, cargo with the wasm32-unknown-unknown
# target, and wasm-opt (build.sh).
set -euo pipefail
site="$1"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export CARGO_TARGET_DIR="${CARGO_TARGET_DIR:-$here/../../build-web/cargo}"
cargo build --manifest-path "$here/glsl/Cargo.toml" --release --locked --features wgsl --bin wgsl2gles
python3 "$here/gen_shaders.py" "$here/shaders/modules.json" browser "$site/webgpu/shaders.js"
python3 "$here/gen_shaders.py" "$here/shaders/modules.json" webgl "$site/webgl/shaders.js" "$CARGO_TARGET_DIR/release/wgsl2gles"
bash "$here/glsl/build.sh" "$site/webgpu/glsl.wasm"
bash "$here/glsl/build.sh" "$site/webgl/glsl.wasm" webgl
