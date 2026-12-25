#!/usr/bin/env bash
# The Windows half of package.sh, for Git Bash at a Visual Studio developer
# prompt: a .zip and, with Inno Setup 6, an installer.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
source "$here/../env.sh"
bash "$here/../build.sh"
release=$root/build-browser/cargo/release
out=$root/build-browser/package
version=$(sed -n 's/^version = "\(.*\)"/\1/p' "$here/../Cargo.toml" | head -1)
name=x3d-browser-$version-windows-x86_64

rm -rf "$out"
mkdir -p "$out/$name/licences"
cp "$release/x3d-browser.exe" "$release/x3d_c.dll" "$out/$name/"
# Everything else comes with Windows.
for file in x3d-browser.exe x3d_c.dll; do
  if MSYS2_ARG_CONV_EXCL='*' dumpbin.exe /nologo /dependents "$(cygpath -w "$out/$name/$file")" |
    grep -iE '(vcruntime|msvcp|ucrtbase|api-ms-win-crt|dxcompiler)[^ ]*\.dll'; then
    echo "$file needs more than Windows has" >&2
    exit 1
  fi
done
bash "$here/../worlds/stage.sh" "$out/$name/worlds"
cp "$root/LICENSE" "$root/NOTICE" "$out/$name/licences/"
python "$here/licences.py" x86_64-pc-windows-msvc > "$out/$name/licences/third-party.txt"
cp "$(rustc --print sysroot)/share/doc/rust/COPYRIGHT-library.html" "$out/$name/licences/rust-library.html"

inno=$(command -v ISCC.exe || echo "/c/Program Files (x86)/Inno Setup 6/ISCC.exe")
MSYS2_ARG_CONV_EXCL='*' "$inno" /Qp "/DVersion=$version" "/DFiles=$(cygpath -w "$out/$name")" \
  "/O$(cygpath -w "$out")" "/F$name-setup" "$(cygpath -w "$here/x3d-browser.iss")"
(cd "$out" && python -m zipfile -c "$name.zip" "$name")
rm -r "${out:?}/$name"
ls -l "$out"
