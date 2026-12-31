#!/bin/sh
# dos_native_chain.sh DEEPEEL FIXTURE.EXE: the DOS chain end to end.  deepeel builds the native host
# publication (the LE program recompiled), then the test runs it and expects the fixture's termination (6 steps).
# A real-mode COM program (a ten-turn loop, then exit) goes through the same chain.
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
grep -q "DOS build failed" "$tmp/build.log" && { echo "the LE program was not recompiled" >&2; cat "$tmp/build.log" >&2; exit 1; }
got=$("$run" --steps 100)
echo "$got"
case "$got" in *"steps=6 "*" status=1 "*) ;; *) echo "unexpected DOS host result" >&2; exit 1 ;; esac
# the reference capture: one record per instruction, comparable by desync
"$run" --steps 100 --capture "$tmp/a.drp" >/dev/null
"$run" --steps 100 --capture "$tmp/b.drp" >/dev/null
"$exe" desync ingest "$tmp/a.drp" "$tmp/a.dsy" --aligned >/dev/null
"$exe" desync ingest "$tmp/b.drp" "$tmp/b.dsy" --aligned >/dev/null
"$exe" desync "$tmp/a.dsy" "$tmp/b.dsy" >"$tmp/desync.log" 2>&1 || { cat "$tmp/desync.log" >&2; exit 1; }
# real mode: MOV CX,10; INC AX; LOOP; MOV AX,4C00h; INT 21h
printf '\271\012\000\100\342\375\270\000\114\315\041\220\220\220\220\220' >"$tmp/REAL.COM"
"$exe" "$tmp/REAL.COM" --out "$tmp/real" --time 1 --no-dasm >"$tmp/real.log" 2>&1 || {
    echo "real-mode campaign/build failed" >&2; tail -20 "$tmp/real.log" >&2; exit 1; }
grep -q "DOS build failed" "$tmp/real.log" && { echo "the real-mode program was not recompiled" >&2; cat "$tmp/real.log" >&2; exit 1; }
run=$(find "$tmp/real/build" -maxdepth 2 -name run.sh -print -quit)
[ -n "$run" ] || { echo "no real-mode publication" >&2; exit 1; }
got=$("$run" --steps 100)
echo "$got"
case "$got" in *" status=1 "*) ;; *) echo "unexpected real-mode result" >&2; exit 1 ;; esac
"$run" --steps 100 --capture "$tmp/c.drp" >/dev/null
"$run" --steps 100 --interp --capture "$tmp/d.drp" >/dev/null
"$exe" desync ingest "$tmp/c.drp" "$tmp/c.dsy" --aligned >/dev/null
"$exe" desync ingest "$tmp/d.drp" "$tmp/d.dsy" --aligned >/dev/null
"$exe" desync "$tmp/c.dsy" "$tmp/d.dsy" >"$tmp/desync.log" 2>&1 || { cat "$tmp/desync.log" >&2; exit 1; }
