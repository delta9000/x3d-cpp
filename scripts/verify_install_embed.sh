#!/usr/bin/env bash
# Installed C library smoke (ADR-0127). Installs a static-runtime build into a
# throwaway prefix and checks that the prefix holds the C library, x3d/x3d_c.h,
# the x3d_cpp::c_api package, x3d_c.pc, the CX3D module, the tools and the
# licences, and no C++ header, C++ library or C++ target. On Linux and macOS it also checks that libx3d_c exports
# only x3d_ entry points and needs no other x3d library. A C99 host
# (tests/cmake/installed_c_host) then builds and runs against the prefix with
# find_package(x3d_cpp), first in place and then from a moved prefix. So does a
# program compiled with the flags pkg-config prints and, where clang is
# found, one that imports the CX3D module. The
# library must report the features the build turned on, and in the moved prefix
# the X3DRC, Java Script host and browser viewer pieces that the build has run
# from the installed files alone (these need python3). verify_install_hosts.sh
# then runs hosts in other languages against the moved prefix.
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
on() { [ "$(cache_value "$1")" = ON ]; }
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

command -v pkg-config >/dev/null || fail "pkg-config is needed to check x3d_c.pc"

cmake --install "$build_dir" --prefix "$prefix"

# The include tree is the C header, the CX3D module and nothing else.
headers="$(cd "$prefix/include" && find . -type f | LC_ALL=C sort)"
[ "$headers" = "./CX3D/CX3D.h
./CX3D/module.modulemap
./x3d/x3d_c.h" ] || fail "installed include tree is not exactly x3d/x3d_c.h and the CX3D module:
$headers"

# The library directory holds the C library, its CMake package and x3d_c.pc only.
libdir=""
for d in lib lib64; do
  if [ -d "$prefix/$d" ]; then libdir="$d"; break; fi
done
[ -n "$libdir" ] || fail "no lib directory under $prefix"
others="$(cd "$prefix/$libdir" && find . \( -type f -o -type l \) \
  ! -name 'libx3d_c.so*' ! -name 'libx3d_c.*dylib' ! -name 'x3d_c.lib' \
  ! -path './pkgconfig/x3d_c.pc' \
  ! -path './cmake/x3d_cpp/x3d_cppConfig.cmake' ! -path './cmake/x3d_cpp/x3d_cppConfigVersion.cmake' ! -path './cmake/x3d_cpp/x3d_cppTargets*.cmake' | sort)"
[ -z "$others" ] || fail "unexpected files under $libdir:
$others"

for f in LICENSE NOTICE; do
  [ -f "$prefix/share/licenses/x3d_cpp/$f" ] || fail "missing share/licenses/x3d_cpp/$f"
done
if on X3D_CPP_BUILD_EXT; then
  [ -f "$prefix/share/x3d_cpp/ext/cave-fallbacks.x3d" ] || fail "missing share/x3d_cpp/ext/cave-fallbacks.x3d"
fi

check_exports() {
  local stray
  [ -n "$1" ] || fail "libx3d_c exports nothing"
  stray="$(printf '%s\n' "$1" | grep -v '^x3d_' || true)"
  [ -z "$stray" ] || fail "libx3d_c exports symbols outside the C ABI:
$(printf '%s\n' "$stray" | head -n 20)"
}

# The library is self-contained and exports the C entry points alone.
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
  check_exports "$exported"
fi

# macOS: the same, and hosts find the library through their rpath.
dylib="$prefix/$libdir/libx3d_c.dylib"
if [ -f "$dylib" ]; then
  id="$(otool -D "$dylib" | tail -n 1)"
  case "$id" in
    @rpath/libx3d_c.*.dylib) ;;
    *) fail "libx3d_c has the install name $id, not @rpath/libx3d_c.<major>.dylib" ;;
  esac
  for f in "$dylib" "$prefix"/bin/*; do
    # Only system libraries, besides the library's own name.
    needed="$(otool -L "$f" | sed -n 's/^[[:space:]]\{1,\}\(.*\) (compat.*/\1/p' | grep -vxF "$id" |
      grep -v -e '^/usr/lib/' -e '^/System/Library/' || true)"
    [ -z "$needed" ] || fail "$f needs libraries outside the system:
$needed"
    ! otool -l "$f" | grep -q LC_RPATH || fail "$f keeps a build-tree rpath"
  done
  check_exports "$(nm -gU "$dylib" | awk '{sub(/^_/, "", $NF); print $NF}' | sort -u)"
fi

