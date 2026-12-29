"""Two invented regions for maps_test, packed by maps/package.py itself: regions.py TOWN PACKAGE.py OUT
`town` is where the invented town is, in two versions; `village` is the same data under another name, a degree to the north, so that one can tell
which map is open. The tiles are a head with the bounds and noise: nobody draws them here."""
import pathlib
import random
import shutil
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
