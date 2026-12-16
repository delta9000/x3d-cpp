#!/usr/bin/env bash
# Installed C library smoke (ADR-0127). Installs a static-runtime build into a
# throwaway prefix and checks that the prefix holds the C library, x3d/x3d_c.h,
# the x3d_cpp::c_api package, the tools and the licences, and no C++ header,
# C++ library or C++ target. On Linux it also checks that libx3d_c exports
# only x3d_ entry points and needs no other x3d library. A C99 host
# (tests/cmake/installed_c_host) then builds and runs against the prefix with
# find_package(x3d_cpp), first in place and then from a moved prefix.
set -euo pipefail

if [ "$#" -lt 2 ] || [ "$#" -gt 4 ]; then
  echo "usage: $0 <build-dir> <work-dir> [generator] [c-compiler-launcher]" >&2
  exit 2
fi

build_dir="$1"
work_dir="$2"
generator="${3:-Ninja}"
configure_args=(-G "$generator")
if [ -n "${4:-}" ]; then
  configure_args+=("-DCMAKE_C_COMPILER_LAUNCHER=$4")
fi
if [ -z "$build_dir" ] || [ -z "$work_dir" ]; then
  echo "build-dir and work-dir must both be non-empty" >&2
  exit 2
fi

fail() { echo "install check: $*" >&2; exit 1; }
cache_value() { sed -n "s/^$1:[A-Z]*=//p" "$build_dir/CMakeCache.txt"; }

[ "$(cache_value X3D_CPP_SHARED_NODES)" = OFF ] ||
  fail "$build_dir links the runtime as shared libraries; configure with -DX3D_CPP_SHARED_NODES=OFF (cmake --preset install)"
[ "$(cache_value X3D_CPP_BUILD_C_API)" = ON ] ||
  fail "$build_dir does not build the C library; configure with -DX3D_CPP_BUILD_C_API=ON"

repo_root="$(cd "$(dirname "$0")/.." && pwd)"
host_src="$repo_root/tests/cmake/installed_c_host"
rm -rf "$work_dir"
mkdir -p "$work_dir/original" "$work_dir/relocated"
work_dir="$(cd "$work_dir" && pwd)"
prefix="$work_dir/original/prefix"
moved="$work_dir/relocated/prefix"

cmake --install "$build_dir" --prefix "$prefix"

# The include tree is the C header and nothing else.
headers="$(cd "$prefix/include" && find . -type f | sort)"
[ "$headers" = "./x3d/x3d_c.h" ] || fail "installed include tree is not exactly x3d/x3d_c.h:
$headers"

# The library directory holds the C library and its CMake package only.
libdir=""
for d in lib lib64; do
  if [ -d "$prefix/$d" ]; then libdir="$d"; break; fi
done
[ -n "$libdir" ] || fail "no lib directory under $prefix"
others="$(cd "$prefix/$libdir" && find . \( -type f -o -type l \) \
  ! -name 'libx3d_c.so*' ! -name 'libx3d_c.*dylib' ! -name 'x3d_c.lib' \
  ! -path './cmake/x3d_cpp/x3d_cppConfig.cmake' ! -path './cmake/x3d_cpp/x3d_cppTargets*.cmake' | sort)"
[ -z "$others" ] || fail "unexpected files under $libdir:
$others"

for f in LICENSE NOTICE; do
  [ -f "$prefix/share/licenses/x3d_cpp/$f" ] || fail "missing share/licenses/x3d_cpp/$f"
done
if [ "$(cache_value X3D_CPP_BUILD_EXT)" = ON ]; then
  [ -f "$prefix/share/x3d_cpp/ext/cave-fallbacks.x3d" ] || fail "missing share/x3d_cpp/ext/cave-fallbacks.x3d"
fi

# Linux: the library is self-contained and exports the C entry points alone.
so="$(ls "$prefix/$libdir"/libx3d_c.so 2>/dev/null || true)"
if [ -n "$so" ] && command -v readelf >/dev/null; then
  needed="$(readelf -d "$so" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p')"
  if printf '%s\n' "$needed" | grep -q x3d; then
    fail "libx3d_c needs other x3d libraries:
$needed"
  fi
  # Defined dynamic symbols that are functions or objects, minus the version node.
  exported="$(readelf --dyn-syms -W "$so" |
    awk '$5 != "LOCAL" && $7 != "UND" && ($4 == "FUNC" || $4 == "OBJECT" || $4 == "IFUNC") {sub(/@.*/, "", $8); print $8}' | sort -u)"
  [ -n "$exported" ] || fail "libx3d_c exports nothing"
  stray="$(printf '%s\n' "$exported" | grep -v '^x3d_' || true)"
  [ -z "$stray" ] || fail "libx3d_c exports symbols outside the C ABI:
$(printf '%s\n' "$stray" | head -n 20)"
fi

# No absolute source- or build-tree path may be baked into the CMake package.
build_abs="$(cd "$build_dir" && pwd)"
leaks="$(grep -RIl -e "$repo_root" -e "$build_abs" "$prefix/$libdir/cmake" || true)"
[ -z "$leaks" ] || fail "installed CMake files embed absolute source/build paths:
$leaks"

run_host() {
  local from="$1" host_build="$2"
  cmake -S "$host_src" -B "$host_build" "${configure_args[@]}" -DCMAKE_PREFIX_PATH="$from" >/dev/null
  cmake --build "$host_build" >/dev/null
  "$host_build/c_api_host"
}

run_host "$prefix" "$work_dir/original/host-build"

# Move the prefix and build again from a fresh directory with the original
# hidden: no configure, link or run step may reach the old location.
mv "$prefix" "$moved"
trap 'mv "$moved" "$prefix"' EXIT
"$moved/bin/x3d" --help >/dev/null
run_host "$moved" "$work_dir/relocated/host-build"
mv "$moved" "$prefix"
trap - EXIT
echo "install check: C99 host built and ran against the installed prefix, in place and moved"
