#!/usr/bin/env bash
# Run the libFuzzer harnesses (cmake/x3d/fuzz.cmake) for a time budget each.
#
#   scripts/fuzz.sh [SECONDS] [HARNESS...]
#
# SECONDS defaults to 60; HARNESS defaults to parse shader script lifecycle live_edit
# field_value decode draco media tiles tileset dis x3drc. Select ktx2 to enable the optional Basis Universal decoder.
# Builds the `fuzz` preset first. Corpora persist under build-fuzz/corpus/<name>
# and are seeded from repository fixtures; reproducers land in
# build-fuzz/artifacts/<name>/. Exits nonzero when any harness finds a crash.
# X3D_FUZZ_JOBS harnesses run at a time (default: one per CPU); each one's output
# prints when it ends. X3D_FUZZ_MINIMIZE=1 first cuts each corpus to a small set
# of inputs with the same edge coverage.
set -euo pipefail
cd "$(dirname "$0")/.."
secs="${1:-60}"
shift || true
harnesses=("$@")
[ ${#harnesses[@]} -eq 0 ] && harnesses=(parse shader script lifecycle live_edit field_value decode draco media tiles tileset dis x3drc)

configure_args=()
for h in "${harnesses[@]}"; do
  if [ "$h" = ktx2 ]; then configure_args+=(-DX3D_CPP_BUILD_KTX2=ON); fi
  if [ "$h" = media ]; then configure_args+=(-DX3D_CPP_BUILD_STBTT=ON -DX3D_CPP_BUILD_PLMPEG=ON); fi
  if [ "$h" = field_value ]; then configure_args+=(-DX3D_CPP_BUILD_PHYSICS=ON); fi
  if [ "$h" = dis ]; then configure_args+=(-DX3D_CPP_BUILD_DIS=ON); fi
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
    shader)
      # First byte selects the stages (see runtime/extract/tests/shader_fuzz.cpp).
      python3 - examples/wgpu_host/tests/programs.x3d "$dir" <<'EOF'
import sys
import xml.etree.ElementTree as ET
for i, shader in enumerate(ET.parse(sys.argv[1]).iter("ComposedShader")):
    vertex, fragment = (part.text.strip().encode() for part in shader.iter("ShaderPart"))
    for name, data in {"vertex": b"\0" + vertex, "fragment": b"\1" + fragment, "both": b"\2" + vertex + b"\0" + fragment}.items():
        with open(f"{sys.argv[2]}/{name}{i}", "wb") as out:
            out.write(data)
EOF
      ;;
    script)
      # Statement indices with their k bytes; 0xFF separates the functions.
      printf '\x00\x01\x05\x02\x08\x00\xff\x06\x01\x10\x02\x15\x00\xff\x18\x00' > "$dir/seed-mixed" ;;
    lifecycle | live_edit | field_value)
      # Choices in the order that the harness reads them.
      python3 - "$1" "$dir" <<'PY'
import pathlib, random, sys
random.seed(1)
size = {"lifecycle": 96, "live_edit": 500, "field_value": 250}[sys.argv[1]]
for i in range(32):
    (pathlib.Path(sys.argv[2]) / f"seed-{i}").write_bytes(random.randbytes(size))
PY
      ;;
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
    dis)
      # Datagrams, each after a control byte and its length (see runtime/io/dis/tests/dis_fuzz.cpp):
      # one PDU of each type the DIS nodes read, all from or about entity 1/1/1.
      python3 - "$dir" <<'PY'
import pathlib, struct, sys
ID = struct.pack(">3H", 1, 1, 1)
def pdu(kind, body, size):
    return (struct.pack(">BBBBIHH", 6, 1, kind, 1, 0, size, 0) + body).ljust(size, b"\0")
state = pdu(1, ID + bytes([1, 2, 1]), 144 + 32)
moving = bytearray(state)
struct.pack_into(">3f", moving, 36, 1, 2, 3)  # velocity
moving[88] = 4  # dead reckoning algorithm RVW
seeds = {
    "entity-state": [state, bytes(moving)],
    "fire": [pdu(2, ID * 4, 96)], "detonation": [state, pdu(3, ID * 4, 104)],
    "collision": [pdu(4, ID * 2, 60)], "create": [pdu(11, ID * 2, 28)],
    "remove": [state, pdu(12, ID * 2, 28), state],
    "transmitter": [pdu(25, ID + b"\0\1", 104)], "receiver": [pdu(27, ID + b"\0\1", 36)],
    "signal": [pdu(26, ID + b"\0\0" + bytes(8) + b"\0\x20", 36)],
}
for name, datagrams in seeds.items():
    data = b"".join(b"\1" + struct.pack("<H", len(d)) + d for d in datagrams)
    (pathlib.Path(sys.argv[1]) / name).write_bytes(data)
