#!/usr/bin/env bash
# Builds the browser and packages it in build-browser/package/. macOS and
# Windows have scripts of their own. The rest here makes a .deb and a .tar.gz. With X3D_C_LIB_DIR and CARGO_TARGET_DIR set, it takes
# the release build they name, made with the X3D_BROWSER_RUN_PATH below.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
# Which build it is, for the About window and --version.
commit=$(git -C "$root" rev-parse --short=9 HEAD)
built=$(TZ=UTC0 git -C "$root" log -1 --date=format-local:%Y-%m-%d --format=%cd)
export X3D_BROWSER_BUILD="$built, commit $commit"
case $(uname) in
  Darwin) exec bash "$here/macos.sh" ;;
  MINGW* | MSYS*) exec bash "$here/windows.sh" ;;
esac
# shellcheck disable=SC2016 # $ORIGIN is for the loader.
export X3D_BROWSER_RUN_PATH='$ORIGIN/../lib/x3d-browser'
if [[ -z ${X3D_C_LIB_DIR:-} ]]; then
  bash "$here/../build.sh"
  export X3D_C_LIB_DIR=$root/build-browser/adapters/c_api CARGO_TARGET_DIR=$root/build-browser/cargo
fi
bin=$CARGO_TARGET_DIR/release/x3d-browser
lib=$X3D_C_LIB_DIR
out=$root/build-browser/package

[[ $(uname -m) == x86_64 ]] || { echo "packages are for x86_64 only" >&2; exit 1; }
readelf -d "$bin" | grep -qF "runpath: [$X3D_BROWSER_RUN_PATH]" ||
  { echo "$bin was not built for a package" >&2; exit 1; }
so=$(readelf -d "$bin" | grep -o 'libx3d_c\.so\.[0-9]*')
if readelf -d "$lib/$so" | grep -q 'libx3d_cpp'; then
  echo "$lib/$so needs other libraries of the build: configure with X3D_CPP_SHARED_NODES=OFF" >&2
  exit 1
fi
version=$(sed -n 's/^version = "\(.*\)"/\1/p' "$here/../Cargo.toml" | head -1)
# Later builds of one version replace earlier ones: apt keeps a package of the same version.
debian=$version+git$(TZ=UTC0 git -C "$root" log -1 --date=format-local:%Y%m%d%H%M --format=%cd).$commit
SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$(git -C "$root" log -1 --format=%ct)}
export SOURCE_DATE_EPOCH

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
umask 022
name=x3d-browser-$version-linux-x86_64
tree=$work/$name
doc=$tree/share/doc/x3d-browser
install -Ds --strip-program=strip -m 755 "$bin" "$tree/bin/x3d-browser"
install -Ds --strip-program=strip -m 644 "$lib/$so" "$tree/lib/x3d-browser/$so"
install -Dm 644 -t "$tree/share/applications" "$here/x3d-browser.desktop"
install -Dm 644 -t "$tree/share/icons/hicolor/scalable/apps" "$here/x3d-browser.svg"
install -Dm 644 -t "$tree/share/mime/packages" "$here/x3d-browser.xml"
install -Dm 644 -t "$tree/share/man/man1" "$here/x3d-browser.1"
gzip -9n "$tree/share/man/man1/x3d-browser.1"
bash "$here/../worlds/stage.sh" "$tree/share/x3d-browser/worlds"
install -Dm 644 -t "$doc" "$root/LICENSE" "$root/NOTICE"
python3 "$here/licences.py" x86_64-unknown-linux-gnu > "$doc/third-party.txt"
install -m 644 "$(rustc --print sysroot)/share/doc/rust/COPYRIGHT-library.html" "$doc/rust-library.html"

rm -rf "$out"
mkdir -p "$out"
tar -C "$work" --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$SOURCE_DATE_EPOCH" \
  -c "$name" | gzip -9n > "$out/$name.tar.gz"

deb=$work/deb
mkdir -p "$deb/DEBIAN" "$work/debian"
mv "$tree" "$deb/usr"
doc=$deb/usr/share/doc/x3d-browser
mv "$doc/LICENSE" "$doc/copyright"
printf 'x3d-browser (%s) unstable; urgency=medium\n\n  * Built from x3d-cpp %s.\n\n -- %s  %s\n' \
  "$debian" "$commit" "delta9000 <delta9000@users.noreply.github.com>" \
  "$(date -Rud "@$SOURCE_DATE_EPOCH")" | gzip -9n > "$doc/changelog.gz"

# What the program links, with versions.
echo "Source: x3d-browser" > "$work/debian/control"
echo "libx3d_c ${so##*.}" > "$work/debian/shlibs.local"
linked=$(cd "$work" && dpkg-shlibdeps -O "-l$deb/usr/lib/x3d-browser" \
  "$deb/usr/bin/x3d-browser" "$deb/usr/lib/x3d-browser/$so")
# What it opens by name: winit the X11, xkbcommon and Wayland client libraries,
# wgpu the Vulkan loader. It runs without the recommended ones: a driver may come
# from elsewhere, rfd's file dialog is zenity or, over D-Bus, the desktop's
# portal, the fonts of Text come from fontconfig, and web pages open with xdg-open.
cat > "$deb/DEBIAN/control" <<EOF
Package: x3d-browser
Version: $debian
Architecture: amd64
Maintainer: delta9000 <delta9000@users.noreply.github.com>
Installed-Size: $(du -sk --apparent-size "$deb/usr" | cut -f1)
Depends: ${linked#shlibs:Depends=}, libvulkan1, libwayland-client0, libx11-6, libx11-xcb1, libxcb1, libxcursor1, libxi6, libxkbcommon0, libxkbcommon-x11-0
Recommends: libdbus-1-3, libfontconfig1, mesa-vulkan-drivers | vulkan-icd, xdg-desktop-portal | zenity, xdg-utils
Section: graphics
Priority: optional
Homepage: https://delta9000.github.io/x3d-cpp/reference/desktop-browser/
Description: browser for X3D and VRML worlds
 Opens X3D, VRML and glTF worlds from files and the web in a window, with
 viewpoints, navigation, links, scripts and sound. It draws with Vulkan.
EOF
(cd "$deb" && find usr -type f -print0 | sort -z | xargs -0 md5sum) > "$deb/DEBIAN/md5sums"
dpkg-deb --root-owner-group -Zxz --build "$deb" "$out/x3d-browser_${version}_amd64.deb"
ls -l "$out"
