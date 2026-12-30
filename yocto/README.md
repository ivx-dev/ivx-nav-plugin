# Navigation in an image: the handoff

For who builds the image. The plugin is `ivx-plugin-navigation`; what the last two rows below name is
`ivx-navigation-system`, which a bundle brings and the marketplace never does. The maps are a disk beside the image and never in it.
The owner's rulings of 25 December 2026: navigation is on in every image; Romania is the only map; destinations and history are kept.

## State: what was seen, and what was not

| | |
|---|---|
| the same CMake with the image's SDK, against ivx-hmi `4f906d4` | built, x86_64 |
| the result copied into a running guest of image `20261225134756` | IVI Core loads the view, the supervisor starts the process, map, search, route and guidance work |
| this recipe in BitBake | **never parsed, never built** |
| aarch64, the board, a unit's own disk | never tried |
| the package installed by an image, its unit and its token made at the image's own first start | not seen: in the guest both were put there by hand |

## What to do

1. Add this folder (`yocto/`) to the layers of the build. The repository is private: name the layer in the local configuration, not in a public one.
2. Set, in the local configuration:

       IMAGE_INSTALL:append = " ivx-plugin-navigation"
       SRCREV_own:pn-ivx-plugin-navigation = "<commit of this repository: the one named on the subject>"
       SRCREV_hmi:pn-ivx-plugin-navigation = "<the image's own commit of ivx-hmi>"
       # without access to the private repository, a clone on this machine:
       IVX_NAVIGATION_GIT = "/path/to/ivx-nav-plugin"
       IVX_NAVIGATION_PROTOCOL = "file"

   `SRCREV_hmi` must be the image's: Core refuses a view of another interface, and the package asks for exactly that base
   (`inherit ivx-plugin`, meta-ivx `740966e` or later).
3. The build fetches nine more sources by Git (Valhalla and what it needs, at the commits of `MODULE.bazel`: change both together), then compiles Valhalla: the
   longest part. It needs `theia-node`, `maplibre-native-qt`, gRPC, Protobuf, Boost, SQLite of the image.
4. Give the guest the maps as a second disk, read only. One is made:

       /bigdata/work/nav/bundle/ivx-maps.img      # Romania, 1.1 GB; anew: maps/build.sh, then maps/disk.sh FOLDER OUT.img
       -drive file=.../maps.img,format=raw,if=virtio,readonly=on

   It is found by its label, `ivx-maps`, whatever the device. In the car: a partition of the SSD with that label.

## What the package brings

| Path | What |
|---|---|
| `/usr/share/ivx/plugins/navigation/` | `plugin.yaml`, the view and its library of items |
| `/usr/libexec/ivx/navigation/` | the process and its configuration (`maps`: `/data/maps/current`) |
| `/usr/lib/theia/tree.d/ivx-navigation.json` | the supervisor starts it; its limit is 512 MB of its memory group |
| `/usr/lib/tmpfiles.d/ivx-plugin-navigation.conf` | its own folders: `/var/lib/ivx-plugin-state/navigation`, for the kept destinations, and `/run/ivx-plugins/navigation`, for going on after a crash |
| `/etc/ivx/vehicle/ivx-navigation.scope` | five signals to read; the image makes `ivx-navigation.token` of it. The token is a secret |
| `/usr/lib/tmpfiles.d/ivx-navigation-maps.conf` | of `ivx-navigation-system`: `/data/ivx-maps`, for the maps that a person loads; the navigation's, and the System UI reads it. The package itself needs nothing of it: without it the panel says that the car's software comes first |
| `ivx-navigation-maps.socket`, `ivx-navigation-maps@.service` | of `ivx-navigation-system`: `/run/ivx-navigation-maps.sock`, the navigation's user's alone (0600). Behind it the System UI's `ivx-plugind --assets map` gives what the ground station's depot has of maps, and links to them; the navigation gets no token. Enabled. Without them, or with an older System UI, the signed list goes on |
| `/etc/ivx/maps.json` | **not brought**, and needed only while the station has no depot: the image or the configuration names the server of the maps, `{"server": "https://…", "ca": "/a/file.pem"}` (`ca` is optional; `http://` for a private address alone). Without it the panel says that the car has no address for maps |
| `data-maps.mount`, `90-ivx-maps.rules` | the disk `ivx-maps` on `/data/maps`, read only; wanted by the disk itself, so that without one nothing waits |

`mem_limit_bytes` in the tree file is 16 GiB on purpose: it counts addresses, and Valhalla maps its whole file of tiles. With ivx-hmi's
usual 1 GiB the process may be ended at a route. The bound that counts is the memory group's.

## Is it right? In this order

1. The package's files are those of the table; no error of `do_package_qa`.
2. Without the maps' disk: the image starts, Home has the tab "Navigation", the page says "No maps installed", and its button leads to the panel of the maps.
3. With it: `systemctl is-active data-maps.mount`; `ls /data/maps/current/`; the page, made wide, shows Romania.
4. `journalctl -b | grep navigation_plugin`: "IVI Core knows this plugin now" and "Databroker …: reading 5 of 5". Fewer: the token.
5. `ls -ld /var/lib/ivx-plugin-state/navigation`: of `theia`, 0750.
6. Parked: "Where to?", type `bartolomeu`; four results in Brașov. Then a played drive:
   `./demo car gpx /bigdata/work/nav/drives/brasov.gpx` (ivx `integration/emu`; made up, 5.3 km, 8 minutes). The keyboard goes, the
   results stay; tap the first, Start: turns and the map follow. About 75 MB resident.
7. End the process (`kill -9`) while it guides: it is back within seconds and goes on guiding. The destination is in the list.
8. No place in the journal: the drive's own places, to three figures, and what was searched. On this machine:

   ```sh
   places=$( (grep -oE '(lat|lon)="[0-9]+\.[0-9]{3}' brasov.gpx | cut -d'"' -f2 | sed 's/\./\\./'; echo bartolomeu) | sort -u | paste -sd'|')
   ssh ... 'journalctl -b -o cat; cat /tmp/theia/*' | grep -iP "(?<![0-9:])($places)"
   ```

   shows nothing. (`45\.6` alone also counts times of day, 16:14:45.651.) A line that is shown is read: a place, or a number that is none.

## What may go wrong

| Seen | Then |
|---|---|
| Core lists the plugin and shows no view | `SRCREV_hmi` is not the image's; Core says so in its log |
| the supervisor does not start it | its tree file may be written by its owner alone (0644, root) |
| "No position" while the car drives | the token, or `FixType` is `NONE` |
| `LIC_FILES_CHKSUM` | `THIRD_PARTY_LICENSES.md` was changed and the recipe was not: tell nav |
| the map is black, the rest works | the disk is of another region: `cat /data/maps/current/version` |

Known gaps of the plugin itself are in the main README and on subject s-b0fe1d2c. A fault of the plugin: to nav, with the log.
