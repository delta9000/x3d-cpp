#!/usr/bin/env bash
# Puts the example worlds together in a folder: the ones here, and the model
# and the walker that other parts of the repository have too.
# Usage: stage.sh FOLDER
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
to=$1
rm -rf "$to"
mkdir -p "$to/lion"
cp "$here"/*.x3d "$here/tour.json" "$to/"
cp -R "$here"/{globe,materials,orrery,particles,pictures,splats,textures,volumes,walk} "$to/"
lion=$root/examples/cpu_raster/assets/models/lion_head
cp "$lion"/lion_head.x3d "$lion"/*.jpg "$to/lion/"
walker=$root/docs/wiki/tutorials/learn-x3d/scenes/11-walker
# The sed of macOS has no address 0. There is no <meta> in the first line.
sed '1,/<meta /s/<meta /<meta name="title" content="A walking person"\/>&/' "$walker.x3d" > "$to/person.x3d"
cp "$walker-floor.png" "$to/"
chmod -R u=rwX,go=rX "$to"
