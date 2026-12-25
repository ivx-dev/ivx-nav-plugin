#!/bin/sh
# Builds the view and the host application under a memory bound. QT, CMAKE and MAPLIBRE (its installed folder) may be given.
cd "$(dirname "$0")" && exec systemd-run --user --scope -q -p MemoryMax=8G -- sh -c '
  cmake=${CMAKE:-/bigdata/work/hvac/tools/bin/cmake}
  $cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="${QT:-/bigdata/work/qt6-host/install};${MAPLIBRE:-/bigdata/work/nav/mln-x64}" && $cmake --build build -j4'
