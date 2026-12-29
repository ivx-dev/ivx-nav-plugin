"""Two invented regions for maps_test, packed by maps/package.py itself: regions.py TOWN PACKAGE.py OUT
`town` is where the invented town is, in two versions; `village` is the same data under another name, a degree to the north, so that one can tell
which map is open. And the search of the town's first alone, in two versions and one of another map's, each calling the library otherwise. The tiles are a head with the bounds and noise: nobody draws them here."""
import importlib.util
import pathlib
import random
import shutil
import sqlite3
import struct
import subprocess
import sys
import tempfile

town, tool, out = map(pathlib.Path, sys.argv[1:])
for region, version, west, south, east, north, size in [
        ("town", "2026-01-01", 10.6, 59.8, 10.9, 60.0, 11 << 20), ("town", "2026-02-02", 10.6, 59.8, 10.9, 60.0, 1 << 20), ("village", "2026-01-01", 10.6, 60.8, 10.9, 61.0, 5 << 20)]:
    with tempfile.TemporaryDirectory() as t:
        folder = pathlib.Path(t) / region
        shutil.copytree(town, folder)
        (folder / "version").chmod(0o600)
        (folder / "version").write_text(f"{region} {version}\n")
        head = bytearray(127)
        head[:8] = b"PMTiles\x03"
        head[102:118] = struct.pack("<iiii", *(round(d * 1e7) for d in (west, south, east, north)))
        (folder / "tiles.pmtiles").write_bytes(head + random.Random(version + region).randbytes(size))
        for style in ("3d", "night"):
            (folder / "share/styles" / style).mkdir(parents=True)
            (folder / "share/styles" / style / "style.json").write_text('{"sources": {"o": {"url": "pmtiles://file:///MAPS/tiles.pmtiles"}}}')
        (folder / "share/fonts/Some Letters").mkdir(parents=True)
        (folder / "share/fonts/Some Letters/0-255.pbf").write_bytes(b"letters")
        subprocess.run([sys.executable, tool, "pack", folder, "-o", out, "--jobs", "1"], check=True, stdout=subprocess.DEVNULL)

for version, fits, library in [("2026-01-15", ["2026-01-01"], "New Library"), ("2026-01-20", ["2025-01-01", "2026-01-01"], "Newer Library"), ("2026-03-03", ["2026-03-01"], "No Library")]:
    with tempfile.TemporaryDirectory() as t:
        index = pathlib.Path(t) / "index.sqlite"
        shutil.copyfile(town / "search.sqlite", index)
        with sqlite3.connect(index) as db:
            db.execute("update p set name=? where name='Old Library'", (library,))
            db.execute('create table if not exists number(street integer primary key, "all" blob)')
            db.execute("insert or ignore into number values (1, x'')")
        subprocess.run([sys.executable, tool, "search", index, "--region", "town", "--version", version, "--fits", *fits, "-o", out, "--jobs", "1"], check=True, stdout=subprocess.DEVNULL)

# One that is whole by its sums, and whose index is none.
spec = importlib.util.spec_from_file_location("package", tool)
package = importlib.util.module_from_spec(spec)
sys.argv = [str(tool), "search", "-", "--region", "town", "--version", "2026-01-16", "--fits", "2025-01-01", "-o", str(out), "--jobs", "1"]
sys.modules["package"] = package          # its processes find it by its name
spec.loader.exec_module(package)
package.write(package.p.parse_args(), "town", "2026-01-16", "town-search-2026-01-16", {"version": b"town 2026-01-16\n", "fits": b"2025-01-01\n", "search.sqlite": b"no index"}, {"fits": ["2025-01-01"]})
