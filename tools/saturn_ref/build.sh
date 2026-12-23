#!/usr/bin/env bash
# Link against the existing instrumented Saturnus objects used by sat221.
set -eu
cd "$(dirname "$0")/../.."
ref=output/nights/ref/waterbox
obj=$(mktemp "${TMPDIR:-/tmp}/refout.XXXXXX.o")
trap 'rm -f "$obj"' EXIT
desync=${DESYNC_DIR:-../desync}
gcc -O2 -I"$desync/include" -c "$desync/src/dsy4/refout.c" -o "$obj"
mapfile -t objects < <(find "$ref/ss/obj" -name '*.o' ! -name bizhawk.o)
g++ -pie -Wl,-Ttext-segment=0x36d00000000 -std=gnu++11 -O2 -iquote "$ref/ss" \
    -I"$ref/emulibc" -I"$desync/include" -DLSB_FIRST -include cstdio -include cstdarg -include cmath \
    -include cstdint -include cstring tools/saturn_ref/satref.cpp "${objects[@]}" "$obj" \
    -o "${1:-output/nights/satref}"
