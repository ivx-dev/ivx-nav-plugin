"""search.py REGION.osm.pbf OUT.sqlite: the names to look for, and the kinds of place, for the presenter's search.
Read by apps/NavigationPlugin/impl/Search.cc and Where.cc. Needs osmium-tool on PATH and pyosmium.

    p       one place, street or thing each: its name (none: only its kind is known), kind, class, position, town
    names   what its words are found by: its names in all languages kept, and its town's (FTS5, no contents of its own)
    words   every word of the names, and letters: the words by three letters in a row, for slips
    kind    a kind's label and the words it is asked by (kinds.json)
    number  the house numbers of a street, or of a place whose houses are counted without streets, by its number in p. In a table of its own: a
            presenter from before 0.4.0 does not look at it, and a later one goes to the street where it is not there. `all`, by number, one after
            the other: 2 * (number - the one before) + (it has more than digits: 1), a varint; then of such a one the length of the rest and the
            rest ("a", "bis"); its place from the one before (the first: from p's), 1e-5 degrees, latitude and longitude, each a zigzag varint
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
# A street's first word as addresses shorten it, and what a name of a street begins with (Search.cc, wayKind).
SHORT = {"str": "strada", "bd": "bulevardul", "bld": "bulevardul", "blvd": "bulevardul", "bdul": "bulevardul", "bulevard": "bulevardul", "cal": "calea", "al": "aleea",
         "sos": "soseaua", "spl": "splaiul", "pta": "piata", "intr": "intrarea", "prel": "prelungirea"}
WAYS = {"strada", "bulevardul", "calea", "soseaua", "aleea", "splaiul", "piata", "drumul", "intrarea", "prelungirea"}
UMLAUT = str.maketrans({"ä": "ae", "ö": "oe", "ü": "ue"})


def fold(text):
    """As the presenter folds what is typed (Search.cc): small, without accents, ß as ss."""
    text = unicodedata.normalize("NFD", text.lower().replace("ß", "ss").replace("ø", "o").replace("đ", "d").replace("ł", "l"))
    return "".join(c for c in text if not unicodedata.combining(c))


def words(text):
    return re.findall(r"[^\W_]+", fold(text))


def wanted(tags):                                     # of a relation: a thing, no line of a bus and no county
    if "addr:housenumber" in tags and tags.get("type") in ("multipolygon", "building"):
        return True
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
        self.towns, self.things, self.streets, self.houses = [], [], {}, []
        self.numbered, self.between = {}, []          # nodes that have a number; ways along which the houses are counted

    def take(self, tags, lat, lon):
        if said := tags.get("addr:housenumber"):
            self.houses.append((said, tags.get("addr:street"), tags.get("addr:place") or tags.get("addr:city"), lat, lon))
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
            if "addr:housenumber" in n.tags:
                self.numbered[n.id] = (n.tags["addr:housenumber"], n.tags.get("addr:street"), n.tags.get("addr:place") or n.tags.get("addr:city"))
            self.take(n.tags, n.location.lat, n.location.lon)

    def way(self, w):
        try:
            at = w.nodes[len(w.nodes) // 2].location
            self.within("w", w.id, at.lat, at.lon)
            self.take(w.tags, at.lat, at.lon)
            if "addr:interpolation" in w.tags:
                self.between.append((w.tags["addr:interpolation"], w.tags.get("addr:street"), [(n.ref, n.lat, n.lon) for n in w.nodes]))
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


def metres(a, b):
    return math.hypot(a[0] - b[0], (a[1] - b[1]) * math.cos(math.radians(a[0]))) * 111320


def counted(said):
    """Of a house's number as it is written ("12", "12A", "12-14", "3;5"): each as its digits and the rest."""
    for one in re.split(r"[;,]", fold(said)):
        if m := re.fullmatch(r"\s*(?:nr\.?|no\.?)?\s*(\d{1,4})\s*(?:-\s*(\d{1,4})|[-/ ]?\s*([a-z]{1,3}|\d{1,2}[a-z]?))?\s*", one):
            yield int(m[1]), (("/" if m[3][0].isdigit() else "") + m[3]) if m[3] else ""
            if m[2] and int(m[1]) < int(m[2]) < int(m[1]) + 20:
                yield int(m[2]), ""


def interpolated(read):
    """The houses between two numbered corners of a way, as evenly as the way is long."""
    for how, street, nodes in read.between:
        step = {"all": 1, "even": 2, "odd": 2}.get(how) or (int(how) if how.isdigit() else 0)
        at, last = 0.0, None
        for i, (ref, lat, lon) in enumerate(nodes):
            at += metres(nodes[i - 1][1:], (lat, lon)) if i else 0
            along = [(at, lat, lon)] if not i else [*along, (at, lat, lon)]
            corner = read.numbered.get(ref)
            if not corner or not corner[0].isdigit():
                continue
            number = int(corner[0])
            if last and step and 0 < abs(number - last[0]) < 400:
                low, high = last[1], at
                for n in range(last[0] + step * (1 if number > last[0] else -1), number, step * (1 if number > last[0] else -1)):
                    d = low + (high - low) * (n - last[0]) / (number - last[0])
                    j = next(j for j in range(1, len(along)) if along[j][0] >= d - 1e-6)
                    t = (d - along[j - 1][0]) / max(along[j][0] - along[j - 1][0], 1e-9)
                    yield str(n), street or corner[1], corner[2], *(along[j - 1][k] + t * (along[j][k] - along[j - 1][k]) for k in (1, 2))
            last = (number, at)


