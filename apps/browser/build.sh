#!/usr/bin/env bash
# Builds the C library and the browser into build-browser/.
set -euo pipefail
cd "$(dirname "$0")/../.."
build=build-browser
source apps/browser/env.sh
options=(-DX3D_CPP_BUILD_X3DRC=ON)
if [[ ${OS:-} == Windows_NT ]]; then
  # The X3DRC server is for POSIX systems. For the C runtime see .cargo/config.toml.
  options=(-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded)
fi
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DX3D_CPP_WERROR=OFF \
  -DX3D_CPP_SHARED_NODES=OFF -DX3D_CPP_BUILD_TESTS=OFF -DX3D_CPP_BUILD_C_API=ON -DX3D_CPP_BUILD_PLMPEG=ON \
  -DX3D_CPP_BUILD_DIS=ON -DX3D_CPP_BUILD_PHYSICS=ON "${options[@]}"
cmake --build "$build" --target x3d_c
apps/browser/egui/fetch.sh
export CARGO_TARGET_DIR="$PWD/$build/cargo" X3D_C_LIB_DIR="$PWD/$build/adapters/c_api"
if [[ ${OS:-} == Windows_NT ]]; then
  # Windows looks for it beside the program.
  mkdir -p "$CARGO_TARGET_DIR/release"
  cp "$build/x3d_c.dll" "$CARGO_TARGET_DIR/release/"
fi
cd apps/browser
bash worlds/stage.sh "$CARGO_TARGET_DIR/release/worlds"
cargo build --locked --release