# No absolute source- or build-tree path may be baked into the CMake package,
# and x3d_c.pc names no absolute path at all.
build_abs="$(cd "$build_dir" && pwd)"
leaks="$(grep -RIl -e "$repo_root" -e "$build_abs" "$prefix/$libdir/cmake" || true)"
[ -z "$leaks" ] || fail "installed CMake files embed absolute source/build paths:
$leaks"

[ -f "$prefix/$libdir/pkgconfig/x3d_c.pc" ] || fail "missing $libdir/pkgconfig/x3d_c.pc"
! grep -E '^[a-z]+=/' "$prefix/$libdir/pkgconfig/x3d_c.pc" || fail "x3d_c.pc has absolute paths"

# The same program without CMake: built with what x3d_c.pc says, then through
# the module map, which also links the library. All report the CMake host's features.
check_without_cmake() {
  local from="$1" out="$2" features="$3" cflags libs rpath
  mkdir -p "$out"
  pkg() { env -u PKG_CONFIG_SYSROOT_DIR PKG_CONFIG_LIBDIR="$from/$libdir/pkgconfig" pkg-config "$@" x3d_c; }
  [ "$(pkg --modversion)" = "$(cache_value CMAKE_PROJECT_VERSION)" ] || fail "x3d_c.pc has version $(pkg --modversion)"
  read -ra cflags <<<"$(pkg --cflags)"
  read -ra libs <<<"$(pkg --libs)"
  rpath="-Wl,-rpath,$(pkg --variable=libdir)"
  "${CC:-cc}" -std=c99 "${cflags[@]}" "$host_src/features.c" "${libs[@]}" "$rpath" -o "$out/pkg_config_host"
  [ "$("$out/pkg_config_host")" = "$features" ] || fail "the pkg-config host differs from the CMake host"
  if command -v clang >/dev/null; then
    sed 's|^#include <x3d/x3d_c.h>|#pragma clang module import CX3D|' "$host_src/features.c" >"$out/module.c"
    grep -q 'module import CX3D' "$out/module.c" || fail "features.c no longer includes <x3d/x3d_c.h>"
    clang -std=c99 -fmodules -fmodules-cache-path="$out/modules" "${cflags[@]}" -c "$out/module.c" -o "$out/module.o"
    # Apple's linker takes the library from the module map; GNU ld needs it named.
    if [ "$(uname)" = Darwin ]; then libs=("-L$from/$libdir"); fi
    clang "$out/module.o" "${libs[@]}" "$rpath" -o "$out/module_host"
    [ "$("$out/module_host")" = "$features" ] || fail "the module host differs from the CMake host"
  fi
}

run_host() {
  local from="$1" host_build="$2"
  cmake -S "$host_src" -B "$host_build" "${configure_args[@]}" -DCMAKE_PREFIX_PATH="$from" >/dev/null
  cmake --build "$host_build" >/dev/null
  "$host_build/c_api_host"
  local features option name
  features="$("$host_build/c_api_features")" || fail "c_api_features failed"
  for option in QUICKJS:script_engine X3DRC:script_host X3DRC:x3drc EXT:extensions PHYSICS:physics; do
    name="${option#*:}"
    if on "X3D_CPP_BUILD_${option%:*}"; then
      grep -qx "$name" <<<"$features" || fail "libx3d_c does not report $name"
    else
      ! grep -qx "$name" <<<"$features" || fail "libx3d_c reports $name, which the build left out"
    fi
  done
  check_without_cmake "$from" "$host_build/without-cmake" "$features"
}

# Serve a session of the installed library over X3DRC, then the installed
# x3drc-serve with its console.
check_x3drc() {
  local lib="$moved/$libdir/libx3d_c.so"
  [ -f "$lib" ] || lib="$moved/$libdir/libx3d_c.dylib"
  python3 "$repo_root/adapters/c_api/python/tests/test_x3drc.py" "$lib"
  python3 - "$moved" "$repo_root/adapters/x3drc/tests/java_hosts/world.x3d" <<'PY'
import re, subprocess, sys, urllib.request
prefix, scene = sys.argv[1:]
page = prefix + "/share/x3d_cpp/x3drc-console.html"
serve = subprocess.Popen([prefix + "/bin/x3drc-serve", scene, "--listen", "127.0.0.1:0", "--console", page],
                         stderr=subprocess.PIPE, text=True)
try:
    url = next(m[1] for line in serve.stderr if (m := re.search(r"console at (\S+)", line)))
    assert urllib.request.urlopen(url, timeout=10).read() == open(page, "rb").read()
finally:
    serve.kill()
PY
}

