"""search.py REGION.osm.pbf OUT.sqlite: the names to look for, and the kinds of place, for the presenter's search.
Read by apps/NavigationPlugin/impl/Search.cc. Needs osmium-tool on PATH and pyosmium. No house numbers.

    p       one place, street or thing each: its name (none: only its kind is known), kind, class, position, town
    names   what its words are found by: its names in all languages kept, and its town's (FTS5, no contents of its own)
    words   every word of the names, and letters: the words by three letters in a row, for slips
    kind    a kind's label and the words it is asked by (kinds.json)
"""
import json, math, pathlib, re, sqlite3, subprocess, sys, tempfile, time, unicodedata
import osmium

CLASS = {"city": 0, "town": 1, "village": 2, "suburb": 3, "hamlet": 3, "quarter": 3, "neighbourhood": 4, "isolated_dwelling": 4, "locality": 5}
THING, STREET = 5, 6
REACH = {0: 6.0, 1: 2.5, 2: 1.0}                      # how far a city, a town, a village is one's town, against each other
KEYS = ("amenity", "shop", "tourism", "leisure", "historic", "railway", "aeroway", "natural", "office", "craft", "man_made", "public_transport")
LANGUAGES = ("name:en", "name:de", "name:ro", "name:hu", "alt_name", "short_name", "official_name", "old_name", "int_name", "loc_name")
KINDS = json.loads((pathlib.Path(__file__).parent / "kinds.json").read_text())
TAGS = {tuple(k["tag"].split("=")): i + 1 for i, k in enumerate(KINDS.values())}
STATION = list(KINDS).index("station") + 1
UMLAUT = str.maketrans({"ä": "ae", "ö": "oe", "ü": "ue"})


def fold(text):
    """As the presenter folds what is typed (Search.cc): small, without accents, ß as ss."""
    text = unicodedata.normalize("NFD", text.lower().replace("ß", "ss").replace("ø", "o").replace("đ", "d").replace("ł", "l"))
    return "".join(c for c in text if not unicodedata.combining(c))


def words(text):
    return re.findall(r"[^\W_]+", fold(text))


def wanted(tags):                                     # of a relation: a thing, no line of a bus and no county
    return tags.get("type") not in ("route", "route_master", "restriction", "network", "associatedStreet", "street") and any(k in tags for k in KEYS)


class Members(osmium.SimpleHandler):
    """A castle of several outlines is a relation, which has no place of its own: its members have."""
    def __init__(self):
        super().__init__()
        self.of = {}                                  # "n" or "w" and number: the relations it is in

    def relation(self, r):
        if wanted(r.tags):
            for m in r.members:
                if m.type in "nw" and m.role != "inner":
                    self.of.setdefault((m.type, m.ref), []).append(r.id)


