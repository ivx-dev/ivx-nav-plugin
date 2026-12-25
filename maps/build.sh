#!/bin/sh
# Makes one region's maps from OpenStreetMap, after Headwaters' build/maps, without Docker:
#   maps/build.sh [REGION] [WEST,SOUTH,EAST,NORTH]        # europe/andorra unless said
# into $MAPS/<name>: tiles.pmtiles, share/ (styles, glyphs, signs), valhalla/ (routing), routes/ (drives for the host
# application). The network is used here and never by the plugin. Needs $TOOLS: jre25/, dl/planetiler.jar (0.11.2), venv312/
# with pyvalhalla 3.9.3, and ref/ with checkouts of TrailCurrentGodwit (c63285a) and TrailCurrentHeadwaters (8227954).
# The styles hold absolute paths: moving the folder means making them again.
set -eu
region=${1:-europe/andorra}; bounds=${2:-1.35,42.40,1.85,42.70}
here=$(cd "$(dirname "$0")" && pwd)
TOOLS=${TOOLS:-/bigdata/work/nav}; name=$(basename "$region"); out=${MAPS:-$TOOLS/maps}/$name
bounded() { systemd-run --user --scope -q -p MemoryMax=8G -- nice "$@"; }
pbf=$TOOLS/dl/$name.osm.pbf
[ "$(df --output=avail -BG "$TOOLS" | tail -1 | tr -dc 0-9)" -ge 30 ] || { echo "less than 30 G free" >&2; exit 1; }
mkdir -p "$out/share/styles/3d" "$out/share/styles/night" "$out/share/fonts" "$out/valhalla" "$out/routes"
[ -f "$pbf" ] || curl -fL --retry 2 -o "$pbf" "https://download.geofabrik.de/$region-latest.osm.pbf"

tiles() {
  cd "$out" && bounded "$TOOLS/jre25/bin/java" -Xmx3g -jar "$TOOLS/dl/planetiler.jar" --osm-path="$pbf" \
    --natural-earth-path="$TOOLS/dl/ne" --download --area="$name" --bounds="$bounds" --threads=8 --tmpdir=tmp --output=tiles.pmtiles --force
}
look() {
  web=$TOOLS/ref/TrailCurrentHeadwaters/containers/frontend/public/maps-static
  style=$TOOLS/ref/TrailCurrentGodwit/os/meta-godwit/recipes-godwit/godwit-map-style/files/godwit-style.py
  cp -r "$web/sprites" "$out/share/"
  for f in "Noto Sans Regular" "Noto Sans Bold" "Noto Sans Italic"; do ln -sfn "$web/fonts/$f" "$out/share/fonts/$f"; done
  python3 -I "$style" "$web/styles/3d/style.json" "$out/share/styles/3d/style.json" "$out/share" "$out/tiles.pmtiles"
  python3 -I "$style" "$web/styles/3d/style.json" "$out/share/styles/night/style.json" "$out/share" "$out/tiles.pmtiles" --night
}
routing() {
  cd "$out/valhalla" && PATH=$TOOLS/venv312/lib/python3.12/site-packages/valhalla/bin:$TOOLS/venv312/bin:$PATH
  valhalla_build_config --mjolnir-tile-dir "$PWD/tiles" --mjolnir-tile-extract "$PWD/valhalla_tiles.tar" \
    --mjolnir-admin "$PWD/admin.sqlite" --mjolnir-concurrency 4 > valhalla.json
  bounded valhalla_build_admins -c valhalla.json "$pbf"
  bounded valhalla_build_tiles -c valhalla.json "$pbf"
  valhalla_build_extract -c valhalla.json -O
  [ "$name" != andorra ] || "$TOOLS/venv312/bin/python" "$here/routes.py" valhalla.json "$out/routes"
}
# Which data it is, for the presenter's data_version
printf '%s %s\n' "$name" "$(date -u -r "$pbf" +%Y-%m-%d)" > "$out/version"
for step in tiles look routing; do ( $step ) > "$out/$step.log" 2>&1 & eval "$step=\$!"; done
bad=0; for step in tiles look routing; do eval "wait \$$step" || { echo "$step failed: $out/$step.log" >&2; bad=1; }; done
du -shL "$out/tiles.pmtiles" "$out/valhalla/valhalla_tiles.tar" "$out/share"
exit $bad
