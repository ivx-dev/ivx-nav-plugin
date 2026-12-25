"""routes.py VALHALLA.json OUT: drives about Brasov for the host application, as Valhalla answers them."""
import json, pathlib, sys
import valhalla

START = (45.6427, 25.5887)
PLACES = [("bran", "Castelul Bran", "Bran", 45.5150, 25.3672), ("poiana", "Poiana Brașov", "Brașov", 45.5955, 25.5537),
          ("bartolomeu", "Bartolomeu", "Brașov", 45.6597, 25.5700)]
router = valhalla.Actor(sys.argv[1])
for id, name, where, latitude, longitude in PLACES:
    answer = router.route({"locations": [{"lat": START[0], "lon": START[1]}, {"lat": latitude, "lon": longitude}], "costing": "auto",
                           "units": "kilometers", "directions_options": {"language": "en-US"}})
    answer = answer if isinstance(answer, dict) else json.loads(answer)
    pathlib.Path(sys.argv[2], id + ".json").write_text(json.dumps({"id": id, "name": name, "where": where, "trip": answer["trip"]}))
    print(name, answer["trip"]["summary"]["length"], "km")