class Near:
    """What has a name, by where it is."""
    def __init__(self):
        self.cells = {}

    def add(self, name, number, at):
        self.cells.setdefault((name, int(at[0] * 12), int(at[1] * 12)), []).append((number, at))

    def of(self, name, at, most):                     # the nearest, not further than `most` metres (6000 at the most); 0: none
        y, x, best, found = int(at[0] * 12), int(at[1] * 12), most, 0
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                for number, there in self.cells.get((name, y + dy, x + dx), ()):
                    if (d := metres(there, at)) < best:
                        best, found = d, number
        return found


def street_key(name):
    said = words(re.sub(r"(?i)^\s*(b|p)-?\s?(dul|ta)\b\.?", r"\1\2 ", name))
    return tuple([SHORT.get(said[0], said[0]), *said[1:]]) if said else ()


def bare(key):
    return key[1:] if len(key) > 1 and key[0] in WAYS else key


def varint(v):
    out = bytearray()
    while v >= 0x80:
        out.append(v & 0x7F | 0x80)
        v >>= 7
    out.append(v)
    return bytes(out)


def zigzag(v):
    return varint(v << 1 if v >= 0 else (-v << 1) - 1)


def packed(numbers, lat, lon):
    out, n = bytearray(), 0
    for (number, rest), (la, lo) in sorted(numbers.items()):
        out += varint((number - n) << 1 | bool(rest))
        if rest:
            out += varint(len(rest)) + rest.encode()
        out += zigzag(la - lat) + zigzag(lo - lon)
        n, lat, lon = number, la, lo
    return bytes(out)


def cell(lat, lon):                                    # a tenth of a degree
    return (math.floor(lat * 10) + 900) * 3600 + math.floor(lon * 10) + 1800


start = time.time()
with tempfile.TemporaryDirectory(dir=pathlib.Path(sys.argv[2]).resolve().parent) as tmp:
    named = tmp + "/named.osm.pbf"
    subprocess.run(["osmium", "tags-filter", "--no-progress", "-o", named, sys.argv[1], "nwr/name", "nwr/addr:housenumber", "w/addr:interpolation", *("nwr/" + k["tag"] for k in KINDS.values())], check=True)
    members = Members()
    members.apply_file(named)
    read = Reader(members.of)
    read.apply_file(named, locations=True)
print(f"read in {time.time() - start:.0f} s: {len(read.towns)} towns and parts, {len(read.things)} things, {len(read.streets)} names of streets, {len(read.houses)} houses with a number", flush=True)

out = pathlib.Path(sys.argv[2])
out.unlink(missing_ok=True)
db = sqlite3.connect(out)
db.executescript("""pragma journal_mode=off; pragma synchronous=off; pragma page_size=4096;
create table p(id integer primary key, name text, kind int, class int, lat int, lon int, town int, cell int);
create virtual table names using fts5(name, content='', detail=none, columnsize=0, prefix='2 3', tokenize="unicode61 remove_diacritics 2");
create table words(id integer primary key, word text, n int);
create virtual table letters using fts5(word, content='', detail=none, columnsize=0, tokenize='trigram');
create table number(street integer primary key, "all" blob);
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
ways, nameless = Near(), Near()                       # by a street's words, and without its first, "Strada"
for name, parts in read.streets.items():               # a street once in each town, by its part nearest the middle
    by = {}
    for lat, lon in parts:
        by.setdefault(towns.of(lat, lon), []).append((lat, lon))
    for town, at in by.items():
        la, lo = sum(p[0] for p in at) / len(at), sum(p[1] for p in at) / len(at)
        put(name, (), 0, STREET, *min(at, key=lambda p: (p[0] - la) ** 2 + (p[1] - lo) ** 2), town)
        for place in at:
            ways.add(street_key(name), count, place)
            nameless.add(bare(street_key(name)), count, place)

# The houses, each at the street of its name that comes nearest to it; one without a street at the village it says that it is in.
settled = Near()
for i, (name, other, _, lat, lon) in enumerate(read.towns, 1):
    for one in {name, *other}:
        settled.add(tuple(words(one)), i, (lat, lon))
numbers, homeless, missing = {}, 0, {}

for said, street, place, lat, lon in [*read.houses, *interpolated(read)]:
    where = 0
    if street and (key := street_key(street)):
        where = ways.of(key, (lat, lon), 3000) or nameless.of(bare(key), (lat, lon), 1500)
        if not where:
            where = settled.of(key, (lat, lon), 5000)       # a village written as its own street
            if not where:
                missing.setdefault((street, towns.of(lat, lon)), []).append((said, lat, lon))
                continue
    elif place:
        where = settled.of(tuple(words(place)), (lat, lon), 6000)
    if not where:
        homeless += 1
        continue
    for number in counted(said):
        numbers.setdefault(where, {}).setdefault(number, (round(lat * 1e5), round(lon * 1e5)))
for (street, town), houses in missing.items():        # a street that only its houses' addresses name
    if not town or (len(houses) < 3 and street_key(street)[0] not in WAYS):
        homeless += len(houses)
        continue
    put(street, (), 0, STREET, *sorted(h[1:] for h in houses)[len(houses) // 2], town)
    for said, lat, lon in houses:
        for number in counted(said):
            numbers.setdefault(count, {}).setdefault(number, (round(lat * 1e5), round(lon * 1e5)))
for where, houses in numbers.items():
    db.execute("insert into number values(?,?)", (where, packed(houses, *db.execute("select lat, lon from p where id=?", (where,)).fetchone())))
print(f"{sum(map(len, numbers.values()))} house numbers of {len(numbers)} streets and places, {sum(len(h) for h in missing.values())} at streets that are not drawn, {homeless} at none", flush=True)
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
