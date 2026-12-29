#!/usr/bin/env python3
"""A region's package and the list of maps, for the server that a car's navigation loads maps from (README.md, "Maps by region").

    maps/package.py pack FOLDER -o OUT [--name NAME]
        FOLDER: what maps/build.sh made, or a map as a car has it -> OUT/REGION-VERSION.ivxmap, and OUT/REGION-VERSION.json, what the list says of it
    maps/package.py index --number N [--days N] [--url-base URL] [--host HOST]... [--had maps.json] -o OUT ENTRY.json...
        -> OUT/maps.json, and OUT/maps.mender, NOT SIGNED: the release key signs it, as the marketplace's listing (mender-artifact sign).
        --number: above the last one's; a car takes no lower. --days: when it ends, a year if not said. --had: the list until now, whose other regions stay.
        --url-base: https://, each package is there, else beside the list. --host: where that address may send the car on to.

The server has maps.mender and the packages; it should answer a request for a part (Range), or a load that was broken off begins anew.
A package is an ordinary .tar.gz (`tar tzf` reads it) cut in blocks, each a gzip member of its own, so that a car unpacks it while it comes and goes on from
any block. Two runs make the same bytes with one zlib. Needs mender-artifact on PATH or in MENDER_ARTIFACT for `index`; the network never.
"""
import argparse
import datetime
import hashlib
import io
import json
import multiprocessing
import os
import pathlib
import re
import subprocess
import sys
import tarfile
import urllib.parse
import zlib

BLOCK = 4 << 20
CREDIT = "© OpenMapTiles © OpenStreetMap contributors"
WANTED = ["version", "tiles.pmtiles", "search.sqlite", "valhalla/valhalla.json", "valhalla/valhalla_tiles.tar", "share/styles/3d/style.json", "share/styles/night/style.json"]


def sum_of(path):
    s = hashlib.sha256()
    with open(path, "rb") as f:
        while piece := f.read(1 << 20):
            s.update(piece)
    return s.hexdigest()


def packed(block):
    z = zlib.compressobj(6, zlib.DEFLATED, 31)      # a gzip member: without a name, and without a time
    return z.compress(block) + z.flush()


def member(name, size):
    m = tarfile.TarInfo(name)
    m.size, m.mode = size, 0o644
    return m.tobuf(tarfile.USTAR_FORMAT)            # refuses a name that is too long: a car reads no other form


def text_of(name, path):
    """A file as the package has it: without the places of the machine that made it. None: as it is."""
    if name == "valhalla/valhalla.json":            # the car says itself where its tiles are (Valhalla.cc)
        return re.sub(r'"/[^"]*/valhalla/', '"/MAPS/valhalla/', path.read_text()).encode()
    if name.startswith("share/styles/") and name.endswith("/style.json"):
        wrong = [w for w in re.findall(r'file:///[^"{]*', path.read_text()) if not w.startswith("file:///MAPS/")]
        if wrong:
            sys.exit(f"{path} names a place of this machine: {wrong[0]}")
    return None


def files(folder):
    """What of FOLDER a car needs, by name: not the logs, the drives and the loose tiles that maps/build.sh leaves there."""
    all_ = {n: folder / n for n in WANTED[:5]}
    for path in sorted((folder / "share").rglob("*")):
        if path.is_dir():
            if path.is_symlink():                   # maps/build.sh links the letters
                all_.update({str(p.relative_to(folder)): p for p in sorted(path.rglob("*")) if p.is_file()})
        else:
            all_[str(path.relative_to(folder))] = path
    for n in WANTED:
        if not (folder / n).is_file():
            sys.exit(f"{folder} has no {n}")
    return dict(sorted(all_.items(), key=lambda one: (one[1].stat().st_size > BLOCK, one[0])))     # the large ones last


def stream(folder, sums):
    """The tar, piece by piece."""
    def one(name, data=None, path=None):
        size = len(data) if data is not None else path.stat().st_size
        yield member(name, size)
        sum_, had = hashlib.sha256(), 0
        with io.BytesIO(data) if data is not None else open(path, "rb") as f:
            while piece := f.read(1 << 20):
                sum_.update(piece)
                had += len(piece)
                yield piece
        if had != size:
            sys.exit(f"{path} changed meanwhile")
        yield bytes(-size % 512)
        sums[name] = (sum_.hexdigest(), size)
    for name, path in files(folder).items():
        yield from one(name, text_of(name, path), path)
    yield from one("SHA256SUMS", "".join(f"{s}  ./{n}\n" for n, (s, _) in sorted(sums.items())).encode())
    yield bytes(1024)


