#!/usr/bin/env bash
# Opens a world from each package of package.sh. On macOS and Windows
# test_desktop.py does that. Here they are unpacked into a scratch directory,
# nothing into the system, and draw on a virtual display with lavapipe.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
case $(uname) in
  Darwin) exec python3 "$here/test_desktop.py" ;;
  MINGW* | MSYS*) exec python "$here/test_desktop.py" ;;
esac
out=$(cd "$here/../../../build-browser/package" && pwd)
deb=$(ls "$out"/*.deb) archive=$(ls "$out"/*.tar.gz)
work=$(mktemp -d)
trap 'kill $(jobs -p) 2>/dev/null || true; rm -rf "$work"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }

dpkg-deb -x "$deb" "$work/deb"
# The archive's directory moves, to a path with a space.
mkdir "$work/first" "$work/moved here"
tar -C "$work/first" -xzf "$archive"
mv "$work/first"/* "$work/moved here/x3d"

for tree in "$work/moved here/x3d" "$work/deb/usr"; do
  [[ -f $tree/share/x3d-browser/worlds/tour.json ]] || fail "$tree has no example worlds"
done

if command -v desktop-file-validate > /dev/null; then
  desktop-file-validate "$work/deb/usr/share/applications/x3d-browser.desktop"
fi
if command -v lintian > /dev/null; then
  # The package is not for Debian's archive, so there is no bug to close.
  lintian --allow-root --fail-on error,warning --suppress-tags initial-upload-closes-no-bugs "$deb"
fi

# Worlds get types that name this program. JSON, glTF and point clouds do not.
export HOME=$work/home XDG_DATA_HOME=$work/home/share XDG_RUNTIME_DIR=$work/run
mkdir -p "$HOME" "$XDG_DATA_HOME"
mkdir -m 700 "$XDG_RUNTIME_DIR"
cp -r "$work/deb/usr/share/mime" "$XDG_DATA_HOME/"
update-mime-database "$XDG_DATA_HOME/mime"
handles=$(sed -n 's/^MimeType=/;/p' "$here/x3d-browser.desktop")
opens() {
  echo '{}' > "$work/file.$1"
  local type
  type=$(gio info -a standard::content-type "$work/file.$1" | sed -n 's/.*content-type: //p')
  [[ -n $type ]] || fail "no type for .$1"
  [[ $handles == *";$type;"* ]]
}
for extension in x3d x3dz x3d.gz x3dv x3dvz x3dv.gz x3dj x3dj.gz wrl wrz wrl.gz; do
  opens "$extension" || fail ".$extension does not open"
done
for extension in json ply glb gltf spz gz xml; do
  ! opens "$extension" || fail ".$extension would open here"
done

if [[ -z ${VK_DRIVER_FILES:-} ]]; then
  VK_DRIVER_FILES=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json)
fi
export VK_DRIVER_FILES ALSA_CONFIG_PATH=$here/../tests/silent-alsa.conf
unset LD_LIBRARY_PATH WAYLAND_DISPLAY WAYLAND_SOCKET
Xvfb -displayfd 3 -screen 0 1280x800x24 -nolisten tcp 3> "$work/display" 2> "$work/xvfb.log" &
for _ in {1..100}; do [[ -s $work/display ]] && break; sleep 0.1; done
DISPLAY=:$(< "$work/display")
export DISPLAY

# Opens the test room, whose box is pure red, and looks for it on the screen.
shows_world() {
  local prefix=$1 world=$2 pid red=0
  (cd / && exec "$prefix/bin/x3d-browser" "$world") 2> "$work/log" &
  pid=$!
  for _ in {1..60}; do
    sleep 1
    kill -0 "$pid" 2>/dev/null || { cat "$work/log" >&2; fail "$prefix: the browser stopped"; }
    xdotool search --name '^Test room - X3D browser$' > /dev/null || continue
    import -window root "$work/screen.png"
    red=$(convert "$work/screen.png" -fill black +opaque '#ff0000' -fill white -opaque '#ff0000' \
      -format '%[fx:round(mean*w*h)]' info:)
    ((red > 5000)) && break
  done
  ((red > 5000)) || { cat "$work/log" >&2; fail "$prefix: no world on the screen"; }
  grep -qF "$prefix/lib/x3d-browser/libx3d_c.so." "/proc/$pid/maps" ||
    fail "$prefix: another libx3d_c was loaded"
  sleep 3
  kill "$pid" 2>/dev/null || { cat "$work/log" >&2; fail "$prefix: the browser stopped"; }
  wait "$pid" || true
  echo "$(basename "$prefix"): the world is on the screen"
}
world=$(realpath "$here/../tests/worlds/room.x3d")
shows_world "$work/moved here/x3d" "$world"
shows_world "$work/deb/usr" "file://$world"
