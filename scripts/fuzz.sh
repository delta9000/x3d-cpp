#!/usr/bin/env bash
# Run the libFuzzer harnesses (cmake/x3d/fuzz.cmake) for a time budget each.
#
#   scripts/fuzz.sh [SECONDS] [HARNESS...]
#
# SECONDS defaults to 60; HARNESS defaults to parse script decode draco media
# tiles tileset x3drc. Select ktx2 to enable the optional Basis Universal decoder.
# Builds the `fuzz` preset first. Corpora persist under build-fuzz/corpus/<name>
# and are seeded from repository fixtures; reproducers land in
# build-fuzz/artifacts/<name>/. Exits nonzero when any harness finds a crash.
set -euo pipefail
cd "$(dirname "$0")/.."
secs="${1:-60}"
shift || true
harnesses=("$@")
[ ${#harnesses[@]} -eq 0 ] && harnesses=(parse script decode draco media tiles tileset x3drc)

configure_args=()
for h in "${harnesses[@]}"; do
  if [ "$h" = ktx2 ]; then configure_args+=(-DX3D_CPP_BUILD_KTX2=ON); fi
  if [ "$h" = media ]; then configure_args+=(-DX3D_CPP_BUILD_STBTT=ON -DX3D_CPP_BUILD_PLMPEG=ON); fi
done
cmake --preset fuzz "${configure_args[@]}" >/dev/null
targets=()
for h in "${harnesses[@]}"; do targets+=("x3d_${h}_fuzz"); done
cmake --build --preset fuzz --target "${targets[@]}"

seed() { # name
  local dir="build-fuzz/corpus/$1"
  mkdir -p "$dir"
  case "$1" in
    parse)
      cp runtime/parse/tests/fuzz_corpus/* "$dir"/ ;;
    script)
      # Statement indices with their k bytes; 0xFF separates the functions.
      printf '\x00\x01\x05\x02\x08\x00\xff\x06\x01\x10\x02\x15\x00\xff\x18\x00' > "$dir/seed-mixed" ;;
    decode)
      # First byte selects the decoder (see runtime/io/tests/decode_fuzz.cpp).
      { printf '\x04'; cat tests/scenes/Sound/probe-source.wav; } > "$dir/wav"
      { printf '\x05'; cat runtime/import/tests/fixtures/twobox.glb; } > "$dir/glb"
      for f in runtime/import/tiles/tests/fixtures/*.gltf; do
        { printf '\x06'; cat "$f"; } > "$dir/$(basename "$f")"
      done
      { printf '\x07'; cat runtime/import/tests/fixtures/mixed-order.bvh; } > "$dir/bvh"
      printf '\x01NRRD0004\ntype: uint8\ndimension: 3\nsizes: 2 2 2\nencoding: raw\n\n\x00\x40\x80\xff\x10\x20\x30\x40' > "$dir/nrrd" ;;
    draco)
      cp runtime/import/tests/fixtures/draco/Box/glTF-Draco/Box.bin "$dir/box"
      cp runtime/import/tests/fixtures/draco/points.drc "$dir/points" ;;
    ktx2)
      cp runtime/io/tests/fixtures/texture/ktx2/*.ktx2 "$dir"/ ;;
    media)
      # First byte selects the decoder (see runtime/io/tests/media_fuzz.cpp).
      for f in runtime/io/plmpeg/tests/fixtures/*.m*; do
        { printf '\x01'; cat "$f"; } > "$dir/$(basename "$f")"
      done
      font="$(find /usr/share/fonts -name '*.ttf' -size -200k 2>/dev/null | head -n 1)"
      if [ -n "$font" ]; then { printf '\x00'; cat "$font"; } > "$dir/font"; fi ;;
    tiles)
      # The files of the tileset seeds, one each.
      python3 - runtime/import/tiles/tests/fuzz_corpus "$dir" <<'PY'
import pathlib, sys
for seed in pathlib.Path(sys.argv[1]).iterdir():
    for i, part in enumerate(seed.read_bytes().split(b"\n=file=\n")[1:]):
        (pathlib.Path(sys.argv[2]) / f"{seed.name}-{i}").write_bytes(part)
PY
      ;;
    tileset)
      cp runtime/import/tiles/tests/fuzz_corpus/* "$dir"/ ;;
    x3drc)
      cp adapters/x3drc/tests/fuzz_corpus/* "$dir"/ ;;
  esac
}

status=0
for h in "${harnesses[@]}"; do
  seed "$h"
  mkdir -p "build-fuzz/artifacts/$h"
  extra=()
  [ "$h" = parse ] && extra+=(-dict=runtime/parse/tests/x3d_fuzz.dict)
  echo "== x3d_${h}_fuzz for ${secs}s"
  if ! "./build-fuzz/x3d_${h}_fuzz" "build-fuzz/corpus/$h" "${extra[@]}" \
      -artifact_prefix="build-fuzz/artifacts/$h/" -max_total_time="$secs" \
      -timeout=20 -rss_limit_mb=4096 -print_final_stats=1; then
    echo "FAIL: x3d_${h}_fuzz found a crash (build-fuzz/artifacts/$h/)"
    status=1
  fi
done
exit $status
