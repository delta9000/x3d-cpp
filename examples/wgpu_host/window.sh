#!/usr/bin/env bash
# Times the window view on this machine's GPU. Arguments are scene files.
set -euo pipefail
cd "$(dirname "$0")/../.."
build=build-wgpu
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DX3D_CPP_WERROR=OFF \
  -DX3D_CPP_BUILD_TESTS=OFF -DX3D_CPP_BUILD_CPURASTER=ON -DX3D_CPP_BUILD_C_API=ON
cmake --build "$build" --target x3d_c
export CARGO_TARGET_DIR="$PWD/$build/cargo" X3D_C_LIB_DIR="$PWD/$build/adapters/c_api"
cargo build --locked --release --manifest-path examples/wgpu_host/Cargo.toml
if (($# == 0)); then
  scenes=(city100 b10 shadows lines splats)
  python3 scripts/gen_bench_scenes.py "$build/bench" "${scenes[@]}"
  set -- "${scenes[@]/#/$build/bench/}"
  set -- "${@/%/.x3d}"
fi
for scene; do "$CARGO_TARGET_DIR/release/x3d-wgpu" --window "$scene" 10; done
