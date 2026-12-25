#!/usr/bin/env bash
# The macOS half of package.sh: X3D Browser.app in a disk image.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
export X3D_BROWSER_RUN_PATH=@executable_path/../Frameworks
bash "$here/../build.sh"
bin=$root/build-browser/cargo/release/x3d-browser
out=$root/build-browser/package
arch=$(uname -m)
version=$(sed -n 's/^version = "\(.*\)"/\1/p' "$here/../Cargo.toml" | head -1)

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
app="$work/image/X3D Browser.app/Contents"
mkdir -p "$app/MacOS" "$app/Frameworks" "$app/Resources/licences"
cp "$bin" "$app/MacOS/"
name=$(otool -L "$bin" | sed -n 's|.*@rpath/\(libx3d_c[^ ]*\).*|\1|p')
cp -L "$root/build-browser/adapters/c_api/$name" "$app/Frameworks/"
strip "$app/MacOS/x3d-browser"
strip -x "$app/Frameworks/$name"
# Everything else comes with macOS.
for file in "$app/MacOS/x3d-browser" "$app/Frameworks/$name"; do
  if otool -L "$file" | tail -n +2 | grep -vE '^[[:space:]]+(/usr/lib/|/System/|@rpath/libx3d_c)'; then
    echo "$file needs more than macOS has" >&2
    exit 1
  fi
done
sed "s/@VERSION@/$version/" "$here/Info.plist" > "$app/Info.plist"
plutil -lint -s "$app/Info.plist"
cp "$here/x3d-browser.icns" "$app/Resources/"
bash "$here/../worlds/stage.sh" "$app/Resources/worlds"
cp "$root/LICENSE" "$root/NOTICE" "$app/Resources/licences/"
python3 "$here/licences.py" "$(rustc -vV | sed -n 's/^host: //p')" > "$app/Resources/licences/third-party.txt"
cp "$(rustc --print sysroot)/share/doc/rust/COPYRIGHT-library.html" "$app/Resources/licences/rust-library.html"
# Signed by nobody in particular, which Apple silicon asks for at least.
codesign --force --sign - "$app/Frameworks/$name"
codesign --force --sign - "$work/image/X3D Browser.app"
codesign --verify --deep --strict "$work/image/X3D Browser.app"

ln -s /Applications "$work/image/Applications"
rm -rf "$out"
mkdir -p "$out"
hdiutil create -quiet -volname "X3D Browser" -srcfolder "$work/image" -fs HFS+ -format UDZO \
  "$out/x3d-browser-$version-macos-$arch.dmg"
ls -l "$out"
