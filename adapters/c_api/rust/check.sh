#!/usr/bin/env bash
# Usage: check.sh LIB_DIR, the directory of the built x3d_c library.
set -euo pipefail
X3D_C_LIB_DIR="$(cd "$1" && pwd)"
export X3D_C_LIB_DIR
export CARGO_TARGET_DIR="${CARGO_TARGET_DIR:-$X3D_C_LIB_DIR/cargo}"
cd "$(dirname "$0")"
cargo fmt --check
cargo clippy --locked --all-targets -- -D warnings
cargo test --locked