class Reader(osmium.SimpleHandler):
    def __init__(self, members):
        super().__init__()
        self.members, self.at = members, {}           # of each relation: where its members are
        self.towns, self.things, self.streets = [], [], {}

    def take(self, tags, lat, lon):
        name = tags.get("name")
        kind = next((TAGS[k, tags[k]] for k in ("amenity", "shop", "tourism", "railway", "aeroway") if k in tags and (k, tags[k]) in TAGS), 0)
        if kind == STATION and (tags.get("station") in ("subway", "light_rail", "monorail", "miniature") or tags.get("subway") == "yes"):
            kind = 0
        other = {v for k in LANGUAGES for v in (tags.get(k) or "").split(";")} - {"", name}
        if name and tags.get("place") in CLASS:
            self.towns.append((name, other, CLASS[tags["place"]], lat, lon))
        elif name and "highway" in tags and tags["highway"] not in ("bus_stop", "platform", "rest_area", "services"):
            self.streets.setdefault(name, []).append((lat, lon))
        elif kind or name and any(k in tags for k in KEYS):
            self.things.append((name or tags.get("brand") or tags.get("operator"), other, kind, lat, lon))

    def within(self, kind, number, lat, lon):
        for r in self.members.get((kind, number), ()):
            self.at.setdefault(r, []).append((lat, lon))

    def relation(self, r):
        at = self.at.get(r.id)
        if at and wanted(r.tags):
            lat, lon = (sum(v) / len(at) for v in zip(*at))
            self.take({t.k: t.v for t in r.tags if t.k not in ("place", "highway")}, *min(at, key=lambda p: (p[0] - lat) ** 2 + (p[1] - lon) ** 2))

    def node(self, n):
        self.within("n", n.id, n.location.lat, n.location.lon)
        if n.tags:
            self.take(n.tags, n.location.lat, n.location.lon)

    def way(self, w):
        try:
            at = w.nodes[len(w.nodes) // 2].location
            self.within("w", w.id, at.lat, at.lon)
            self.take(w.tags, at.lat, at.lon)
        except osmium.InvalidLocationError:
            pass


class Towns:
    """The town of a point: the nearest, a city reaching further than a village."""
    def __init__(self, towns):
        self.cells = {}
        for i, (_, _, cls, lat, lon) in enumerate(towns, 1):
            if cls in REACH:
                self.cells.setdefault((int(lat * 5), int(lon * 5)), []).append((i, cls, lat, lon))

    def of(self, lat, lon, below=9):
        best, found = 1e9, 0
        y, x, east = int(lat * 5), int(lon * 5), math.cos(math.radians(lat))
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                for i, cls, la, lo in self.cells.get((y + dy, x + dx), ()):
                    d = math.hypot(la - lat, (lo - lon) * east) / REACH[cls]
                    if cls < below and d < best:
                        best, found = d, i
        return found


def cell(lat, lon):                                    # a tenth of a degree
    return (math.floor(lat * 10) + 900) * 3600 + math.floor(lon * 10) + 1800


start = time.time()
with tempfile.TemporaryDirectory(dir=pathlib.Path(sys.argv[2]).resolve().parent) as tmp:
    named = tmp + "/named.osm.pbf"
    subprocess.run(["osmium", "tags-filter", "--no-progress", "-o", named, sys.argv[1], "nwr/name", *("nwr/" + k["tag"] for k in KINDS.values())], check=True)
    members = Members()
    members.apply_file(named)
    read = Reader(members.of)
    read.apply_file(named, locations=True)
print(f"read in {time.time() - start:.0f} s: {len(read.towns)} towns and parts, {len(read.things)} things, {len(read.streets)} names of streets", flush=True)

out = pathlib.Path(sys.argv[2])
out.unlink(missing_ok=True)
db = sqlite3.connect(out)
db.executescript("""pragma journal_mode=off; pragma synchronous=off; pragma page_size=4096;
create table p(id integer primary key, name text, kind int, class int, lat int, lon int, town int, cell int);
create virtual table names using fts5(name, content='', detail=none, columnsize=0, prefix='2 3', tokenize="unicode61 remove_diacritics 2");
create table words(id integer primary key, word text, n int);
create virtual table letters using fts5(word, content='', detail=none, columnsize=0, tokenize='trigram');
create table kind(id integer primary key, label text);
create table kind_word(word text primary key, kind int) without rowid;""")
read.towns.sort(key=lambda t: t[2])                   # what counts most comes first, for a search that stops early
towns, count, vocabulary = Towns(read.towns), 0, {}


def put(name, other, kind, cls, lat, lon, town):
    global count
    count += 1
    db.execute("insert into p values(?,?,?,?,?,?,?,?)", (count, name, kind, cls, round(lat * 1e5), round(lon * 1e5), town, cell(lat, lon) if kind else None))
    said = " ".join([name or "", *other])
    if said != (long := said.lower().translate(UMLAUT)) and re.search("[äöüÄÖÜ]", said):
        said += " " + long                             # Muenchen
    if said.strip():
        db.execute("insert into names(rowid, name) values(?,?)", (count, " ".join(words(said + " " + (read.towns[town - 1][0] if town else "")))))
        for w in set(words(name or "")):
            vocabulary[w] = vocabulary.get(w, 0) + 1


for name, other, cls, lat, lon in read.towns:          # first: `town` is their number
    put(name, other, 0, cls, lat, lon, towns.of(lat, lon, cls))
for name, other, kind, lat, lon in read.things:
    put(name, other, kind, THING, lat, lon, towns.of(lat, lon))
for name, parts in read.streets.items():               # a street once in each town, by its part nearest the middle
    by = {}
    for lat, lon in parts:
        by.setdefault(towns.of(lat, lon), []).append((lat, lon))
    for town, at in by.items():
        la, lo = sum(p[0] for p in at) / len(at), sum(p[1] for p in at) / len(at)
        put(name, (), 0, STREET, *min(at, key=lambda p: (p[0] - la) ** 2 + (p[1] - lo) ** 2), town)
for i, (w, n) in enumerate(((w, n) for w, n in vocabulary.items() if len(w) > 3 and not w.isdigit()), 1):
    db.execute("insert into words values(?,?,?)", (i, w, n))
    db.execute("insert into letters(rowid, word) values(?,?)", (i, w))
for i, k in enumerate(KINDS.values(), 1):
    db.execute("insert into kind values(?,?)", (i, k["label"]))
    db.executemany("insert or ignore into kind_word values(?,?)", ((" ".join(words(w)), i) for w in k["words"]))
db.execute("create index nearest on p(kind, cell) where kind > 0")
db.execute("insert into names(names) values('optimize')")
db.commit()
db.execute("vacuum")
db.close()
print(f"{count} places in {time.time() - start:.0f} s, {out.stat().st_size / 1e6:.1f} MB")
