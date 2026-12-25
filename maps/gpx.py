"""gpx.py VALHALLA.json LAT,LON LAT,LON NAME OUT.gpx: a way as a drive to be played, one track, in Valhalla's own speeds.

A point at each bend of the road and at least every 10 m, with its time; the first at 2000-01-01T00:00:00Z, a time of nobody's. Between two points
the speed is even. At a corner of more than 40 degrees the car slows to 5 m/s and comes back, at 1.5 m/s², so that the
speeds of a drive are ones a car has. Needs pyvalhalla of the release that made the tiles."""
import datetime, json, math, sys
from xml.sax.saxutils import escape
import valhalla
from valhalla.utils import decode_polyline

config, start, end, name, out = sys.argv[1:]
places = [dict(zip(("lat", "lon"), map(float, p.split(",")))) for p in (start, end)]
router = valhalla.Actor(config)
answer = lambda r: r if isinstance(r, dict) else json.loads(r)
shape = answer(router.route({"locations": places, "costing": "auto", "directions_type": "none"}))["trip"]["legs"][0]["shape"]
edges = answer(router.trace_attributes({"encoded_polyline": shape, "costing": "auto", "shape_match": "edge_walk", "filters": {
    "attributes": ["edge.speed", "edge.begin_shape_index", "edge.end_shape_index"], "action": "include"}}))["edges"]
points = [(lat, lon) for lon, lat in decode_polyline(shape)]
flat = lambda a, b: ((b[1] - a[1]) * 111320 * math.cos(math.radians(a[0])), (b[0] - a[0]) * 111320)
limit = [50 / 3.6] * (len(points) - 1)
for e in edges:
    for i in range(e["begin_shape_index"], min(e["end_shape_index"], len(limit))):
        limit[i] = max(2.0, e["speed"] / 3.6)

# A point at least every 10 m, so that slowing has points to show in.
way, most = [points[0]], []
for i, v in enumerate(limit):
    dx, dy = flat(points[i], points[i + 1])
    parts = max(1, math.ceil(math.hypot(dx, dy) / 10))
    for k in range(1, parts + 1):
        point = tuple(points[i][c] + (points[i + 1][c] - points[i][c]) * k / parts for c in (0, 1))
        if math.hypot(*flat(way[-1], point)) > 0.5:       # no two points at one place, nor at one time
            way.append(point)
            most.append(v)
length = [math.hypot(*flat(a, b)) for a, b in zip(way, way[1:])]
speed = [0.0] + [min(a, b) for a, b in zip(most, most[1:])] + [0.0]
for i in range(1, len(way) - 1):
    a, b = flat(way[i - 1], way[i]), flat(way[i], way[i + 1])
    if abs(math.degrees(math.atan2(a[0] * b[1] - a[1] * b[0], a[0] * b[0] + a[1] * b[1]))) > 40:
        speed[i] = min(speed[i], 5.0)
for order in (range(1, len(way)), range(len(way) - 2, -1, -1)):
    for i in order:
        j = i - 1 if order.step > 0 else i + 1
        speed[i] = min(speed[i], math.sqrt(speed[j] ** 2 + 2 * 1.5 * length[min(i, j)]))
t, times = 0.0, [0.0]
for i, d in enumerate(length):
    t += d / max(0.5, (speed[i] + speed[i + 1]) / 2)
    times.append(t)
stamp = lambda s: (datetime.datetime(2000, 1, 1) + datetime.timedelta(seconds=round(s, 2))).isoformat(timespec="milliseconds") + "Z"
with open(out, "w") as f:
    f.write('<?xml version="1.0" encoding="UTF-8"?>\n<gpx version="1.1" creator="ivx-nav-plugin maps/gpx.py" xmlns="http://www.topografix.com/GPX/1/1">\n'
            '<metadata><copyright author="OpenStreetMap contributors"><license>https://opendatacommons.org/licenses/odbl/1-0/</license></copyright></metadata>\n'
            f"<trk><name>{escape(name)}</name><trkseg>\n")
    for (lat, lon), s in zip(way, times):
        f.write(f'<trkpt lat="{lat:.6f}" lon="{lon:.6f}"><time>{stamp(s)}</time></trkpt>\n')
    f.write("</trkseg></trk></gpx>\n")
print(f"{name}: {sum(length) / 1000:.1f} km, {t / 60:.1f} min, {len(way)} points, at most {max(speed) * 3.6:.0f} km/h")
