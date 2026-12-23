#!/bin/bash
# Build the snes9x 1.43 (rr fork) desync capture harness.
#
#   build_snes9x_ref.sh <snes9x-rr source dir> <output binary>
#
# Native 32-bit Linux build (the i386 ASM CPU core, required for movie sync
# per the fork's Makefile.mingw, is 32-bit x86 assembly). Headless: replays
# an SMV movie and writes a DSY2 state stream; no display, no sound device,
# no Lua engine.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$1"
OUT="$2"
: "${SRC:?usage: $0 <source dir> <output binary>}" "${OUT:?}"

OUT="$(realpath -m "$OUT")"
cd "$SRC"

CCC="g++ -m32"
CC="gcc -m32"
DEFS="-DZLIB -DVAR_CYCLES -DCPU_SHUTDOWN -DSPC700_SHUTDOWN -DSDD1_DECOMP \
-DHAVE_STRINGS_H -DHAVE_STDINT_H -DNEW_COLOUR_BLENDING -DCORRECT_VRAM_READS \
-DJP_FIX -DZSNES_FX -DEXECUTE_SUPERFX_PER_LINE -DZSNES_C4 -DSPC700_C \
-DMMX -DUNZIP_SUPPORT -DJMA_SUPPORT -DDEEPEEL_NO_XAUDIO2"
INC="-I. -Ii386 -Iunzip"
OPT="-O2 -march=pentium -fomit-frame-pointer -fno-exceptions -Wno-unused-parameter -Wno-narrowing -fpermissive"

# offsets.h feeds the ASM core struct offsets; regenerate natively.
if [ ! -f i386/offsets.h ]; then
    $CCC $INC $DEFS $OPT -o offsets-capture offsets.cpp
    ./offsets-capture > i386/offsets.h
fi

nasmo() { nasm -dZSNES_FX=1 -dZSNES_C4=1 -f elf32 -i . -i i386 -o "$2" "$1"; }

mkdir -p build-capture build-capture/unzip build-capture/jma
o() { # compile one C++ source
    [ -f "build-capture/$1.o" ] || $CCC $INC $DEFS $OPT -c "$1.cpp" -o "build-capture/$1.o"
}
c() { # compile one C source
    [ -f "build-capture/$1.o" ] || $CC $INC $DEFS $OPT -c "$1.c" -o "build-capture/$1.o"
}

# ASM CPU core (offsets.h + gas), ZSNES SuperFX/C4, SPC, KREED filters.
S() { # gas one .S file
    [ -f "build-capture/$1.o" ] || $CC $INC $DEFS $OPT -x assembler-with-cpp -c "i386/$1.S" -o "build-capture/$1.o"
}
for f in cpuops cpuexec; do
    kind=cpu
    if [ "$f" = cpuops ]; then kind=cpuops; fi
    python3 "$HERE/instrument.py" "i386/$f.S" "build-capture/$f.S" "$kind"
    $CC $INC $DEFS $OPT -x assembler-with-cpp -c "build-capture/$f.S" -o "build-capture/$f.o"
done
S sa1ops
for f in fxemu2 fxemu2b fxemu2c fxtable sfxproc ZSNES zsnesc4; do
    [ -f "build-capture/$f.o" ] || {
        src="i386/$f.asm"
        [ -f "$src" ] || src="i386/$f.ASM"
        nasmo "$src" "build-capture/$f.o"
    }
done
[ -f build-capture/C4.o ] || nasmo i386/C4.ASM build-capture/C4.o
[ -f build-capture/SPC.o ] || nasmo i386/SPC.ASM build-capture/SPC.o
[ -f build-capture/2XSAIMMX.o ] || nasmo i386/2XSAIMMX.ASM build-capture/2XSAIMMX.o
[ -f build-capture/bilinear.o ] || nasmo i386/bilinear.asm build-capture/bilinear.o

# C++ core. The capture harness itself lives in the deepeel tools.
for f in cpu sa1 sdd1 tile srtc gfx memmap clip conffile dsp1 reader \
         snes9x data globals spc7110 obc1 seta seta010 seta011 seta018 2xsai \
         sdd1emu c4 fxinst fxemu fxdbg spc700 soundux apu cheats \
         cheats2 snaporig snapshot loadzip logger disasm; do o "$f"; done
# -DBSD: unzip's 1990s code redeclares gmtime/localtime otherwise.
for f in unzip/unzip unzip/explode unzip/unreduce unzip/unshrink unzip/ioapi; do
    [ -f "build-capture/$(basename "$f").o" ] || \
        $CC $INC $DEFS $OPT -DBSD -c "$f.c" -o "build-capture/$(basename "$f").o"
done
# JMA archive support (compressed snapshots/ROMs); the code predates C++11.
for f in jma/s9x-jma jma/7zlzma jma/crc32 jma/iiostrm jma/inbyte jma/jma \
         jma/lzma jma/lzmadec jma/winout; do
    [ -f "build-capture/$(basename "$f").o" ] || \
        $CCC $INC $DEFS $OPT -std=c++03 -fexceptions -c "$f.cpp" -o "build-capture/$(basename "$f").o"
done

for f in dma ppu movie; do
    python3 "$HERE/instrument.py" "$f.cpp" "build-capture/$f.cpp" "$f"
    $CCC $INC $DEFS $OPT -c "build-capture/$f.cpp" -o "build-capture/$f.o"
done

$CCC $INC $DEFS $OPT -I"${DESYNC_DIR:-$HERE/../../../desync}/include" -c "$HERE/harness.cpp" \
    -o build-capture/harness.o

$CCC -m32 -no-pie build-capture/*.o -lz -o "$OUT" -Wno-narrowing
strip "$OUT"
echo "built $OUT"
