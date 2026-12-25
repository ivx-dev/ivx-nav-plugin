# The car's navigation (plugin 20, `system.navigation`)

A map and turn-by-turn guidance. In no image yet, and the two halves do not meet yet: the view is driven by a played
drive, the presenter's service by its stand-ins.

| Folder | What |
|---|---|
| `view/` | the Qt view: `Card` (Home), `Panel` (the middle, 894 or 439 by 326), `Pane` (the left pane, 455 to 1280 by 400). It draws `state`, whose names are the service's, and keeps nothing |
| `view/MapCanvas` | the map as an item of the scene: [MapLibre Native for Qt](https://github.com/maplibre/maplibre-native-qt), its core library alone (BSD-2), in the scene's own OpenGL context; no web view, no QtLocation |
| `view/Provider` | where the map comes from, and the one gate to the network |
| `host/` | the application on the build machine: a stand-in shell, an invented town, a played drive |
| `system/`, `apps/`, `proto/`, `config/` | the presenter's process, from ivx-hmi `plugins/navigation` (at `f79489f`) with its rules and its test |
| `tests/service/`, `tests/view/` | the service's rules; a finger on the views and what may leave the machine |

    ./build.sh && build/nav-host                 # --help. Space stops, L loses the position, O the whole way, F follows
    build/nav-host --width 455 --at 850 --seconds 14          # measures; --grab FILE saves the picture
    scripts/ci host; scripts/ci views            # all tests, offline

`build.sh` needs Qt 6.12 and MapLibre Native 4.0.0 (commit `399311e`, `MLN_WITH_OPENGL=ON`, `MLN_QT_WITH_LOCATION=OFF`,
`MLN_QT_WITH_WIDGETS=OFF`); `QT` and `MAPLIBRE` say where they are.

## Mapbox

The provider for the lab prototype, by the owner's decision of 25 December 2026. Before the unit goes into a vehicle or to
anybody else, the licence goes back to the owner.

- `build/nav-host --map mapbox` reads the token from `~/.config/ivx/mapbox-token` (`--token FILE`). It is never in this
  repository, and `navigation::clean` takes it out of whatever is printed. NOT TRIED YET with Mapbox itself.
- Only `https://api.mapbox.com` is reached, only for a style of Mapbox's and with a token. The library has no telemetry.
- **What leaves the car:** the addresses of the map's tiles, which say about where it is. No position itself.
- Without a map the view says which it is: no key, the provider not reached, refused, the limit reached, or no map in what came.

What the Product Terms (October 2026) ask, as read by us and not by a lawyer:

| Clause | What it asks | What is done | Held by |
|---|---|---|---|
| 1.4.1 | the logo, "© Mapbox", "© OpenStreetMap" on the map | the wordmark as it is in Mapbox's attribution guide, unaltered (`view/assets/mapbox.svg`), at the lower left, 80 by 20; the words at the lower right. The trip's line stands 28 above the edge for them | `tst_marks.qml`, at six widths |
| 1.4.1, 1.4.2 | the words link to Mapbox's and OpenStreetMap's pages | NOT DONE: the car has no browser | |
| 1.4.2 | "Improve this map", lower right | there | `tst_marks.qml` |
| 1.9 | content only from Mapbox's own addresses; no bulk download | one gate; at most 3000 requests in one run of the program | `tst_provider.qml` |
| 2.8.1 | tiles kept at most 30 days on the device | kept in memory alone, at most 50 MB | |
| 2.7.2, 2.10.1 | search results and routes kept nowhere | neither is asked for yet | |
| 2.7.1 | a result's coordinates not shown | no view shows any | |
| 2.8.3 | who does not draw with Mapbox GL JS pays by requests | counted since the program's start; the count by day comes with the presenter's providers | |
| 1.2.2 | a paid licence for non-production use in or for vehicles, no exception for a lab | the owner's decision, above | |

The card on Home has no map and so no marks.

## The service

IVX-INF 4.1's navigation domain. Browsing, a preview and guiding are apart: a preview never starts guidance; a new search
makes the answers of the one before it stale; a fix expires on its own, and with it expired guidance does not move on and no
prompt is given; a reroute is a new route revision and every prompt of the old one is gone; a prompt waits for the audio
side's focus and is checked again when it is asked for (`PromptNext`), given once; a remote display's cue expires on its own
and local guidance does not need it.

Everything the service uses is still a stand-in in its own process, offline, and it opens no network:

- the position: `Fix`, a point with its expiry (`lasts_ms`, at most a minute), as a test or a stand-in gives it. It
  reads nothing of the Vehicle Observer;
- the search: five invented places, found by their names; the answer comes with `SearchDone`, as a provider's would,
  later, and is taken only for the current question;
- the router: along the first road to the destination's longitude, then along the second ("Northway", "Southway") to
  it, with a turn between; 50 km/h for the duration; data version "stand-in 1";
- the prompt: made 200 m before a manoeuvre, lasting 10 s.

## The owner's six choices: the defaults taken until he answers (his to change)

Where the service needs an answer it takes the one of the page of choices' "what I do now" (ivx s-fd30baf8,
`steps/navigation-page.md`), and nothing here is built for only one of his possible answers:

| His choice | The default here |
|---|---|
| 1. map data and its licence | decided: Mapbox, for the lab prototype (25 December 2026) |
| 2. the provider of routes and search | decided: Mapbox; not built, the stand-ins answer |
| 3. the position | a stand-in fix as a test gives it; the exact position (IVX-VEH's exception) is not read |
| 4. what is drawn and what is said | neither: the state and the prompt are given to whoever asks, nobody asks yet |
| 5. destinations and history | none kept: a route lives while it is guided, nothing is written |
| 6. Nina's part | none: no tool of hers, no words for her model |

## Coverage and limits (VAL-IT33: "record available route coverage and provider limitations")

The test records them from the service's own answers (`RECORD VAL-IT33` in its output): five invented places,
59.9050-59.9400 N, 10.7300-10.7700 E, data version "stand-in 1". Its limits: the places are invented and only those
are found; a route is two straight legs, whatever the roads; the duration is at 50 km/h; no traffic; no map; offline
only. A real provider replaces all of it, and its coverage is recorded the same way.

A lost fix: no progress, no prompt, and no remote cue (a cue of a place it does not know it is at); with the fix back,
guidance goes on, and a prompt lost to the fix alone is made again while its manoeuvre is still ahead. A prompt that
waited for the focus past its time is gone for good (AUD-T20).

| Written by hand | What |
|---|---|
| `system/navigation/package.art` | the model. After a change: ivx-hmi's `plugins/generate` on this folder (not tried from here yet) |
| `apps/NavigationPlugin/impl/` | the process and its stand-ins |
| `tests/service/` | its test: INF-T08, INF-T09, VAL-IT33, NV-01, NV-02, NV-03 |

```sh
scripts/bazel test --lockfile_mode=error //tests/service:navigation_test
```
