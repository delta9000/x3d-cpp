#!/usr/bin/env bash
# Installed-package embed smoke. Installs the given build into a throwaway prefix,
# asserts the installed include tree is clean (façade present, no private
# artifacts), then configures/builds/runs examples/embed_minimal against it via
# find_package(x3d_cpp) — proving the actual downstream embedder path.
set -euo pipefail

if [ "$#" -lt 2 ] || [ "$#" -gt 4 ]; then
  echo "usage: $0 <build-dir> <work-dir> [generator] [cxx-compiler-launcher]" >&2
  exit 2
fi

build_dir="$1"
work_dir="$2"
# Default to Ninja (every CMake preset uses it); the caller forwards the parent
# build's CMAKE_GENERATOR so the downstream configure can't pick a different one.
generator="${3:-Ninja}"
configure_args=(-G "$generator")
if [ -n "${4:-}" ]; then
  configure_args+=("-DCMAKE_CXX_COMPILER_LAUNCHER=$4")
fi

if [ -z "$build_dir" ] || [ -z "$work_dir" ]; then
  echo "build-dir and work-dir must both be non-empty" >&2
  exit 2
fi

# Matching relative paths let ccache reuse objects after checking the moved
# headers, while CMake still configures and links against each prefix separately.
prefix="$work_dir/original/prefix"
product_src="$work_dir/product-src"
product_build="$work_dir/original/product-build"
example_src="$(cd "$(dirname "$0")/.." && pwd)/examples/embed_minimal"

rm -rf "$prefix" "$product_src" "$product_build"
mkdir -p "$work_dir/original" "$work_dir/relocated"
cache_base="$(cd "$work_dir" && pwd)"
if [ ! -d "$example_src" ]; then
  echo "missing embed example: $example_src" >&2
  exit 1
fi
cp -R "$example_src" "$product_src"

cmake --install "$build_dir" --prefix "$prefix"

# Positively assert the install produced the façade umbrella header, so a
# regression that drops the header tree fails HERE instead of slipping past the
# leak scan vacuously (find over a missing dir prints nothing).
if [ ! -f "$prefix/include/x3d_cpp/x3d/sdk.hpp" ]; then
  echo "install did not produce include/x3d_cpp/x3d/sdk.hpp under $prefix" >&2
  exit 1
fi

# Leak gate — kept identical to _x3d_install_excludes in cmake/x3d/install.cmake:
# no test/support/fixture/vendor artifact may reach the public include tree.
leaked="$(find "$prefix/include/x3d_cpp" \( \
    -type d \( -name tests -o -name fixtures -o -name test_support -o -name vendor \) \
    -o -type f \( -name '*TestSupport.*' -o -name '*test_support*' \) \
  \) -print)"
if [ -n "$leaked" ]; then
  echo "installed include tree contains test/support/fixture/vendor artifacts:" >&2
  echo "$leaked" >&2
  exit 1
fi

# IO-free gate — kept in sync with _x3d_runtime_backend_excludes in cmake/x3d/install.cmake:
# the SDK ships seam interfaces + core, never a concrete/reference backend.
backends="$(find "$prefix/include/x3d_cpp" \( \
    -type d \( -name miniaudio -o -name dsp -o -name io -o -name jolt \
                -o -name gltf -o -name assimp -o -name usd -o -name shaders -o -name bvh \) \
    -o -type f \( -name 'RecordingBackend.hpp' -o -name 'quickjs.h' \
                -o -name 'EcmaScriptMarshal.hpp' -o -name 'duktape.h' -o -name 'duk_config.h' \) \
  \) -print)"
# The Jolt backend ships only with x3d_cpp::physics_jolt (cmake/x3d/backends.cmake).
physics_enabled=OFF
if grep -q '^X3D_CPP_BUILD_PHYSICS:BOOL=ON$' "$build_dir/CMakeCache.txt"; then
  physics_enabled=ON
  backends="$(printf '%s\n' "$backends" | grep -vxF "$prefix/include/x3d_cpp/physics/jolt" || true)"
  [ "$(ls "$prefix/include/x3d_cpp/physics/jolt")" = JoltBackend.hpp ] || {
    echo "unexpected files under include/x3d_cpp/physics/jolt" >&2; exit 1; }
  test -f "$prefix/include/x3d_cpp/x3d/physics.hpp"
else
  test ! -e "$prefix/include/x3d_cpp/x3d/physics.hpp"
fi
if [ -n "$backends" ]; then
  echo "installed include tree contains reference/IO backends (SDK must be IO-free):" >&2
  echo "$backends" >&2
  exit 1
fi

# Each Script engine ships its header only with its installed target.
script_enabled=OFF
if grep -q '^X3D_CPP_BUILD_QUICKJS:BOOL=ON$' "$build_dir/CMakeCache.txt"; then
  script_enabled=ON
  test -f "$prefix/include/x3d_cpp/script/QuickJsBackend.hpp"
else
  test ! -e "$prefix/include/x3d_cpp/script/QuickJsBackend.hpp"
fi
if grep -q '^X3D_CPP_BUILD_DUKTAPE:BOOL=ON$' "$build_dir/CMakeCache.txt"; then
  test -f "$prefix/include/x3d_cpp/script/EcmaScriptBackend.hpp"