def blocks(pieces):
    had = bytearray()
    for piece in pieces:
        had += piece
        while len(had) >= BLOCK:
            yield bytes(had[:BLOCK])
            del had[:BLOCK]
    if had:
        yield bytes(had)


def pack(a):
    region, version = (a.folder / "version").read_text().split()
    if not re.fullmatch(r"[a-z][a-z0-9_]*(-[a-z0-9_]+)*", region) or len(region) > 31 or not re.fullmatch(r"[0-9][0-9A-Za-z.-]{0,22}", version):
        sys.exit(f"{a.folder}/version: '{region} {version}' is no region and version")
    out, sums, sha, size = a.o / f"{region}-{version}.ivxmap", {}, hashlib.sha256(), 0
    a.o.mkdir(parents=True, exist_ok=True)
    part = out.with_suffix(".part")
    with multiprocessing.Pool(a.jobs) as pool, open(part, "wb") as f:
        for done in pool.imap(packed, blocks(stream(a.folder, sums))):
            f.write(done)
            sha.update(done)
            size += len(done)
    part.rename(out)
    entry = {"region": region, "name": a.name or region.capitalize(), "version": version, "size": size, "unpacked": sum(s for _, s in sums.values()),
             "sha256": sha.hexdigest(), "file": out.name, "attribution": a.attribution}
    out.with_suffix(".json").write_text(json.dumps(entry, indent=1, ensure_ascii=False) + "\n")
    print(f"{out}: {size} bytes, {entry['unpacked']} on the car in {len(sums)} files\nsha256 {sha.hexdigest()}")


def index(a):
    had = json.loads(a.had.read_text()) if a.had else {"number": 0, "maps": []}
    if a.number <= had["number"]:
        sys.exit(f"the number has to be above {had['number']}")
    maps = {m["region"]: m for m in had["maps"]}
    for path in a.entries:
        entry = json.loads(path.read_text())
        package = path.with_suffix(".ivxmap")
        if package.stat().st_size != entry["size"] or sum_of(package) != entry["sha256"]:
            sys.exit(f"{package} is not what {path} says")
        if a.url_base:
            if urllib.parse.urlsplit(a.url_base).scheme != "https":
                sys.exit("--url-base is https://")
            entry["url"] = a.url_base.rstrip("/") + "/" + urllib.parse.quote(entry["file"])
        maps[entry["region"]] = entry
    ends = datetime.datetime.now(datetime.timezone.utc).date() + datetime.timedelta(days=a.days)
    a.o.mkdir(parents=True, exist_ok=True)
    listed = a.o / "maps.json"
    listed.write_text(json.dumps({"schema": 1, "number": a.number, "valid_until": str(ends), "hosts": a.host, "maps": sorted(maps.values(), key=lambda m: m["name"])}, indent=1, ensure_ascii=False) + "\n")
    name = "maps-" + datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d%H%M%S")
    subprocess.run([os.environ.get("MENDER_ARTIFACT", "mender-artifact"), "write", "module-image", "-T", "ivx-maps", "-n", name, "--compatible-types", "ivx",
                    "-o", str(a.o / "maps.mender"), "-f", str(listed)], check=True, stdout=subprocess.DEVNULL)
    print(f"{listed}: {len(maps)} maps, number {a.number}, until {ends}\n{a.o / 'maps.mender'}: not signed yet")


p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
sub = p.add_subparsers(required=True)
one = sub.add_parser("pack")
one.add_argument("folder", type=pathlib.Path)
one.add_argument("--name")
one.add_argument("--attribution", default=CREDIT)
one.add_argument("--jobs", type=int, default=4)
one.set_defaults(do=pack)
all_ = sub.add_parser("index")
all_.add_argument("entries", type=pathlib.Path, nargs="+")
all_.add_argument("--number", type=int, required=True)
all_.add_argument("--days", type=int, default=365)
all_.add_argument("--url-base")
all_.add_argument("--host", action="append", default=[])
all_.add_argument("--had", type=pathlib.Path)
all_.set_defaults(do=index)
for s in (one, all_):
    s.add_argument("-o", type=pathlib.Path, required=True)
if __name__ == "__main__":
    a = p.parse_args()
    a.do(a)
