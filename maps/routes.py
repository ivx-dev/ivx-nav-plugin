"""routes.py VALHALLA.json OUT: drives through Andorra for the host application, as Valhalla answers them."""
import json, pathlib, sys
import valhalla

START = (42.5078, 1.5211)
PLACES = [("soldeu", "Soldeu", "Canillo, Andorra", 42.5764, 1.6670), ("ordino", "Ordino", "Ordino, Andorra", 42.5562, 1.5332),
          ("arinsal", "Arinsal", "La Massana, Andorra", 42.5722, 1.4843)]
router = valhalla.Actor(sys.argv[1])
for id, name, where, latitude, longitude in PLACES:
    answer = router.route({"locations": [{"lat": START[0], "lon": START[1]}, {"lat": latitude, "lon": longitude}], "costing": "auto",
                           "units": "kilometers", "directions_options": {"language": "en-US"}})
    answer = answer if isinstance(answer, dict) else json.loads(answer)
    pathlib.Path(sys.argv[2], id + ".json").write_text(json.dumps({"id": id, "name": name, "where": where, "trip": answer["trip"]}))
    print(name, answer["trip"]["summary"]["length"], "km")
