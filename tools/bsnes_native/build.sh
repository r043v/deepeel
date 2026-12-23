#!/bin/bash
# build.sh BSNES_SOURCE_DIR OUT_DIR : patch a copy of the lsnes rr2-beta23 bsnes v085 tree and build the harness.
# BSNES_SOURCE_DIR is `<lsnes sources>/bsnes`; it is copied, never modified.
set -e
SRC=$(realpath "$1"); OUT=$(realpath -m "${2:-build/bsnes_native}"); HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$OUT"; rm -rf "$OUT/bsnes"; cp -r "$SRC" "$OUT/bsnes"; cd "$OUT/bsnes"
patch -p1 < "$HERE/bsnes-trace.patch"
INC="-include vector -include cstdint -include cstring -include cstdlib -include cstdio -include cmath"
make -j"$(nproc)" profile=compatibility options=debugger ui=ui-libsnes platform=x compiler=gcc \
     cpp="g++ -std=gnu++11 -w -fpermissive $INC"
g++ -O2 -std=gnu++11 -w -fpermissive $INC -DDEBUGGER -DPROFILE_COMPATIBILITY -I"${DESYNC_DIR:-$HERE/../../../desync}/include" -I. \
    -o "$OUT/bsnes-native" "$HERE/harness.cpp" out/libsnes.a
echo "$OUT/bsnes-native"
