"""land.py: an invented land for what is said to Nina, for where_test and spoken_test: its search.sqlite and Valhalla's tiles. Some of its towns have
the names of real ones, for how those are said and misheard; nothing in it is where it really is. Run by hand as town.py; its result in land/ is kept.

Timișoara is at 60.0 N 10.0 E, Turda and Cluj-Napoca to the north, București to the east, Baia between them and Baia Mare behind; two villages Poiana
about as far away as each other. No road leads to Insula, nor to Copăceni, which is 2 km from Turda."""
import json, pathlib, subprocess, sys, tarfile, tempfile
import osmium

here = pathlib.Path(__file__).resolve().parent / "land"
nodes, ways, count = {}, [], 0


def node(lat, lon, **tags):
    global count
    count += 1
    nodes[count] = (lat, lon, {k.replace("__", ":"): v for k, v in tags.items()})
    return count


def grid(lat, lon, across, along):
    """Streets of a town: `across` go east, from the south, `along` go north, from the west; 220 m apart."""
    at = [[node(lat + 0.002 * (r - len(across) // 2), lon + 0.004 * (c - len(along) // 2)) for c in range(len(along))] for r in range(len(across))]
    for r, name in enumerate(across):
        ways.append((at[r], {"highway": "residential", "name": name}))
    for c, name in enumerate(along):
        ways.append(([row[c] for row in at], {"highway": "residential", "name": name}))
    return at[len(across) // 2][len(along) // 2]


def road(a, b, name):
    (la, lo, _), (lb, lp, _) = nodes[a], nodes[b]
    steps = 20
    ways.append(([a, *(node(la + (lb - la) * i / steps, lo + (lp - lo) * i / steps) for i in range(1, steps)), b], {"highway": "primary", "maxspeed": "90", "name": name}))


def houses(lat, lon, street, numbers, **more):
    """From (lat, lon) eastwards, 11 m for each number."""
    for n in numbers:
        node(lat + 0.0001 * (1 if int("".join(c for c in n if c.isdigit())) % 2 else -1), lon + 0.0002 * int("".join(c for c in n if c.isdigit())), addr__housenumber=n, **({"addr__street": street} if street else {}), **more)


timisoara = grid(60.0, 10.0, ["Strada Lalelelor", "Calea Lipovei", "Bulevardul Revoluției", "Strada 1 Decembrie 1918", "Strada Mihai Eminescu"], ["Strada Unirii", "Strada Morii", "Strada Gării"])
turda = grid(60.4, 10.15, ["Strada Lalelelor", "Strada Victoriei", "Strada Unirii"], ["Strada Gării", "Strada Salinelor", "Strada Fabricii"])
cluj = grid(60.5, 10.1, ["Strada Victoriei", "Strada Horea", "Aleea Horea"], ["Strada Unirii", "Strada Memorandumului", "Strada Gării"])
bucuresti = grid(60.3, 11.0, ["Calea Victoriei", "Strada Unirii", "Strada Gării"], ["Strada Academiei", "Strada Lipscani", "Bulevardul Magheru"])
baia = grid(60.2, 10.4, ["Strada Unirii", "Strada Principală"], ["Strada Gării", "Strada Școlii"])
baia_mare = grid(60.45, 10.6, ["Strada Unirii", "Strada Gării"], ["Strada Minerilor", "Strada Victoriei"])
poiana_east = grid(60.05, 10.3, ["Strada Principală"], ["Strada Morii", "Strada Bisericii"])
poiana_west = grid(60.05, 9.68, ["Strada Principală"], ["Strada Morii", "Strada Bisericii"])
for a, b, name in [(timisoara, turda, "Drumul Mare"), (turda, cluj, "Drumul Mare"), (timisoara, baia, "Drumul Sării"), (baia, bucuresti, "Drumul Sării"),
                   (baia, baia_mare, "Drumul Minei"), (timisoara, poiana_east, "Drumul Poienii"), (timisoara, poiana_west, "Drumul Poienii")]:
    road(a, b, name)

node(60.0005, 10.0005, place="city", name="Timișoara", name__de="Temeswar", name__hu="Temesvár")
node(60.4005, 10.1505, place="town", name="Turda", name__de="Thorenburg")
node(60.5005, 10.1005, place="city", name="Cluj-Napoca", name__de="Klausenburg", name__hu="Kolozsvár")
node(60.3005, 11.0005, place="city", name="București", name__en="Bucharest", name__de="Bukarest", name__ru="Бухарест")
node(60.2005, 10.4005, place="village", name="Baia")
node(60.4505, 10.6005, place="city", name="Baia Mare")
node(60.0505, 10.3005, place="village", name="Poiana")
node(60.0505, 9.6805, place="village", name="Poiana")
island = grid(61.5, 13.0, ["Strada Farului"], ["Strada Portului", "Strada Plajei"])
node(61.5005, 13.0005, place="village", name="Insula")
grid(60.42, 10.15, ["Strada Salcâmilor"], ["Strada Nicolae Galea", "Strada Fântânii"])     # beside Turda, without a road
node(60.4205, 10.1505, place="village", name="Copăceni")

houses(59.996, 9.996, "Strada Lalelelor", ["1", "3", "5", "7", "2", "4", "6", "8", "10", "12", "12A", "16"])
houses(60.002, 9.996, "Strada 1 Decembrie 1918", ["1", "3", "5"])
houses(60.4, 10.146, "Str. Victoriei", ["2", "4", "14", "15"])                    # shortened, as many addresses are
houses(60.298, 10.996, "Calea Victoriei", ["10", "12", "12B"])
houses(60.05, 10.3, None, ["5", "7", "44"], addr__place="Poiana")
ends = [node(59.998, 9.9962, addr__housenumber="2", addr__street="Calea Lipovei"), node(59.998, 10.0002, addr__housenumber="22", addr__street="Calea Lipovei")]
ways.append((ends, {"addr:interpolation": "even"}))

node(60.0015, 10.0030, amenity="fuel", brand="Nearfuel")
node(60.4015, 10.1530, amenity="fuel", brand="Turdafuel")
node(60.0025, 9.9990, amenity="parking")
node(60.4992, 10.1010, amenity="pharmacy", name="Farmacia Verde")
node(60.0030, 10.0040, amenity="pharmacy", name="Farmacia Albă")
node(60.3010, 10.9980, tourism="museum", name="Muzeul Satului")
node(60.5010, 10.0990, tourism="hotel", name="Hotel Continental")

with tempfile.TemporaryDirectory() as tmp:
    pbf = pathlib.Path(tmp, "land.osm.pbf")
    with osmium.SimpleWriter(str(pbf)) as out:
        for i, (lat, lon, tags) in sorted(nodes.items()):
            out.add_node(osmium.osm.mutable.Node(id=i, location=(lon, lat), version=1, tags=tags))
        for i, (refs, tags) in enumerate(ways):
            out.add_way(osmium.osm.mutable.Way(id=i + 1, nodes=refs, tags=tags, version=1))
    tar, tiles, config = pathlib.Path(tmp, "valhalla_tiles.tar"), pathlib.Path(tmp, "tiles"), pathlib.Path(tmp, "valhalla.json")
    config.write_text(subprocess.run(["valhalla_build_config", "--mjolnir-tile-dir", tiles, "--mjolnir-tile-extract", tar, "--mjolnir-concurrency", "1"],
                                     check=True, capture_output=True, text=True).stdout)
    subprocess.run(["valhalla_build_tiles", "-c", config, pbf], check=True, stdout=subprocess.DEVNULL)
    subprocess.run(["valhalla_build_extract", "-c", config, "-O"], check=True, stdout=subprocess.DEVNULL)
    (here / "valhalla").mkdir(parents=True, exist_ok=True)
    raw = bytearray(tar.read_bytes())                               # nobody's name in it, and every tile where the file's own index says
    for m in tarfile.open(tar):
        for at in {m.offset, m.offset_data - 512}:
            raw[at + 265:at + 329] = bytes(64)
            raw[at + 148:at + 156] = b" " * 8
            raw[at + 148:at + 156] = b"%06o\0 " % sum(raw[at:at + 512])
    (here / "valhalla/valhalla_tiles.tar").write_bytes(raw)
    settings = json.loads(config.read_text())
    settings["mjolnir"] = {k: v for k, v in settings["mjolnir"].items() if not isinstance(v, str)}    # no paths of this machine
    (here / "valhalla/valhalla.json").write_text(json.dumps(settings, indent=1) + "\n")
    subprocess.run([sys.executable, here.parents[2] / "maps/search.py", pbf, here / "search.sqlite"], check=True)
    (here / "version").write_text("land 1\n")
print(*(f"{f.relative_to(here)} {f.stat().st_size}" for f in here.rglob("*") if f.is_file()), sep="\n")
