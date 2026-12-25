#!/usr/bin/env bash
# Run every suite scene and a kiosk for a long session, and fail when memory
# keeps growing.
#
#   scripts/soak.sh [SECONDS]
#
# SECONDS (default 2) bounds each scene in each mode of x3d_scene_soak
# (tools/scene_soak.cpp): tick, edit, reload and the built-in Script scenes.
# x3d_kiosk_soak (tools/kiosk_soak.cpp) runs 300,000 ticks whatever SECONDS is.
# Builds build-soak/ (Release, with physics) first. One process per CPU, then
# the kiosk; the whole log is build-soak/soak.log.
set -euo pipefail
cd "$(dirname "$0")/.."
secs="${1:-2}"
cmake -S . -B build-soak -G Ninja -DCMAKE_BUILD_TYPE=Release -DX3D_CPP_BUILD_PHYSICS=ON \
  -DX3D_CPP_BUILD_C_API=ON -DX3D_CPP_BUILD_X3DRC=ON -DX3D_CPP_PER_HEADER_CHECKS=OFF >/dev/null
cmake --build build-soak --target x3d_scene_soak x3d_kiosk_soak

shards="$(nproc)"
rm -f build-soak/soak-*.log
soak() { # shard
  local status=0
  for mode in scripts edit tick reload; do
    local scenes=tests/scenes
    [ "$mode" = scripts ] && scenes=tests/scenes/Sound
    build-soak/x3d_scene_soak "$mode" --seconds "$secs" --shard "$1/$shards" "$scenes" || status=1
  done
  return "$status"
}
pids=()
for shard in $(seq "$shards"); do
  soak "$shard" >"build-soak/soak-$shard.log" 2>&1 &
  pids+=($!)
done
status=0
for pid in "${pids[@]}"; do wait "$pid" || status=1; done
build-soak/x3d_kiosk_soak >build-soak/soak-kiosk.log 2>&1 || status=1
cat build-soak/soak-*.log >build-soak/soak.log
grep -v '^ok ' build-soak/soak.log || true
echo "$(grep -c '^ok ' build-soak/soak.log) clean runs, $(grep -cv '^ok ' build-soak/soak.log || true) problems"
exit "$status"
