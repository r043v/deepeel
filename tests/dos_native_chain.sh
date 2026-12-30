#!/bin/sh
# dos_native_chain.sh DEEPEEL FIXTURE.EXE: the DOS chain end to end.  deepeel builds the native host
# publication (the LE program recompiled), then the test runs it and expects the fixture's termination (6 steps).
set -eu
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy   # the published launcher opens a window
exe=$1
rom=$2
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
"$exe" "$rom" --out "$tmp/out" --time 1 --no-dasm >"$tmp/build.log" 2>&1 || {
    echo "DOS campaign/build failed" >&2; tail -20 "$tmp/build.log" >&2; exit 1; }
run=$(find "$tmp/out/build" -maxdepth 2 -name run.sh -print -quit)
host=$(find "$tmp/out/build" -maxdepth 2 -name '*_host' -path '*-release/*' -print -quit)
[ -n "$run" ] && [ -n "$host" ] || { echo "no DOS native publication" >&2; exit 1; }
grep -q "LE build failed" "$tmp/build.log" && { echo "the LE program was not recompiled" >&2; cat "$tmp/build.log" >&2; exit 1; }
got=$("$run" --steps 100)
echo "$got"
case "$got" in *"steps=6 stopped=1"*) ;; *) echo "unexpected DOS host result" >&2; exit 1 ;; esac
# the reference capture: one record per instruction, comparable by desync
"$run" --steps 100 --capture "$tmp/a.dsy" >/dev/null
"$run" --steps 100 --capture "$tmp/b.dsy" >/dev/null
"$exe" desync "$tmp/a.dsy" "$tmp/b.dsy" >"$tmp/desync.log" 2>&1 || { cat "$tmp/desync.log" >&2; exit 1; }
