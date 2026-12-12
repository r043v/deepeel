#!/bin/sh
# Build the headless VBA-RR Game Boy reference capture used by the GB/GBC desync work.
#
#   tools/vba_rr_build.sh [OUT_BINARY]
#
# It expects the vba-rerecording source in $VBA_RR_DIR (default ~/dev/vba-rerecording),
# applies tools/vba_rr_dsy.patch, and produces $OUT_BINARY (default build/vba_dsy).
# The patch is idempotent; an already patched tree is accepted.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
dir=${VBA_RR_DIR:-$HOME/dev/vba-rerecording}
out=${1:-$root/build/vba_dsy}
patch=$root/tools/vba_rr_dsy.patch

if [ ! -d "$dir/src/gb" ]; then
    echo "vba_rr_build: no vba-rerecording checkout in $dir" >&2
    echo "  git clone https://github.com/TASEmulators/vba-rerecording $dir" >&2
    exit 1
fi
if ! git -C "$dir" apply --check "$patch" 2>/dev/null; then
    if ! grep -q "dsy_capture.cpp" "$dir/src/sdl/Makefile.am" 2>/dev/null; then
        echo "vba_rr_build: $dir is neither clean nor patched" >&2
        exit 1
    fi
else
    git -C "$dir" apply "$patch"
fi

cd "$dir"
# The autotools sources predate the generated AutoBuild.h; the patch carries it, but a
# tree built from an older checkout may still need it before configure.
[ -f src/AutoBuild.h ] || { echo "vba_rr_build: src/AutoBuild.h missing" >&2; exit 1; }
mkdir -p src/obj
[ -f Makefile ] || sh configure --disable-gtk --enable-sdl --disable-profiling --disable-dev >/dev/null

flags="-g -O2 -fpermissive -DC_CORE"
make -C src/lua  CXXFLAGS="$flags" >/dev/null
make -C src/gb   CXXFLAGS="$flags" >/dev/null
make -C src/gba  CXXFLAGS="$flags" >/dev/null
make -C src/common CXXFLAGS="$flags" >/dev/null
make -C src/filters CXXFLAGS="$flags" >/dev/null 2>&1 || true

# src/common/Makefile.in predates System.cpp and SystemGlobals.cpp: compile them here.
g++ -c -o src/obj/System.o src/common/System.cpp -I src -DSDL $flags
g++ -c -o src/obj/SystemGlobals.o src/common/SystemGlobals.cpp -I src -DSDL $flags
g++ -c -o src/obj/dsy_main.o src/sdl/dsy_main.cpp -I src -DSDL $flags
g++ -c -o src/obj/dsy_capture.o src/sdl/dsy_capture.cpp -I src -DSDL $flags

objs="src/obj/GB.o src/obj/gbCheats.o src/obj/gbDis.o src/obj/gbGfx.o
src/obj/gbGlobals.o src/obj/gbMemory.o src/obj/gbPrinter.o src/obj/gbSGB.o src/obj/gbSound.o
src/obj/GBASound.o src/obj/GBAGlobals.o src/obj/System.o src/obj/SystemGlobals.o
src/obj/movie.o src/obj/Util.o src/obj/Text.o src/obj/unzip.o src/obj/memgzio.o
src/obj/lua-engine.o src/obj/dsy_main.o src/obj/dsy_capture.o"
mkdir -p "$(dirname "$out")"
# shellcheck disable=SC2086
g++ -no-pie -o "$out" $objs src/lua/libgblua.a -lz -lpng
echo "vba_rr_build: $out"
