#!/bin/sh
# Builds cygne_ref against the WonderSwan core of one BizHawk release.
#   build.sh BIZHAWK_GIT_CHECKOUT VERSION OUT_DIR
# VERSION is the release tag, as the TASVideos API gives it (`deepeel tasdb emu`), never the movie header.
# The core's sources are extracted from the tag into OUT_DIR; nothing of them is kept in this repository.
set -eu
[ $# -eq 3 ] || { echo "usage: $0 BIZHAWK_CHECKOUT VERSION OUT_DIR" >&2; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$3/src"
out=$(cd "$3" && pwd)
git -C "$1" rev-parse -q --verify "refs/tags/$2" >/dev/null || { echo "no BizHawk tag $2 in $1" >&2; exit 2; }
git -C "$1" archive "refs/tags/$2" wonderswan | tar -x -C "$out/src"
core=$out/src/wonderswan
# the releases up to 1.x export their entry points with a Windows-only attribute
${CXX:-g++} -O2 -std=gnu++11 -fno-strict-aliasing -w -DLSB_FIRST '-D__declspec(x)=' -I"$core" -o "$out/cygne_ref" \
    "$here/cygne_ref.cpp" "$core"/eeprom.cpp "$core"/gfx.cpp "$core"/interrupt.cpp "$core"/memory.cpp "$core"/newstate.cpp \
    "$core"/rtc.cpp "$core"/sound.cpp "$core"/system.cpp "$core"/tcache.cpp "$core"/v30mz.cpp "$core"/blip/Blip_Buffer.cpp
echo "$out/cygne_ref ($2)"
