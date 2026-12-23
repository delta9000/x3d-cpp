#!/usr/bin/env bash
# Validate the out-of-SDK renderer consumers that `mise run ci` does not build.
#
# `mise run ci` compiles the SDK + tests only. The two example renderers —
# examples/cpu_raster/ (headless CPU raster) and examples/poc_renderer/ (OpenGL) —
# are OFF by default and built only via `mise run cpuraster` / `mise run poc`, so
# an SDK-wide refactor (e.g. ADR-0039's x3d::core / x3d::nodes namespace move)
# silently breaks them and nothing notices until someone runs an example by hand.
#
# This gate builds both, runs their --headless probes, and exercises the real GL
# pipeline headlessly under Xvfb — requesting mesa software GL (llvmpipe) so the
# run is reproducible on a GPU-less box — mirroring the sibling ../x3d-render
# validation path (GLFW offscreen + glReadPixels). It captures and checks the
# renderer's own GL_VERSION/GL_RENDERER banner rather than assuming the software
# request was honored, since it is known to be ignored on some GLX driver paths.
# It is the single source of truth shared by `mise run validate-examples` and CI.
set -euo pipefail
cd "$(dirname "$0")/.."

SCENE=examples/cpu_raster/assets/raster_smoke.x3d
SHOT="$(mktemp -d)/poc_smoke.ppm"

echo "== build cpu_raster (X3D_CPP_BUILD_CPURASTER=ON) =="
cmake -S . -B build-cpuraster -G Ninja -DX3D_CPP_BUILD_CPURASTER=ON -DX3D_CPP_BUILD_TESTS=ON -DX3D_CPP_WERROR=ON >/dev/null
cmake --build build-cpuraster --target x3d_cpu_raster x3d_cpuraster_tests
ctest --test-dir build-cpuraster -R '^x3d_cpuraster_' --no-tests=error --output-on-failure -j "$(nproc)"
CPU=build-cpuraster/examples/cpu_raster/x3d_cpu_raster

echo "== build x3d2svg (X3D_CPP_BUILD_X3D2SVG=ON; façade-only, no deps) =="
cmake -S . -B build-x3d2svg -G Ninja -DX3D_CPP_BUILD_X3D2SVG=ON >/dev/null
cmake --build build-x3d2svg --target x3d_x3d2svg x3d_x3d2svg_project
SVG=build-x3d2svg/examples/x3d2svg/x3d_x3d2svg

echo "== build poc_renderer (X3D_CPP_BUILD_POC=ON; FetchContent GLFW) =="
cmake -S . -B build-poc -G Ninja -DX3D_CPP_BUILD_POC=ON >/dev/null
cmake --build build-poc --target x3d_poc_renderer x3d_poc_input x3d_poc_draw_math
POC=build-poc/examples/poc_renderer/x3d_poc_renderer

echo "== cpu_raster --headless (no GL) =="
"$CPU" "$SCENE" --headless

echo "== cpu_raster gallery render smoke (non-blank subset) =="
# Gate: a few first-party gallery scenes must not render to a flat,
# background-only frame. Small deterministic renders (no goldens committed) —
# the check is "did a subject appear", via tools/tests/check_scene_nonblank.py.
# Scenes chosen for feature diversity: raster_smoke (flagship baseline),
# hero_pbr_grid (PhysicalMaterial), hero_teapot_nurbs (NURBS tessellation).
CPU_SHOT_DIR="$(mktemp -d)"
for scene in \
  examples/cpu_raster/assets/raster_smoke.x3d \
  examples/cpu_raster/assets/gallery/hero_pbr_grid.x3d \
  examples/cpu_raster/assets/gallery/hero_teapot_nurbs.x3d
do
  name="$(basename "$scene" .x3d)"
  shot="$CPU_SHOT_DIR/$name.ppm"
  "$CPU" "$scene" -o "$shot" -w 160 -H 120
  python3 tools/tests/check_scene_nonblank.py "$shot" --label "$name"
done
echo "OK: gallery render subset is non-blank"

echo "== x3d2svg --headless (façade-only extract + project) =="
"$SVG" examples/x3d2svg/assets/smoke.x3d --headless
ctest --test-dir build-x3d2svg -R x3d_x3d2svg --output-on-failure

echo "== poc --headless (no GL) =="
"$POC" --headless "$SCENE"

gl_launcher=(xvfb-run -a)
if [[ ${X3D_POC_OSMESA:-} == 1 ]]; then gl_launcher=(); fi
software_gl() {
  "${gl_launcher[@]}" env -u WAYLAND_DISPLAY -u XDG_SESSION_TYPE \
    LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe __GLX_VENDOR_LIBRARY_NAME=mesa "$@"
}

echo "== poc --screenshot with software GL =="
# We ask for mesa/llvmpipe so this is reproducible on a GPU-less box: NVIDIA's
# GLX is known to ignore LIBGL_ALWAYS_SOFTWARE on some setups, so we also steer
# GLVND to the mesa vendor. That is a request, not a guarantee -- so rather than
# asserting "software Mesa" happened, capture the renderer's own GL_VERSION/
# GL_RENDERER stderr banner (main.cpp logs it right after context creation) and
# check what actually rendered.
GL_LOG="$(mktemp -d)/poc_gl.log"
software_gl "$POC" --screenshot "$SHOT" "$SCENE" 2>&1 | tee "$GL_LOG" >&2

