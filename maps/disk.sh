#!/bin/sh
# A region's maps as a file system of their own, labelled ivx-maps: a second disk of the emulator, a partition in the car. The image
# mounts it read only on /data/maps (yocto/ data-maps.mount).
#   maps/disk.sh FOLDER OUT.img        FOLDER: what maps/build.sh made, .../maps/<name>
set -eu
from=$(cd "$1" && pwd); out=$2; name=$(basename "$from")
tree=$(mktemp -d "$(dirname "$out")/maps.XXXXXX"); trap 'rm -r "$tree"' EXIT
mkdir -p "$tree/$name/valhalla"
cp "$from/version" "$tree/$name/"
cp -L --reflink=auto "$from/tiles.pmtiles" "$from/search.sqlite" "$tree/$name/"
cp -L --reflink=auto "$from/valhalla/valhalla_tiles.tar" "$from/valhalla/valhalla.json" "$tree/$name/valhalla/"
cp -rL "$from/share" "$tree/$name/"
! grep -l "file:///" "$tree/$name"/share/styles/*/style.json | xargs grep -ho 'file:///[^"{]*' | grep -v '^file:///MAPS/' || { echo "a style names a place of this machine" >&2; exit 1; }
(cd "$tree/$name" && find . -type f ! -name SHA256SUMS -exec sha256sum {} + | LC_ALL=C sort -k2 > SHA256SUMS)
ln -s "$name" "$tree/current"
chmod -R a+rX "$tree"
rm -f "$out"; truncate -s "$(($(du -sm "$tree" | cut -f1) * 104 / 100 + 64))M" "$out"
PATH=$PATH:/sbin:/usr/sbin mke2fs -q -t ext4 -m 0 -L ivx-maps -E root_owner=0:0 -d "$tree" "$out"
ls -l "$out"