PY
      ;;
    x3drc)
      cp adapters/x3drc/tests/fuzz_corpus/* "$dir"/ ;;
  esac
}

# Inputs that a harness which runs whole scenes gets through in a second. A run
# replays its corpus first, so with a larger corpus it starts from a random
# sample that takes about half of its time.
declare -A per_second=([script]=4 [lifecycle]=1 [live_edit]=3 [field_value]=25)

run() { # name
  local h="$1" corpus="build-fuzz/corpus/$1" artifacts="build-fuzz/artifacts/$1/"
  local limit=20
  # Scripts that keep rewiring the scene run into the runtime's limits only after
  # hundreds of program loads, about ten seconds under ASan.
  [ "$h" = lifecycle ] && limit=60
  local flags=(-artifact_prefix="$artifacts" -timeout="$limit" -rss_limit_mb=4096)
  if [ "${X3D_FUZZ_MINIMIZE:-}" = 1 ]; then
    local cut="build-fuzz/corpus-min/$h" before
    before="$(find "$corpus" -type f | wc -l)"
    rm -rf "$cut" && mkdir -p "$cut"
    # A merge skips inputs that crash. Keep the corpus then, so the run below
    # reports them.
    if "./build-fuzz/x3d_${h}_fuzz" -set_cover_merge=1 "${flags[@]}" "$cut" "$corpus" >"$cut.log" 2>&1 \
        && [ -z "$(find "$artifacts" -type f)" ] && [ -n "$(find "$cut" -type f)" ]; then
      rm -rf "$corpus" && mv "$cut" "$corpus"
      echo "corpus: $before inputs cut to $(find "$corpus" -type f | wc -l)"
    else
      tail -n 20 "$cut.log"
      echo "corpus: not minimized"
    fi
  fi
  [ "$h" = parse ] && flags+=(-dict=runtime/parse/tests/x3d_fuzz.dict)
  local work="$corpus" code=0 count sample
  if [ -n "${per_second[$h]:-}" ]; then
    count="$(find "$corpus" -type f | wc -l)"
    sample=$((secs * per_second[$h] / 2 + 1))
    if [ "$count" -gt "$sample" ]; then
      work="build-fuzz/corpus-sample/$h"
      rm -rf "$work" && mkdir -p "$work"
      find "$corpus" -type f | shuf -n "$sample" | xargs cp -t "$work"
      echo "corpus: starting from $sample of $count inputs"
    fi
  fi
  "./build-fuzz/x3d_${h}_fuzz" "$work" "${flags[@]}" -max_total_time="$secs" -print_final_stats=1 || code=$?
  if [ "$work" != "$corpus" ]; then find "$work" -type f -exec cp -t "$corpus" {} +; fi
  return "$code"
}

jobs="${X3D_FUZZ_JOBS:-$(nproc)}"
mkdir -p build-fuzz/logs
declare -A name_of=()
status=0
report() { # waits for one harness
  local pid code=0
  wait -n -p pid || code=$?
  local h="${name_of[$pid]}"
  unset "name_of[$pid]"
  echo "== x3d_${h}_fuzz for ${secs}s"
  cat "build-fuzz/logs/$h.log"
  if [ "$code" -ne 0 ]; then
    echo "FAIL: x3d_${h}_fuzz found a crash (build-fuzz/artifacts/$h/)"
    status=1
  fi
}
for h in "${harnesses[@]}"; do
  seed "$h"
  mkdir -p "build-fuzz/artifacts/$h"
  if [ "${#name_of[@]}" -ge "$jobs" ]; then report; fi
  run "$h" >"build-fuzz/logs/$h.log" 2>&1 &
  name_of[$!]="$h"
done
while [ "${#name_of[@]}" -gt 0 ]; do report; done
exit $status
