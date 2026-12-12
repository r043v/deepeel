#!/bin/sh
# dos_native_chain.sh DEEPEEL FIXTURE.EXE: the DOS chain end to end.  deepeel builds the native host
# publication, then the test runs it on the program and expects the fixture's termination (6 steps).
set -eu
exe=$1
rom=$2
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
"$exe" "$rom" --out "$tmp/out" --time 1 --no-dasm >"$tmp/build.log" 2>&1 || {
    echo "DOS campaign/build failed" >&2; tail -20 "$tmp/build.log" >&2; exit 1; }
run=$(find "$tmp/out/build" -maxdepth 2 -name run.sh -print -quit)
host=$(find "$tmp/out/build" -maxdepth 2 -name dos_native_host -print -quit)
[ -n "$run" ] && [ -n "$host" ] || { echo "no DOS native host publication" >&2; exit 1; }
got=$("$run" --steps 100)
echo "$got"
case "$got" in *"steps=6 stopped=1"*) exit 0 ;; *) echo "unexpected DOS host result" >&2; exit 1 ;; esac
