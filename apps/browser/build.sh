#!/usr/bin/env bash
# Builds the C library and the browser into build-browser/.
set -euo pipefail
cd "$(dirname "$0")/../.."
build=build-browser
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DX3D_CPP_WERROR=OFF \
  -DX3D_CPP_SHARED_NODES=OFF -DX3D_CPP_BUILD_TESTS=OFF -DX3D_CPP_BUILD_C_API=ON -DX3D_CPP_BUILD_PLMPEG=ON \
  -DX3D_CPP_BUILD_X3DRC=ON -DX3D_CPP_BUILD_DIS=ON
cmake --build "$build" --target x3d_c
apps/browser/egui/fetch.sh
export CARGO_TARGET_DIR="$PWD/$build/cargo" X3D_C_LIB_DIR="$PWD/$build/adapters/c_api"
cargo build --locked --release --manifest-path apps/browser/Cargo.toml