# Compile the test Script against the installed jar and run it with both tools.
check_java() {
  local jar="$moved/share/x3d_cpp/x3drc-script-host.jar" classes="$work_dir/java-classes"
  javac --release 17 -cp "$jar" -d "$classes" "$repo_root/adapters/x3drc/tests/java/scene/Bump.java" \
    "$repo_root/examples/java_script/BoxTower.java"
  X3D_CLI="$moved/bin/x3d" X3DRC_SERVE="$moved/bin/x3drc-serve" X3DRC_SCENE_CLASSES="$classes" \
    PYTHONPATH="$repo_root/adapters/x3drc/python" \
    python3 -m unittest discover -s "$repo_root/adapters/x3drc/tests/java_hosts"
}

# The installed tool serves the installed viewer, not the checkout's.
check_viewer() {
  python3 - "$moved" "$repo_root/adapters/x3drc/tests/java_hosts/world.x3d" <<'PY'
import os, re, subprocess, sys, urllib.request
prefix, scene = sys.argv[1:]
env = {k: v for k, v in os.environ.items() if k != "X3D_VIEW_SITE"}
view = subprocess.Popen([prefix + "/bin/x3d", "view", scene, "--port", "0"],
                        stdout=subprocess.PIPE, text=True, env=env)
try:
    url, site = next(m.groups() for line in view.stdout
                     if (m := re.search(r"(http://\S+)\s.*site ([^;]+);", line)))
    assert os.path.samefile(site, prefix + "/share/x3d_cpp/web"), site
    assert b"x3d-view.js" in urllib.request.urlopen(url, timeout=10).read()
finally:
    view.kill()
PY
}

run_host "$prefix" "$work_dir/original/host-build"

# A versioned find_package succeeds for this release's minor and no other.
[ -f "$prefix/$libdir/cmake/x3d_cpp/x3d_cppConfigVersion.cmake" ] ||
  fail "missing x3d_cppConfigVersion.cmake"
version="$(cache_value CMAKE_PROJECT_VERSION)"
minor="${version%.*}"
find_version() {
  rm -rf "$work_dir/version"
  mkdir -p "$work_dir/version/src"
  printf 'cmake_minimum_required(VERSION 3.21)\nproject(v C)\nfind_package(x3d_cpp %s CONFIG REQUIRED)\n' "$1" \
    >"$work_dir/version/src/CMakeLists.txt"
  cmake -S "$work_dir/version/src" -B "$work_dir/version/build" "${configure_args[@]}" \
    -DCMAKE_PREFIX_PATH="$prefix" >/dev/null 2>&1
}
find_version "$minor" || fail "find_package(x3d_cpp $minor) rejects the installed $version"
! find_version "${minor%.*}.$((${minor#*.} + 1))" ||
  fail "find_package(x3d_cpp) accepts a newer minor than the installed $version"

# Move the prefix and build again from a fresh directory with the original
# hidden: no configure, link or run step may reach the old location.
# The build tree's Script host jar is hidden too: the tools fall back to it.
build_jar="$build_dir/x3drc-script-host.jar"
restore() {
  mv "$moved" "$prefix"
  if [ -f "$build_jar.hidden" ]; then mv "$build_jar.hidden" "$build_jar"; fi
}
mv "$prefix" "$moved"
trap restore EXIT
if [ -f "$build_jar" ]; then mv "$build_jar" "$build_jar.hidden"; fi
"$moved/bin/x3d" --help >/dev/null
"$moved/bin/x3d" render "$repo_root/examples/cpu_raster/assets/raster_smoke.x3d" \
  -o "$work_dir/picture.png" --size 64x48 || fail "x3d render"
run_host "$moved" "$work_dir/relocated/host-build"
ran="C99 host with CMake and pkg-config"
if command -v clang >/dev/null; then ran="$ran, Clang module"; fi
if on X3D_CPP_BUILD_X3DRC; then
  check_x3drc
  ran="$ran, X3DRC"
  if [ -f "$build_jar.hidden" ]; then
    [ -f "$moved/share/x3d_cpp/x3drc-script-host.jar" ] || fail "missing share/x3d_cpp/x3drc-script-host.jar"
    check_java
    ran="$ran, Java Scripts"
  fi
fi
if [ -d "$moved/share/x3d_cpp/web" ]; then
  check_viewer
  ran="$ran, browser viewer"
fi
# Hosts in other languages. X3D_INSTALL_HOSTS names the ones that must run;
# without it those whose tools are missing are skipped.
read -ra hosts <<<"${X3D_INSTALL_HOSTS:-}"
bash "$repo_root/scripts/verify_install_hosts.sh" "$moved" "$work_dir/relocated/hosts" ${hosts[@]+"${hosts[@]}"}
restore
trap - EXIT
echo "install check: passed in place and from a moved prefix ($ran)"
