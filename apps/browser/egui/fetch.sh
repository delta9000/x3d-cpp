#!/usr/bin/env bash
# egui 0.38 asks for wgpu 30 and the renderer uses wgpu 31. This puts patched
# copies of the three egui crates that name wgpu into egui/crates, where
# Cargo.toml looks for them. Delete this directory once egui moves to wgpu 31.
set -euo pipefail
cd "$(dirname "$0")"
stamp=$(cat fetch.sh wgpu31.patch | sha256sum)
if [[ -f crates/stamp && $(<crates/stamp) == "$stamp" ]]; then exit 0; fi
new=$(mktemp -d)
trap 'rm -rf "$new"' EXIT
while read -r sum name; do
  curl -sSfL --retry 3 -o "$new/$name.crate" "https://static.crates.io/crates/${name%-*}/$name.crate"
  echo "$sum  $new/$name.crate" | sha256sum --check --quiet
  tar -xzf "$new/$name.crate" -C "$new"
  rm "$new/$name.crate"
done <<'SUMS'
e82e660b4546ed85f3130a3aed566861d59fa3b01ed2dc61c42b63224c64088e egui-wgpu-0.38.1
a824764eaf4d7d9752c4642a54c105f0cbe35068823520b0120604b1b15f03fe eframe-0.38.1
be56f03a22813b10801b61e4f4e7e1ee26fae0f461c617920387bde44749f101 egui_kittest-0.38.1
SUMS
patch --quiet -d "$new" -p1 < wgpu31.patch
rm -rf crates
mkdir crates
mv "$new"/*/ crates/
echo "$stamp" > crates/stamp
