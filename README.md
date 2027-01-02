# The car's navigation (plugin 20, `system.navigation`)

A map and turn-by-turn guidance: a process under Theia's supervisor and a view that IVI Core loads. In no image yet: it was put by
hand into a guest of the emulator (25 December 2026), where Core loads the view, the process reads the car's place, and a played
drive moves it. Aarch64 is not built yet.

| Folder | What |
|---|---|
| `qml/` | the view: `Card` (Home), `Panel` (the middle, 894 or 439 by 326), `Pane` (the left pane, 455 to 1280 by 400), each with IVI Core's `model`. `Service` makes of it the `state` that `Place` and `Line` draw: in a third of the screen turn by turn, wider the map |
| `apps/NavigationView/` | the view's node: the presenter's state as `qml/` reads it, and what a person asks for as its operations |
| `view/` | what the QML needs of C++, `Navigation.Items`: a library of its own beside the view's, which stays in the process when Core unloads the view |
| `view/MapCanvas` | the map as an item of the scene: [MapLibre Native for Qt](https://github.com/maplibre/maplibre-native-qt), its core library alone (BSD-2), in the scene's own OpenGL context; no web view, no QtLocation |
| `view/Files` | the one gate of the map's library: files of this unit, nothing over the network |
| `host/` | the application on the build machine: a stand-in shell, and a stand-in presenter that plays a drive |
| `maps/` | makes a region's maps on the build machine; what it makes is not in this repository |
| `cmake/plugin.cmake`, `yocto/` | the plugin for an image: the build with its SDK, and this repository's own layer with the recipe |
| `system/`, `apps/`, `proto/`, `config/` | the presenter's process, from ivx-hmi `plugins/navigation` (at `f79489f`; removed there on 26 December 2026) with its rules and its test |
| `tests/service/`, `tests/view/` | the service's rules; a finger on the views, and that they ask nothing of the network |
| `nina/`, `tests/nina/` | what Nina has of it: tools, prompt, rules ("By voice", below); and how she takes them |

    maps/build.sh                                # Romania's maps, once; maps/disk.sh makes the car's disk of them
    ./build.sh && build/nav-host                 # --help. Space stops, L loses the position, O the whole way, F follows
    scripts/on-gpu build/nav-host --seconds 14    # measures on the Intel GPU, no window
    scripts/drive; scripts/drive parked; scripts/drive turns    # counts what the map costs the drawing thread; no window
    build/nav-host --width 455 --light; build/nav-host --browse; build/nav-host --map town    # town: invented, no maps
    scripts/ci host; scripts/ci views            # all tests, offline, no window on your display

On every push and pull request GitHub runs `scripts/ci host` against one commit of ivx-hmi, `plugin.yaml`, `tests/nina/run`, and whether the generated files are as made ([the check](.github/workflows/check.yml); each run's summary names what did not run).

`build.sh` needs Qt 6.12 and MapLibre Native 4.0.0 (commit `399311e`, `MLN_WITH_OPENGL=ON`, `MLN_QT_WITH_LOCATION=OFF`,
`MLN_QT_WITH_WIDGETS=OFF`); `QT` and `MAPLIBRE` say where they are.

The views can also be built and run with the emulator image's SDK, which has the car's own Qt and MapLibre (`SDK`: where it is
installed, `SYSROOT`: `$SDK/sysroots/corei7-64-agl-linux`). Its programs run with the sysroot's loader, not the machine's; on Qt's
offscreen platform there is no OpenGL, so the map is not drawn and `tst_map.qml` fails at its start; all the rest runs (the SDK's
environment is not taken while `LD_LIBRARY_PATH` is set: unset it first):

    (. $SDK/environment-setup-corei7-64-agl-linux && cmake -S . -B build-sdk -G Ninja -DCMAKE_TOOLCHAIN_FILE=$OECORE_NATIVE_SYSROOT/usr/share/cmake/OEToolchainConfig.cmake \
        -DQt6_DIR=$SDKTARGETSYSROOT/usr/lib/cmake/Qt6 -DCMAKE_PREFIX_PATH=$SDKTARGETSYSROOT/usr && cmake --build build-sdk -j4)
    L=$SYSROOT/usr/lib; cd build-sdk && QT_QPA_PLATFORM=offscreen QT_PLUGIN_PATH=$L/plugins QML2_IMPORT_PATH=$L/qml \
        $L/ld-linux-x86-64.so.2 --library-path $L ./tst_views -input ../tests/view

## Maps

OpenStreetMap, read from files on the unit: no provider, no key, no network (the owner, 25 December 2026), but for the load of a map that a person asks for (29 December 2026). `view/Files`
lets the map's library read files of this machine and nothing else. `maps/build.sh` makes a region: the tiles
(Planetiler), the style (Headwaters', and Godwit's night), routing (Valhalla). Romania, of 24 December 2026: 458 MB of tiles, 386 MB of
routing, 22 MB of search, 102 MB of letters and styles; Cluj to Constanța, 704 km, is worked out in 0.16 s on the build machine.
"© OpenMapTiles © OpenStreetMap contributors" stands on every map, as ODbL and CC BY ask; the card on Home has no map.

### Maps by region

The panel `Maps` (`qml/Maps.qml`, the node `maps` of the plugin's own menu; without a map the page has a button to it) shows the maps on the car and those that
the server has, and loads, stops, removes and chooses. The view holds nothing: it draws `NavMaps` and sends wishes (`Maps`, `MapsLook`, `MapLoad`, `MapStop`,
`MapRemove`, `MapChoose` in `package.art`); `maps_change` in the state says when to read again.

- **Nothing is fetched before a press**: neither the list nor a map. A request of ours says nothing of the car: the address of the file, and `ivx-navigation` as who asks.
- **From the ground station's depot** (theia-depot, `docs/depot.md`). The navigation has no token of the car's and gets none: `ivx-plugind` (ivx-hmi `market/README.md`, `--assets map`)
  gives it, over a socket that is its user's alone (`Depot.hh`), the catalogue and links for ten minutes. The catalogue is nobody's signature: a wrong entry is passed over, and before anything
  of a map is loaded its small file `maps-<day>-NAME.mender` is, signed by the fleet's key, and has to say the same region, version, size, sums and file. Each try and each going on asks for a new link.
- **Until a station has a depot** the signed list goes on, as below. Once the depot has answered (`.depot.json` is there) the list counts for nothing: `Maps::depot()`, one place, which goes when every station has one.
- **The list's server** is the car's to name, `/etc/ivx/maps.json`: `{"server": "https://…", "ca": "/a/file.pem"}`, `ca` if it is not a public one; `http://` for a private address alone.
- **The list**, `maps.mender`, is a Mender artifact as the marketplace's listing, signed by the same key (`/security-zone/trust/release/release.pem` or `spare.pem`), of type
  `ivx-maps`, called `maps-20…`, with `maps.json` in it. One with a lower number than the last is refused; past `valid_until` it is shown and nothing new is loaded from it.
- **A package**, `REGION-VERSION.ivxmap`, is unpacked while it comes, so that it never needs room twice, into `/data/ivx-maps/.loading`. A break: it goes on by itself from where
  it was; after a new start of the process from the last mark (every 32 MB). Its size, its SHA-256 and each file's are looked at before the folder takes its name, in one
  step. What is broken is thrown away, and the map that was there stays. `..`, absolute names, links and devices are refused.
- **Room**: what is still to come and 1 GB for the rest of the car (`maps_free_mb`), before it starts and all the while.
- **Which map**: that of where the car is; of several there the chosen one, then the disk's. Elsewhere the chosen one, then the disk's. It stays while a way is
  looked at or guided, and is not removed meanwhile. The disk's (`/data/maps/current`) is on the car and cannot be removed.
- **The search alone**: names and house numbers newer than a map's own, for a map that is there (from 0.4.1). The panel has a row for it, "House numbers for Romania", with
  "Update", only while such a map is on the car or on its disk. It comes as a map does and is looked at as one; its index is opened too. Then it is laid beside the map, in one
  step, as `.search-REGION-VERSION`, and is used with the versions of the map that it `fits`. The map's files are not touched; where anything is wrong, the search is the one
  before. It goes with the last map that it fits. A plugin from before 0.4.1 sees neither the entry in the list (`searches`) nor the folder, and uses the map's own search.
- **The log** has a map's day and what became of it: no region, no size, no address, for they say where the car is driven.
- **The folder** `/data/ivx-maps` comes with `ivx-navigation-system`, in a bundle. Without it the panel says that the car's software must be updated first.

To make one, and the list, for a server of plain files (for the depot, theia-depot `tools/asset.py map` makes the small files of it):

```sh
maps/package.py pack /path/to/romania -o out                                          # a folder of maps/build.sh, or of the maps' disk
maps/package.py index --number 1 -o out out/romania-2026-12-24.json                   # out/maps.mender, not signed
maps/package.py search search.sqlite --region romania --version 2026-12-28 --fits 2026-12-24 -o out     # of maps/search.py; then its .json in the list
mender-artifact sign out/maps.mender -k KEY                                           # the release key, where the marketplace's listing is signed
```

Romania of 24 December 2026: 698 MB to load, 990 MB on the car; the search of 28 December for it: 16 MB, 27 MB on the car. A street that was drawn or named anew in the
days between is found and not drawn, and a way to it may end beside it.

## The look: TrailCurrent Godwit's

The screens are those of [Godwit](https://github.com/trailcurrentoss/TrailCurrentGodwit)'s `NavApp.qml` and `NavMap.qml`,
element by element (`THIRD_PARTY_LICENSES.md`). What differs:

| Difference | Why |
|---|---|
| no top and bottom bar; the margins count from the pane's edge | the shell has its own |
| manoeuvre card and search begin 104 from the side | the shell's two signs in the upper corners |
| in a third of the screen (the pane's first step, 455 or 640, and the middle's 439) a drive has no map: turn by turn, `Turns.qml`, laid out by us from its parts, larger | the owner: "if navigation is just on 1/3 screen, it's presenting turn-by-turn navigation" (25 December 2026). Before a drive the map at the car's place is there too (26 December 2026) |
| no buttons for trails and recording | a record of where the car went: not kept until the owner says so |
| no button for the voice | who speaks is not decided |
| the search's first line above both halves; under 880 wide the list, and the shell's keyboard over the lower half | the corners; no room |
| the search's field takes a real keyboard at every size, Enter the first result, Escape away; typing over a route that is looked at drops it | a bench has one |
| saved and recent places have "Delete history", and the preview a star and a bin | Godwit's are a fixed list |
| typing only when the car is known to stand; Godwit asks for the gear P | a state nobody told is not "parked" |
| "No position" in the manoeuvre card, the vehicle pale; Godwit falls back to a fixed place | guidance stands still without a position |
| no short messages ("Recentered") and no fade at the start | the shell's |
| kilometres and the 24-hour clock | the owner, and its settings offer both |
| our map item in place of MapLibre's | its settings are closed, so the gate cannot be put in; and between two positions the map moves evenly |
| the map is light or dark by the System UI's day and night (`model.mode`, `qml/Service.qml`), and the same map goes on: its place, zoom, turn and way stay. The controls over it, the way's line and the vehicle go with it, in Godwit's own colours of the day or the night (`qml/Theme.qml`, set by `qml/Service.qml`) | IVX-HMI-DAY |
| the manoeuvre card's corners are round at the bottom too | there a clip cuts them square |
| the card on Home | Godwit has none: its manoeuvre card's parts in one line |

### How often the map is drawn

A picture of the map is dear, on the car's board most of all: some 120 orders to draw, and its names, which cost MapLibre more than all the
rest. So it is drawn when something in it is seen to move, and not at the screen's beat:

- **nothing moves, nothing is drawn**: the car parked, with its position told again and again;
- **following the car**: 30 pictures a second at the most, and only when the picture has moved by half a pixel (near zoom 15, at 50 km/h, some 16 a second);
- **what the map draws for itself** (names that fade, tiles that come) while the car drives: every 0.1 s beside the movement;
- **a finger on the map, zoom, tilt, turn, the way back to the vehicle**: at every beat of the screen, as before; they are short;
- **the map stands and the car drives over it** (a hand took it away): the vehicle's dot moves, the map is not drawn.

`view/MapCanvas.cpp` has the numbers, one line each, and why no FrameAnimation is used: while one runs, Qt draws the whole screen at every beat.
An animation of anything beside the map does the same, so none may begin anew with every position. `tests/view/tst_map.qml` holds it.

`scripts/drive` plays 60 s of a drive on a screen of 60 pictures a second that nobody sees (`scripts/screen.c`) and says how many were drawn, what was asked of
OpenGL for each, and the drawing thread's processor time; `MAPS=/path/to/romania` for a map with names, `SDK=/path/to/sdk BUILD=build-sdk` for a build of the SDK's.

## The service

IVX-INF 4.1's navigation domain. Browsing, a preview and guiding are apart: a preview never starts guidance; a new search
makes the answers of the one before it stale; a fix expires on its own, and with it expired guidance does not move on and no
prompt is given; a reroute is a new route revision and every prompt of the old one is gone; a prompt waits for the audio
side's focus and is checked again when it is asked for (`PromptNext`), given once; a remote display's cue expires on its own
and local guidance does not need it.

The service is offline: it opens one connection, to the vehicle's Databroker where one is named, and no other:

- **the ways: Valhalla 3.9.3 in the process** (`impl/Valhalla.cc`), of the bundle's tiles (`maps` in `config/navigation.json`).
  Built from its source by Bazel (`third_party/valhalla/`) without its HTTP client and its server. It works on a thread
  of its own (`impl/Worker.hh`): the service goes on answering (`planning`), what is guided stays until the new way is
  there, and of several asked for the last alone counts. Without maps it says `NAV_NO_ROUTING`; it never invents a way.
  Its log is off, for it would have positions;
- the line on the map: `Route`, in parts of 4 kB, read once for each `preview` number;
- **the position: the car's**, read by this process alone from the KUKSA Databroker (ivx-hmi's `vehicle/link`, told by its
  environment `IVX_VEHICLE_BROKER…`): latitude, longitude, heading, speed and the receiver's kind of fix, looked at five
  times a second. `FixType` `NONE`, or three seconds without a publication: the fix is lost. Its age is reckoned from when
  it arrived, never from the signal's own `Timestamp`. It is in no log and goes to nobody but this plugin's view. Where no
  Databroker is named: a stand-in, `Fix`, a point with its expiry, for tests; where one is named `Fix` is refused;
- **its log** (Theia's, tag `navigation_plugin`): each change of the phase, by its name alone (`NAV_GUIDING`), and of a map that a person loads: begun,
  goes on, waits, stopped, done, failed and why, removed, by the region's id, its version and size. Never a place, an address, a street, a destination or a position;
- whether the car is parked (`parked` in the state): where a Databroker is named, Theia's State Management's word, asked twice a second through
  ivx-hmi's `vehicle/state` as IVI Core asks it, one judge for the whole car. No answer, and a state that says nothing of the car, is not parked. Where none is
  named: a stand-in, `Car`, with its expiry, for tests; where one is named `Car` is refused. The view does not go by it: whether typing is
  allowed is IVI Core's word (`model.typing`), which asks the same judge;
- **the search: an index of our own** (`impl/Search.cc`), the bundle's `search.sqlite`, made by `maps/search.py`: towns, streets,
  and things with a name or of a kind (`maps/kinds.json`: "Tankstelle", "benzinărie ploiești"). Words may be begun only,
  without accents, in another language that OpenStreetMap has, or with a slip or two. The near place comes before the far one of the
  same word ("victoriei" is Calea Victoriei here before a Victoriei elsewhere); a town is found from afar; a street stands once in its town.
  Castles and hospitals of several outlines too, by a place on one of them. House numbers it does not look at: they are for what is said ("By voice"). What is looked for is kept nowhere;
- **beside the way**: 50 m from it for three seconds, and a new one is worked out by itself, once for every 50 m driven; until it is
  there nothing is said of the old one. It begins where the car is heading, not with a turn back;
- **the left window is navigation's** (`priority: 1` in `plugin.yaml`, ivx-docs HMI 20.11d): no opening takes it from there, a film or
  the radio goes on in the middle. IVI Core knows the key from ivx-hmi 94528ba on; an older one refuses the plugin;
- **after a crash, and when the process is started anew,** guidance goes on with the next fix, to where it was guiding (`goes-on` in
  the plugin's `run` folder, gone with the car's start); after an orderly end for two minutes, not when it is turned on again later. If that is what ends the process, the next one begins with nothing (ivx-hmi `plugins/common/Kept.h`);
- **a way to look at while another is guided**: `offer` in the state, with `Start`, or `Drop`, which leaves the guidance alone;
- for tests alone (`stand_ins`): five invented places, whose answer comes with `SearchDone`;
- the prompt: made 200 m before a manoeuvre, lasting 10 s.

**Everything is on the unit, and Romania is the one region there is so far** (the owner, 25 December 2026). The map's
picture over the network, with a cache, stays open for what lies outside; the gate (`view/Files.cpp`) would then
let one named host through. Routes and search stay on the unit in any case: the exact from and to never leave the car.

## By voice

A person says where to go, and the car goes there: no typing, no list to press (the owner, 29 December 2026). One call of Nina's (`Go`, `NavigationSpeech` in
`package.art`) finds the place, chooses, works out the way and starts; or it says what to ask, in one short question with three choices at the most, and the
answer ends it. On the screen the preview and the start stay apart; what a person says to her is their word for both.

| Her tool | What |
|---|---|
| `navigation_go` | a town, an address in its parts or whole, a sight, a shop, a kind of place near the car or near the destination, a saved name, "the last one", one of the choices |
| `navigation_now` | where to, how far and how long still, when it arrives, the next turn; the saved names |
| `navigation_near` | how far the car is from a place, in a straight line, and whether it is there: in the town (1.5 km), or 300 m from anything else. It guides nowhere, and is asked again and again: with it Nina notices that a place is reached, for a wish that waits for it |
| `navigation_stop`, `navigation_save`, `navigation_forget` | the guidance ends; a place under a name (an address, `here`, or where it is guiding to); one forgotten |

- **`say`** in the answer is what she tells: "To Strada Victoriei 14, Turda: 45 kilometres, about 40 minutes, there at 19:40.", always with the place's name as the map
  has it, so that a wrong one is heard. It waits 1.5 s for the search and the way together; what takes longer comes by the state (`go`: `NAV_GO_LOOKING`, then what became of it).
- **Which of two towns of a name** is said with a street in one of them: "There is another Petrești; this one is near Sebeș, 259 kilometres from here." Of a city with a small
  namesake only when the house is not on the map. A village has the town that it is near after its name.
- **What another destination replaces is said** ("Instead of Sibiu: To …"). A stop on the way is not there yet, and she says so. A finger on the screen comes before what she is still looking for.
- **Her rules** (`nina/rules/navigation.llp`): no map, no position: said before anything is sent, with what helps. Each deed is a person's only (`persons` in `port.llp`).
- **What goes to her model**: names of places, distances, times, the saved names. Never where the car is, in no field and in no question; nothing of it all is in a log.
- **Saved names** are in `names` beside `places`, in the plugin's own folder: a plugin from before 0.4.0 reads `places` as it always did. "Acasă", "zuhause" and "my home"
  are "home". What is deleted on the screen is forgotten for her too.

### What is clear

`impl/Where.cc` decides; `tests/service/where_test.cc` has a sentence for each line. It never takes another town than the one that was said without a word.

| Said | Clear, and it goes there | Else |
|---|---|---|
| a town | the best is 1.5 before the next, in a cost of its size (a city 0, a town 1.5, a village 4), how it is called (just so 0, another language 1, the beginning alone 1 to 2) and how far it is (0.7 for each doubling) | which one? Also where a small place is called just so and a large one only begins so: Baia, or Baia Mare |
| a town as it is misheard | only when none is called so. Letters that sound alike are one (sh, ș, s; k, c; w, v; tz, ț, t; Russian ones); a wrong vowel is half a slip; a city two slips at the most, a town 1.5, a village half a one | which one, or that there is none |
| a street and a town | one street of the name in that town itself, not in the one beside it; another first word ("Calea" for "Strada") only where the said one is not there | which one? Of one in the town beside it, or that only sounds so by more than an eighth of a word: "Do you mean …?" Also where several towns have the name and the only one with such a street has not the house |
| a street alone | the one in the town that the car is in; else the only one on the map; else one within 10 km when the next is three times as far | in up to three towns: which one? In more: "Which town?" |
| a kind ("fuel") | the nearest, to the car, the destination or the town that was said | |
| a thing's name | the first of the search's order when the next is 1.5 behind, or it is called just so | which one? |
| a house number | that house; else the nearest number of the street up to 30 away, the same side first; else the street. **She says which** | |

### House numbers

`maps/search.py` puts them into a table of their own, `number`: OpenStreetMap's `addr:housenumber` of points, buildings and outlines, with the way between two of them
(`addr:interpolation`), at the nearest street of the address's name, or at the village where the houses are counted without streets. A plugin from before 0.4.0 does
not look at the table, and this one goes to the street, and says so, with a map that has none. A map that is there gets them with "Update" ("The search alone", above).

Romania of 28 December 2026: 1,023,272 numbers on 43,506 streets and villages, in 3,915 of the 16,886 cities, towns and villages (132 of 133 cities, 271 of 320 towns,
3,488 of 16,433 villages); the index is 27.0 MB with them. Of 2000 addresses drawn from the extract itself, said as street, number and town from București: 86.6 % went
straight to the house (87.8 % to the right place, with the nearest number), 7.4 % ended in a question, 3.1 % were not found and that was said; the rest went to the right
street and said that the number is not on the map, a few to its other end. That says how a known address is found, not how many of the country's houses are known.

The tiles have house numbers too (the layer `housenumber`), without their streets. Taking the nearest named street for each would be wrong for 14.5 of 100
(290 of 2000 addresses of the extract, which say their street): not used.

`Place` (id to name, town, distance) is a clean read for whoever has an id of the state, of the results, the kept places or a trip's choices, and wants to say what it is.

After a change of `nina/` or of the messages: `scripts/bazel build //:navigation.tar && tests/nina/run --write bazel-bin/navigation.tar`, and commit `nina/rules/build`.

## The owner's six choices: the defaults taken until he answers (his to change)

Where the service needs an answer it takes the one of the page of choices' "what I do now" (ivx s-fd30baf8,
`steps/navigation-page.md`), and nothing here is built for only one of his possible answers:

| His choice | The default here |
|---|---|
| 1. map data and its licence | decided: OpenStreetMap on the unit (25 December 2026); the region is Romania, kilometres |
| 2. the provider of routes and search | Valhalla for routes, an index of our own for the search, on the unit |
| 3. the position | the car's exact position, read by this process alone, kept no longer than guidance needs |
| 4. what is drawn and what is said | neither: the state and the prompt are given to whoever asks, nobody asks yet |
| 5. destinations and history | decided: kept (25 December 2026). Twelve saved places and the last twelve destinations, in the plugin's own folder on the unit (`impl/Places.cc`); each can be deleted, and the history at once. No time beside them, no track of where the car went, nothing of them in a log. They are the car's, not one profile's |
| 6. Nina's part | decided: she goes there by herself when she is asked (29 December 2026; "By voice", above). Destinations, search results and kept places may go into her model, the car's position never (25 December 2026) |

## Coverage and limits (VAL-IT33: "record available route coverage and provider limitations")

With Valhalla: the coverage is the bundle's, named in `data_version`; no traffic. Of the stand-ins (`stand_ins`, for
tests alone) the test records them from the service's own answers (`RECORD VAL-IT33` in its output): five invented places,
59.9050-59.9400 N, 10.7300-10.7700 E, data version "stand-in 1". Its limits: the places are invented and only those
are found; a route is two straight legs, whatever the roads; the duration is at 50 km/h; offline only.

A lost fix: no progress, no prompt, and no remote cue (a cue of a place it does not know it is at); with the fix back,
guidance goes on, and a prompt lost to the fix alone is made again while its manoeuvre is still ahead. A prompt that
waited for the focus past its time is gone for good (AUD-T20).

| Written by hand | What |
|---|---|
| `system/navigation/package.art` | the model. After a change: `scripts/generate`, with checkouts of ivx-hmi and Theia |
| `apps/NavigationPlugin/impl/` | the process, its router, its stand-ins |
| `tests/service/navigation_test.cc` | of the stand-ins: INF-T08, INF-T09, VAL-IT33, NV-01, NV-02, NV-03, NV-04 |
| `tests/service/routing_test.cc` | of Valhalla, RT-01 to RT-11, on an invented town (`town.py`, `town/`) |
| `tests/service/where_test.cc`, `spoken_test.cc` | of what is said: WH-01, what is meant or asked; SP-01 to SP-03, the calls that Nina makes, against the process. On an invented land (`land.py`, `land/`) |
| `tests/nina/` | her port and her director with `nina/`, the process played |
| `tests/service/position_test.cc` | PO-01 to PO-11: with the Databroker itself and a car that is played (`vss.json`; `key.pub` is ivx-hmi's test key), and Theia's State Management, told how the car is as the Vehicle Observer tells it |
| `tests/service/package_test.cc`, `maps_test.cc` | PK-01 to PK-04, MP-01 to MP-14: a region's package, and the maps by region with a server on this machine (`regions.py`: two invented ones) |
| `tests/service/way.cc` | one way on a bundle: its time and memory, for measuring |
| `tests/service/look.cc`, `said.cc`, `go.cc` | names looked for in a bundle, what is meant of what is said, and what becomes of Nina's calls in the process, for measuring |
| `tests/service/neutral.py` | takes the maker's name out of the heads of the test maps' tiles |
| `maps/package.py` | a region's package and the list of maps, for the server |
| `maps/gpx.py` | a way written as a drive (GPX with times), for the emulator's simulator to play |

## Its package

What the image's recipe makes of it as `ivx-plugin-navigation` (the plugin's own places; not `ivx-navigation-system`, which a bundle
brings), made with the [ivx-sdk](https://github.com/ivx-dev/ivx-sdk) that belongs to the car's software, and not signed: the fleet's
release key signs it when it is published to its depot. `NAV_SOURCES` is the folder of the nine sources named in
`cmake/plugin.cmake`, at the versions `MODULE.bazel` pins (Bazel's own fetch of them will do). All folders are whole paths:

```sh
packaging/package.sh SDK/environment-setup-corei7-64-agl-linux "$PWD" /path/to/ivx-hmi /path/to/build \
    navigation VERSION corei7_64 x86_64 "$(cat packaging/needs)" /path/to/out \
    -DNAV_SOURCES=/path/to/nav-sources "-DIVX_NAVIGATION_VEHICLE=$(cat packaging/vehicle)" \
    --scope="$PWD/yocto/recipes-ivx/ivx-plugin-navigation/files/ivx-navigation.scope"
```

For the Raspberry Pi 4: `environment-setup-aarch64-agl-linux` and `aarch64 aarch64`. `VERSION` is `plugin.yaml`'s. ivx-hmi is the
commit that `MODULE.bazel` names, and it must have `vehicle/link`'s search for Protobuf's own files (`d744caa` or later).
`packaging/needs` is what the car must have, by the image's package names; `packaging/vehicle` is the recipe's
`IVX_NAVIGATION_VEHICLE`; `--scope` gives the package its rights, the same word as the image's (`ivx-plugin-rights(navigation.…)`).

## In an image

`yocto/` is a layer with one recipe, `ivx-plugin-navigation`. The image names it, and the commits `SRCREV_own` (this repository) and
`SRCREV_hmi` (the image's own of ivx-hmi: Core refuses a view of another interface). This repository is private, so only an image made
on a machine that has it can. `yocto/README.md` is the handoff for who
builds the image. The recipe brings no maps: `maps/disk.sh` makes a file system of them, labelled `ivx-maps`, and
`data-maps.mount` mounts that read only on `/data/maps`. Without it, and with none loaded, the plugin says that there are none.

Its rights on the vehicle are the five signals of `ivx-navigation.scope`, to read. Its limit is that of its memory group
(`system.memory_mb`). ivx-hmi's 1 GiB of `mem_limit_bytes` is lifted by `cmake/plugin.cmake`: it counts addresses, Valhalla maps the
whole file of routing tiles, and with less it ends the process at the first route.

```sh
scripts/bazel test --lockfile_mode=error //tests/service:all
```
