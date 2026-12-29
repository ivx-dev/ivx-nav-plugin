# Third-party work in this repository

## TrailCurrent Godwit (MIT)

From <https://github.com/trailcurrentoss/TrailCurrentGodwit> at `c63285a4e21ef073a00bd27c37c37ab3ef57e051`. Taken from its
`hmi/`, and changed as said:

| Here | There | Changed |
|---|---|---|
| `qml/Theme.qml` | `qml/Theme.qml` | the colours used here, unchanged; dark unless told; loads the font |
| `qml/Tile.qml`, `Num.qml`, `Keyboard.qml` | `qml/components/Card.qml`, `Num.qml`, `Keyboard.qml` | the card without its selection ring, renamed; the font named |
| `view/Icon.*` | `qml/components/Icon.qml`, `src/iconprovider.cpp` | one painted item in place of an image provider |
| `qml/Place.qml`, `Manoeuvre.qml`, `Arrival.qml`, `Search.qml` | `qml/apps/NavApp.qml` | in four files; what differs is in README.md |
| `qml/NavMap.qml` | `qml/apps/NavMap.qml` | on our own map item; no trails |
| `qml/Guide.js` | `qml/DemoData.js`, `Ring.js`, `Hmi.qml` | metres and seconds |
| `host/Drive.cpp` (`kind`, `line`, reading a route) | `src/router.cpp` | from Valhalla's answer in a file |
| `apps/NavigationPlugin/impl/Valhalla.cc` (`turn`) | `src/router.cpp` | to our model's names |
| `qml/assets/shadow*.png` | `assets/` | nothing |

MIT License

Copyright (c) 2026 TrailCurrent Open Source

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.


## In it, by others

| Files | Licence | Whose |
|---|---|---|
| `qml/assets/icons/*.svg` | MIT, `qml/assets/icons/LICENSE-ionicons` | Ionicons, © 2015-present Ionic; `navigation.svg` is ours |
| `qml/assets/fonts/Inter-*.ttf` | OFL-1.1, `qml/assets/fonts/LICENSE-inter.txt` | The Inter Project Authors |

## Used, not in this repository

| What | Licence | Where |
|---|---|---|
| MapLibre Native for Qt 4.0.0, core library alone | BSD-2-Clause | linked by the view |
| Qt 6.12 | LGPL-3.0 | linked dynamically |
| The map style: OpenMapTiles', changed by TrailCurrent Headwaters (`8227954`) and Godwit's `godwit-style.py` | BSD-3-Clause, MIT | `maps/build.sh` makes it |
| Noto Sans glyphs; Maki signs | OFL-1.1; CC0-1.0 | copied by `maps/build.sh` from Headwaters |
| Planetiler 0.11.2; Valhalla 3.9.3; osmium-tool; pyosmium | Apache-2.0; MIT; GPL-3.0; BSD-2-Clause | tools of `maps/build.sh` |
| Valhalla 3.9.3, the library | MIT | linked by the presenter; its source by `MODULE.bazel`, as all below |
| with it: date, flatbush, rapidjson, cpp-statsd-client, unordered_dense | MIT | " |
| protozero, vtzero | BSD-2-Clause; protozero's `varint.hpp` in part Apache-2.0, from Folly | " |
| the time zones (tz) | public domain | " |
| SQLite 3.53.4 | public domain | the search; linked by the presenter, by `MODULE.bazel` |
| Boost; zlib | BSL-1.0; Zlib | " |
| libcurl | curl (as MIT) | loads a map that a person asks for; linked by the presenter: the image's, and by `MODULE.bazel` in the tests, with BoringSSL (Apache-2.0) |
| gRPC with protobuf, Abseil, re2, c-ares, upb, OpenSSL; KUKSA's interface | Apache-2.0; BSD-3-Clause; Apache-2.0; BSD-3-Clause; MIT; BSD-3-Clause; Apache-2.0; Apache-2.0 | by ivx-hmi's `vehicle/link` |
| **OpenStreetMap's data**, in the tiles, the routes and the names | ODbL 1.0, © OpenStreetMap contributors | whoever passes the maps on keeps the credit and the licence |
| OpenMapTiles' schema | CC BY 4.0, © OpenMapTiles | the credit on every map |
