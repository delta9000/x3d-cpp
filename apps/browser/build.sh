#!/usr/bin/env bash
# Builds the C library and the browser into build-browser/.
set -euo pipefail
cd "$(dirname "$0")/../.."
build=build-browser
source apps/browser/env.sh
# All that is missing at once, not a part of it after each ten minutes.
missing=()
python=python3
if [[ ${OS:-} == Windows_NT ]]; then python=python; fi
for tool in cmake ninja cargo curl patch node "$python" "${SLANGC:-slangc}"; do
  command -v "$tool" > /dev/null || missing+=("$tool")
done
if [[ $(uname) == Linux ]]; then
  if command -v pkg-config > /dev/null; then
    for library in alsa libudev; do
      pkg-config --exists "$library" || missing+=("the headers of $library")
    done
  else
    missing+=(pkg-config)
  fi
fi
if ((${#missing[@]})); then
  echo "The browser's build also needs:" >&2
  printf '  %s\n' "${missing[@]}" >&2
  echo "docs/wiki/how-to/build-the-desktop-browser.md says where to get them." >&2
  exit 1
fi
options=(-DX3D_CPP_BUILD_X3DRC=ON)
if [[ ${OS:-} == Windows_NT ]]; then
  # For the C runtime see .cargo/config.toml.
  options+=(-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded)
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
