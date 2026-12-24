#!/usr/bin/env bash
# Tests the browser in a window without a display, on Mesa's lavapipe and a
# silent sound device.
set -euo pipefail
cd "$(dirname "$0")"
bash build.sh
build="$PWD/../../build-browser"
export CARGO_TARGET_DIR="$build/cargo" X3D_C_LIB_DIR="$build/adapters/c_api"
cargo fmt --check
cargo clippy --locked --release --all-targets -- -D warnings
if [[ -z ${VK_DRIVER_FILES:-} ]]; then
  for icd in /usr/share/vulkan/icd.d/lvp_icd*.json; do
    if [[ -f $icd ]]; then export VK_DRIVER_FILES="$icd"; break; fi
  done
fi
export ALSA_CONFIG_PATH="$PWD/tests/silent-alsa.conf" X3D_BROWSER_SOUND=1
cargo test --locked --release
