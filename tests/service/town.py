"""town.py: an invented town as Valhalla's tiles, for routing_test: streets where the service's stand-in places are.
Run by hand with pyvalhalla 3.9.3, pyosmium and osmium-tool (maps/build.sh's), after a change here or of Valhalla's release; its result
in town/ is kept in the repository.

    PATH=<venv>/lib/python3.12/site-packages/valhalla/bin:<venv>/bin:$PATH python tests/service/town.py

First Street goes east along 59.9110 N and Northway north along 10.7600 E, both fast; so does West Road along 10.7300 E,
from north to south ONE WAY. All others are slow. Northway is closed between 59.9200 and 59.9210. The Harbour is a quarter
of its own, large enough to be taken for one, and no road leads there."""
import json, pathlib, subprocess, sys, tempfile
import osmium
from neutral import neutral

here = pathlib.Path(__file__).resolve().parent / "town"
LAT = [59.9110 + 0.0010 * i for i in range(30)]
LON = [10.7300 + 0.0060 * i for i in range(9)]

def number(row, column):
    return 1 + row * len(LON) + column

ways = []
for row in range(len(LAT)):
    fast = row == 0
    if fast or row % 3 == 0 or row == 19:
        ways.append(([number(row, c) for c in range(len(LON))], {"highway": "primary" if fast else "residential", "maxspeed": "80" if fast else "30",
                                                                 "name": "First Street" if fast else f"{row} Lane"}))
for column in range(len(LON)):
    name = {0: "West Road", 5: "Northway"}.get(column, f"{column} Street")
    tags = {"highway": "primary" if column in (0, 5) else "residential", "maxspeed": "80" if column in (0, 5) else "30", "name": name}
    if column == 0:
        tags["oneway"] = "-1"
    rows = [number(r, column) for r in range(len(LAT))]
    if column == 5:
        ways += [(rows[:10], tags), (rows[10:], tags)]       # nothing between 59.9200 and 59.9210
    else:
        ways.append((rows, tags))
QUAY = [[9001 + 10 * r + c for c in range(10)] for r in range(8)]
ways += [(row, {"highway": "residential", "name": f"{i} Quay"}) for i, row in enumerate(QUAY)]
ways += [([row[c] for row in QUAY], {"highway": "residential", "name": f"{c} Pier"}) for c in range(10)]

THINGS = [(59.9205, 10.7450, {"place": "town", "name": "Probstadt", "name:ro": "Probești"}),
          (59.9050, 10.7400, {"tourism": "attraction", "name": "The Harbour"}), (59.9110, 10.7520, {"railway": "station", "name": "Central Station"}),
          (59.9300, 10.7600, {"shop": "bakery", "name": "Hill Bakery"}), (59.9200, 10.7300, {"amenity": "library", "name": "Old Library"}),
          (59.9400, 10.7700, {"amenity": "school", "name": "North School"}), (59.9120, 10.7360, {"amenity": "fuel", "brand": "Nearfuel"}),
          (59.9350, 10.7660, {"amenity": "fuel"}), (59.9250, 10.7480, {"tourism": "museum", "name": "Größtes Schloß"}),
          (59.9260, 10.7480, {"amenity": "theatre", "name": "Teatrul Științei"}), (59.9270, 10.7480, {"railway": "station", "station": "subway", "name": "Underground"})]

with tempfile.TemporaryDirectory() as tmp:
    pbf = pathlib.Path(tmp, "town.osm.pbf")
    with osmium.SimpleWriter(str(pbf)) as out:
        used = {n for refs, _ in ways for n in refs}
        for row, lat in enumerate(LAT):
            for column, lon in enumerate(LON):
                if number(row, column) in used:
                    out.add_node(osmium.osm.mutable.Node(id=number(row, column), location=(lon, lat), version=1))
        for r, row in enumerate(QUAY):
            for c, n in enumerate(row):
                out.add_node(osmium.osm.mutable.Node(id=n, location=(10.7355 + 0.001 * c, 59.9035 + 0.0005 * r), version=1))
        for i, (lat, lon, tags) in enumerate(THINGS):
            out.add_node(osmium.osm.mutable.Node(id=9501 + i, location=(lon, lat), version=1, tags=tags))
        for i, (refs, tags) in enumerate(ways):
            out.add_way(osmium.osm.mutable.Way(id=i + 1, nodes=refs, tags=tags, version=1))
    tar, tiles = pathlib.Path(tmp, "valhalla_tiles.tar"), pathlib.Path(tmp, "tiles")
    config = pathlib.Path(tmp, "valhalla.json")
    config.write_text(subprocess.run(["valhalla_build_config", "--mjolnir-tile-dir", tiles, "--mjolnir-tile-extract", tar, "--mjolnir-concurrency", "1"],
                                     check=True, capture_output=True, text=True).stdout)
    subprocess.run(["valhalla_build_tiles", "-c", config, pbf], check=True, stdout=subprocess.DEVNULL)
    subprocess.run(["valhalla_build_extract", "-c", config, "-O"], check=True, stdout=subprocess.DEVNULL)
    (here / "valhalla").mkdir(parents=True, exist_ok=True)
    (here / "valhalla/valhalla_tiles.tar").write_bytes(neutral(tar))
    settings = json.loads(config.read_text())
    settings["mjolnir"] = {k: v for k, v in settings["mjolnir"].items() if not isinstance(v, str)}    # no paths of this machine
    (here / "valhalla/valhalla.json").write_text(json.dumps(settings, indent=1) + "\n")
    subprocess.run([sys.executable, here.parents[2] / "maps/search.py", pbf, here / "search.sqlite"], check=True, stdout=subprocess.DEVNULL)
    (here / "version").write_text("town 1\n")
print(*(f"{f.relative_to(here)} {f.stat().st_size}" for f in here.rglob("*") if f.is_file()), sep="\n")