if [ ! -s "$SHOT" ]; then
  echo "FAIL: GL screenshot missing or empty: $SHOT" >&2
  exit 1
fi

GL_RENDERER_LINE="$(grep -m1 '^\[poc\] GL_RENDERER' "$GL_LOG" || true)"
GL_VERSION_LINE="$(grep -m1 '^\[poc\] GL_VERSION' "$GL_LOG" || true)"
if [ -z "$GL_RENDERER_LINE" ]; then
  echo "FAIL: poc did not log a [poc] GL_RENDERER line to stderr ($GL_LOG) -- cannot verify what actually rendered" >&2
  exit 1
fi

if echo "$GL_RENDERER_LINE" | grep -qiE 'llvmpipe|softpipe|swrast|software rasterizer'; then
  echo "OK: GL pipeline produced a $(stat -c%s "$SHOT")-byte frame on software Mesa (confirmed -- $GL_RENDERER_LINE)"
else
  echo "NOTE: GL pipeline produced a $(stat -c%s "$SHOT")-byte frame, but it did NOT render on software Mesa/llvmpipe -- LIBGL_ALWAYS_SOFTWARE/GLVND overrides were evidently not honored on this box's GLX path."
  echo "NOTE: actual renderer -- $GL_VERSION_LINE / $GL_RENDERER_LINE"
  echo "NOTE: the real GL pipeline was still exercised end-to-end on real hardware; what is NOT proven here is the GPU-less/software-Mesa reproducibility this gate also aims for."
fi

# GL MASK alpha-cutout regression
# A MASK panel textured with a sub-cutoff alpha (0.235 < alphaCutoff 0.5) and a
# fully-opaque material (so it lives in the OPAQUE pass) must be removed only by
# the fragment shader's MASK discard -> the frame is ~100% Background. The opaque
# control (same panel, no alphaMode) renders solid -> Background clearly < 100%.
# Background dominance detects whole-panel discard despite Mesa shading noise.
echo "== poc MASK alpha-cutout gate (RND-1) =="
MASK_DIR="$(mktemp -d)"
poc_shot() { # $1 = out PPM, $2 = scene
  software_gl "$POC" --screenshot "$1" "$2" >/dev/null 2>&1
}
poc_shot "$MASK_DIR/opaque.ppm" examples/poc_renderer/assets/alpha_mask_opaque.x3d
poc_shot "$MASK_DIR/mask.ppm"   examples/poc_renderer/assets/alpha_mask_cutout.x3d
# Positive control first: the panel must render, else an all-background mask frame
# would pass for the wrong reason (empty scene rather than a working discard).
python3 scripts/check_screenshot_bg.py "$MASK_DIR/opaque.ppm" \
  --bg 0,0,153 --tol 30 --max 0.85 --label rnd1-control
python3 scripts/check_screenshot_bg.py "$MASK_DIR/mask.ppm" \
  --bg 0,0,153 --tol 30 --min 0.99 --label rnd1-mask
echo "OK: MASK cutout fully discarded; opaque control rendered (RND-1 guard)"

# shape FillProperties GL pixel regression
# Exercise the actual PoC shaders through --screenshot/glReadPixels under the
# same Mesa setup as the other GL fixtures.
echo "== poc FillProperties pixel gate =="
software_gl python3 scripts/check_poc_fill_properties.py "$POC"

echo "== registered PoC regressions (including software GL) =="
# Serial under X: each GL test starts its own `xvfb-run -a`, and concurrent
# instances race for the same display number. OSMesa has no display.
gl_jobs=1
if [[ ${X3D_POC_OSMESA:-} == 1 ]]; then gl_jobs="$(nproc)"; fi
if [[ ${X3D_POC_FULL_PIXELS:-} == 1 ]]; then
  ctest --test-dir build-poc -R '^x3d_poc_' --output-on-failure --no-tests=error -j "$gl_jobs"
else
  ctest --test-dir build-poc -R '^x3d_poc_' -LE gl_pixel_models --output-on-failure --no-tests=error -j "$gl_jobs"
  echo "== poc GL pixel smoke (20 cases per model; full 500-case sweep runs on main/nightly) =="
  software_gl python3 examples/poc_renderer/tests/spec_pixels_gl_test.py \
    "$POC" --models LitFace,LayoutRectangles --seeds 4 --batch 5
  software_gl python3 examples/poc_renderer/tests/spec_pixels_gl_test.py \
    "$POC" --models TexturedFace --tolerance 1.52 --seeds 4 --batch 5
fi

echo "== x3d import -> cpu_raster render (SDK importer feeding a renderer) =="
# The importer's own tests (x3d_import, the `import` CI job) cover the
# mapping; this checks an imported model renders to a non-blank frame.
cmake --build build-cpuraster --target x3d_cli
IMPORT_DIR="$(mktemp -d)"
build-cpuraster/x3d import runtime/import/tests/fixtures/twobox.glb -o "$IMPORT_DIR/twobox.x3d" --verify
"$CPU" "$IMPORT_DIR/twobox.x3d" -o "$IMPORT_DIR/twobox.ppm" -w 160 -H 120
python3 tools/tests/check_scene_nonblank.py "$IMPORT_DIR/twobox.ppm" --label imported-twobox

echo "== run authoring footprint gate =="
bash scripts/authoring-footprint.sh

echo "== examples validated: cpu_raster + x3d2svg + poc_renderer compile and run headless; an imported model renders =="
