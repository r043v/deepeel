#!/bin/sh
# Saturn benchmark: replay FRAMES of a disc, print the wall time and the capture fingerprint (which an
# optimisation must leave unchanged).  Usage: saturn_bench.sh DEEPEEL CUE BIOS [FRAMES [TAS]]
set -eu
[ $# -ge 3 ] || { sed -n '2,3p' "$0" >&2; exit 2; }
bin=$1 cue=$2 bios=$3 frames=${4:-3000} tas=${5:-}
tmp=$(mktemp -d "${TMPDIR:-/var/tmp}/satbench.XXXXXX")
trap 'rm -rf "$tmp"' EXIT
start=$(date +%s.%N)
SDL_AUDIODRIVER=dummy DEEPEEL_DSY_DOMAINS=wram "$bin" saturn explore "$cue" --bios "$bios" ${tas:+--tas "$tas"} \
    --dsy-run "$tmp/b.dsy" --dsy-frames "$frames" >/dev/null 2>"$tmp/log" || { tail -5 "$tmp/log" >&2; exit 1; }
end=$(date +%s.%N)
echo "$frames frames, $(awk "BEGIN{printf \"%.2f\", $end-$start}") s, md5 $(md5sum < "$tmp/b.dsy" | cut -d' ' -f1)"
