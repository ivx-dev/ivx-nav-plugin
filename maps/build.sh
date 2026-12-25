#!/bin/sh
# Makes one region's maps from OpenStreetMap, after Headwaters' build/maps, without Docker:
#   maps/build.sh [REGION] [WEST,SOUTH,EAST,NORTH]        # europe/romania unless said
# into $MAPS/<name>: tiles.pmtiles, share/ (styles, glyphs, signs), valhalla/ (routing), search.sqlite, routes/ (drives for the
# host application). The network is used here and never by the plugin. Needs $TOOLS: jre25/, dl/planetiler.jar (0.11.2), venv312/
# with pyvalhalla 3.9.3 and pyosmium, osmium/ (osmium-tool), and ref/ with checkouts of TrailCurrentGodwit (c63285a) and TrailCurrentHeadwaters (8227954).
# The folder can be moved; share/fonts are links into ref/: copy it with cp -L.
#
# A large region: one step at a time, with its bounds. Here Germany and Romania, their extracts merged by osmium into
# dl/germany-romania.osm.pbf, which is there and so not fetched:
#   STEPS=routing MEMORY=16G THREADS=8 KEEP=41 maps/build.sh germany-romania 5.8,43.5,29.8,55.2     # then look, then tiles
# KEEP: a step is stopped when fewer G are free. LEAN=1: the loose routing tiles go once they are in the tar.
set -eu
STEPS=${STEPS:-tiles look routing search}; MEMORY=${MEMORY:-8G}; THREADS=${THREADS:-4}; KEEP=${KEEP:-30}; LEAN=${LEAN:-}
region=${1:-europe/romania}; bounds=${2:-20.2,43.5,29.8,48.4}
here=$(cd "$(dirname "$0")" && pwd)
TOOLS=${TOOLS:-/bigdata/work/nav}; name=$(basename "$region"); out=${MAPS:-$TOOLS/maps}/$name
bounded() { systemd-run --user --scope -q --slice="$slice" -p MemoryMax="$MEMORY" -- nice "$@"; }
free() { df --output=avail -BG "$TOOLS" | tail -1 | tr -dc 0-9; }
slice=navmaps$$.slice
pbf=$TOOLS/dl/$name.osm.pbf
[ "$(free)" -ge "$KEEP" ] || { echo "less than $KEEP G free" >&2; exit 1; }
mkdir -p "$out/share/styles/3d" "$out/share/styles/night" "$out/share/fonts" "$out/valhalla" "$out/routes"
[ -f "$pbf" ] || curl -fL --retry 2 -o "$pbf" "https://download.geofabrik.de/$region-latest.osm.pbf"

tiles() {
  cd "$out" && bounded "$TOOLS/jre25/bin/java" -Xmx"${HEAP:-3g}" -jar "$TOOLS/dl/planetiler.jar" --osm-path="$pbf" \
    --natural-earth-path="$TOOLS/dl/ne" --download --area="$name" --bounds="$bounds" --threads="$THREADS" --nodemap-type=sparsearray --nodemap-storage=ram --tmpdir=tmp --output=tiles.pmtiles --force
}
look() {
  web=$TOOLS/ref/TrailCurrentHeadwaters/containers/frontend/public/maps-static
  style=$TOOLS/ref/TrailCurrentGodwit/os/meta-godwit/recipes-godwit/godwit-map-style/files/godwit-style.py
  cp -r "$web/sprites" "$out/share/"
  for f in "Noto Sans Regular" "Noto Sans Bold" "Noto Sans Italic"; do ln -sfn "$web/fonts/$f" "$out/share/fonts/$f"; done
  python3 -I "$style" "$web/styles/3d/style.json" "$out/share/styles/3d/style.json" "$out/share" "$out/tiles.pmtiles"
  python3 -I "$style" "$web/styles/3d/style.json" "$out/share/styles/night/style.json" "$out/share" "$out/tiles.pmtiles" --night
  sed -i "s|file://$out/|file:///MAPS/|g" "$out/share/styles/3d/style.json" "$out/share/styles/night/style.json"   # view/Files.cpp
  # Where the map stands until the car's place is known: the whole region, in 910 by 400.
  python3 -I - "$bounds" "$out/share/styles/3d/style.json" "$out/share/styles/night/style.json" <<'EOF'
import json, math, sys
west, south, east, north = map(float, sys.argv[1].split(","))
y = lambda lat: math.degrees(math.asinh(math.tan(math.radians(lat))))
zoom = math.log2(min(910 / (east - west), 400 / (y(north) - y(south))) * 360 / 512)
middle = math.degrees(math.atan(math.sinh(math.radians((y(south) + y(north)) / 2))))
for path in sys.argv[2:]:
    style = json.load(open(path, encoding="utf-8"))
    style.update(center=[round((west + east) / 2, 4), round(middle, 4)], zoom=round(zoom, 2))
    json.dump(style, open(path, "w", encoding="utf-8"), separators=(",", ":"))
EOF
}
routing() {
  cd "$out/valhalla" && PATH=$TOOLS/venv312/lib/python3.12/site-packages/valhalla/bin:$TOOLS/venv312/bin:$PATH
  valhalla_build_config --mjolnir-tile-dir "$PWD/tiles" --mjolnir-tile-extract "$PWD/valhalla_tiles.tar" \
    --mjolnir-admin "$PWD/admin.sqlite" --mjolnir-concurrency "$THREADS" > valhalla.json
  bounded valhalla_build_admins -c valhalla.json "$pbf"
  bounded valhalla_build_tiles -c valhalla.json "$pbf"
  valhalla_build_extract -c valhalla.json -O
  [ -z "$LEAN" ] || { [ "$(find tiles -name '*.gph' | wc -l)" = "$(tar tf valhalla_tiles.tar | grep -c '\.gph$')" ] && rm -r tiles; }
  [ "$name" != andorra ] || "$TOOLS/venv312/bin/python" "$here/routes.py" valhalla.json "$out/routes"
}
search() { PATH=$TOOLS/osmium/usr/bin:$PATH bounded "$TOOLS/venv312/bin/python" "$here/search.py" "$pbf" "$out/search.sqlite"; }
# Which data it is, for the presenter's data_version
printf '%s %s\n' "$name" "$(date -u -r "$pbf" +%Y-%m-%d)" > "$out/version"
( while sleep 5; do [ "$(free)" -ge "$KEEP" ] || { echo "stopped: less than $KEEP G free" >&2; systemctl --user stop "$slice"; }; done ) & guard=$!
trap 'kill $guard 2>/dev/null || true' EXIT
for step in $STEPS; do ( $step ) > "$out/$step.log" 2>&1 & eval "$step=\$!"; done
bad=0; for step in $STEPS; do eval "wait \$$step" || { echo "$step failed: $out/$step.log" >&2; bad=1; }; done
du -shL "$out/tiles.pmtiles" "$out/valhalla/valhalla_tiles.tar" "$out/search.sqlite" "$out/share" 2>/dev/null || true
exit $bad
