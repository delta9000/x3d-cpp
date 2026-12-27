#!/usr/bin/env bash
# From the repository root. The native executable can also use a hardware ICD.
set -euo pipefail
build="build-wgpu"
python3 examples/wgpu_host/generate.py --check
cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DX3D_CPP_WERROR=OFF \
  -DX3D_CPP_BUILD_TESTS=OFF -DX3D_CPP_BUILD_CPURASTER=ON -DX3D_CPP_BUILD_C_API=ON -DX3D_CPP_BUILD_PLMPEG=ON
cmake --build "$build" --target x3d_c x3d_cpu_raster
export CARGO_TARGET_DIR="$PWD/$build/cargo" X3D_C_LIB_DIR="$PWD/$build/adapters/c_api"
cargo build --locked --release --manifest-path examples/wgpu_host/Cargo.toml
if [[ -z ${VK_DRIVER_FILES:-} ]]; then
  for icd in /usr/share/vulkan/icd.d/lvp_icd*.json; do
    if [[ -f $icd ]]; then export VK_DRIVER_FILES="$icd"; break; fi
  done
fi
export X3D_REQUIRE_LAVAPIPE=1
# Every render runs under the Khronos validation layer and fails on an error.
# The layer's shader cache would skip modules it has already checked.
export X3D_VULKAN_VALIDATION=1 VK_KHRONOS_VALIDATION_CHECK_SHADERS_CACHING=false
export LP_NUM_THREADS=${LP_NUM_THREADS:-4}
check=(python3 examples/wgpu_host/pixels.py "$CARGO_TARGET_DIR/release/x3d-wgpu"
       "$build/examples/cpu_raster/x3d_cpu_raster" "${X3D_WGPU_OUT:-$build/pixels}")
status=0
export X3D_BENCH_DIR="$PWD/$build/bench"
python3 scripts/gen_bench_scenes.py "$X3D_BENCH_DIR" city100 inline80 animated50
# The CAVE frames (exact and live) draw the same retained pipeline over 10k-object scenes;
# under the layer one scene alone takes 25 minutes on lavapipe.
env -u X3D_VULKAN_VALIDATION cargo test --locked --release --manifest-path examples/wgpu_host/Cargo.toml \
  -- --include-ignored --nocapture --test-threads=1 shaders_are_valid retained_cave_views live_cave_views room_targets \
  headlight_follows_head small_edits draw_into_host_targets skinned_poses shadowed_cave_views host_driven_frame \
  mixed_cave_views dependent_cave_views cube_light_switched_on unflagged_edits undrawn_frames mirrored_shapes undrawn_captures program_edits \
  draw_order_after_edits \
  shared_images shared_meshes streamed_frame_lifetime skinned_normal_frames movies_play_in_place moved_splats splat_cuts splat_lod_eyes window_views still_views browser_options line_views corner_views oversized_meshes undrawable_shapes background_images displayed_boxes || status=1
python3 examples/web/webgpu/off_axis.py "$build/examples/cpu_raster/x3d_cpu_raster" "$CARGO_TARGET_DIR/release/x3d-wgpu" || status=1
"${check[@]}" || status=1
"${check[@]}" --suite examples/web/webgpu/scenes || status=1
"${check[@]}" --suite tests/scenes || status=1
exit "$status"