else
  test ! -e "$prefix/include/x3d_cpp/script/EcmaScriptBackend.hpp"
fi

ext_enabled=OFF
if grep -q '^X3D_CPP_BUILD_EXT:BOOL=ON$' "$build_dir/CMakeCache.txt"; then
  ext_enabled=ON
  test -f "$prefix/include/x3d_cpp/ext/CaveInputSystem.hpp"
  test -f "$prefix/include/x3d_cpp/x3d/ext.hpp"
  test -f "$prefix/share/x3d_cpp/ext/cave-fallbacks.x3d"
else
  test ! -e "$prefix/include/x3d_cpp/ext"
  test ! -e "$prefix/include/x3d_cpp/x3d/ext.hpp"
fi

# Contract: assert every documented imported target exists against the REAL
# install prefix. embed_minimal links only two of the seven directly, so a broken
# EXPORT_NAME elsewhere would otherwise pass -- the in-tree ALIAS resolves while
# the installed name silently differs.
targets_src="$(cd "$(dirname "$0")/.." && pwd)/tests/cmake/installed_targets"
c_api_enabled=OFF
if grep -q '^X3D_CPP_BUILD_C_API:BOOL=ON$' "$build_dir/CMakeCache.txt"; then
  c_api_enabled=ON
fi

cmake -S "$product_src" -B "$product_build" "${configure_args[@]}" \
  -DCMAKE_PREFIX_PATH="$prefix" -DX3D_EMBED_EXT="$ext_enabled" -DX3D_EMBED_SCRIPT="$script_enabled"
CCACHE_BASEDIR="$cache_base" cmake --build "$product_build"
# The two halves of the README quickstart, chained: the authoring hello world
# writes hello.x3d into the scratch work dir, the consumer parses it back and
# must extract real mesh data (author -> serialize -> parse -> extract).
(cd "$work_dir" && "$product_build/x3d_embed_authoring")
[ -s "$work_dir/hello.x3d" ] || { echo "authoring example wrote no hello.x3d" >&2; exit 1; }
(cd "$work_dir" && "$product_build/x3d_embed_minimal")
"$product_build/x3d_embed_native_host"
if [ "$ext_enabled" = ON ]; then "$product_build/x3d_embed_ext" "$prefix/share/x3d_cpp/ext"; fi
if [ "$script_enabled" = ON ]; then "$product_build/x3d_embed_script"; fi

# Static half: no absolute source- or build-tree path may be baked into any
# installed CMake file (prefix-relative _IMPORT_PREFIX only). A hit here is a
# relocatability bug even when the dynamic half below happens to pass.
repo_root="$(cd "$(dirname "$0")/.." && pwd)"
build_dir_abs="$(cd "$build_dir" && pwd)"
leaks="$(grep -RIl -e "$repo_root" -e "$build_dir_abs" "$prefix"/lib*/cmake 2>/dev/null || true)"
if [ -n "$leaks" ]; then
  echo "installed CMake files embed absolute source/build paths (not relocatable):" >&2
  echo "$leaks" >&2
  exit 1
fi

# Dynamic half: move the installed prefix and rebuild the consumers against
# it from a fresh build dir. This proves that no
# configure, link, or runtime step still reaches into the original install
# location (e.g. via a baked absolute RPATH or cached import path).
moved="$work_dir/relocated/prefix"
moved_build="$work_dir/relocated/product-build"
rm -rf "$moved" "$moved_build"
mv "$prefix" "$moved"
trap 'mv "$moved" "$prefix"' EXIT
echo "Checking relocated installed targets ..."
# The installed tool finds its libraries relative to itself.
"$moved/bin/x3d" --help >/dev/null
cmake -S "$targets_src" -B "$work_dir/installed-targets" "${configure_args[@]}" \
  -Ux3d_cpp_DIR -DCMAKE_PREFIX_PATH="$moved" \
  -DEXPECT_C_API="$c_api_enabled" -DEXPECT_PHYSICS="$physics_enabled" >/dev/null
if [ "$physics_enabled" = ON ]; then
  cmake --build "$work_dir/installed-targets" --target physics_host
  "$work_dir/installed-targets/physics_host"
fi
if [ "$c_api_enabled" = ON ]; then
  cmake --build "$work_dir/installed-targets"
  "$work_dir/installed-targets/c_api_host"
  "$work_dir/installed-targets/c_api_static_host"
fi
cmake -S "$product_src" -B "$moved_build" "${configure_args[@]}" \
  -DCMAKE_PREFIX_PATH="$moved" -DX3D_EMBED_EXT="$ext_enabled" -DX3D_EMBED_SCRIPT="$script_enabled" >/dev/null
CCACHE_BASEDIR="$cache_base" cmake --build "$moved_build" >/dev/null
(cd "$work_dir" && "$moved_build/x3d_embed_authoring")
(cd "$work_dir" && "$moved_build/x3d_embed_minimal")
"$moved_build/x3d_embed_native_host"
if [ "$ext_enabled" = ON ]; then "$moved_build/x3d_embed_ext" "$moved/share/x3d_cpp/ext"; fi
if [ "$script_enabled" = ON ]; then "$moved_build/x3d_embed_script"; fi
mv "$moved" "$prefix"
trap - EXIT
echo "relocatable: embed consumers configured, built, and ran against a moved prefix with the original hidden"
