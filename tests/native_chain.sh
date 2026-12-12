#!/bin/sh
# native_chain.sh DEEPEEL SECONDS FIXTURE...: the whole chain, ROM -> campaign -> native binary.
# Each fixture is explored for SECONDS and then recompiled; the test passes when every build wrote its
# packed host binary.  Fixtures are generated (no ROM in the repository).  A platform without a native
# system (DOS) is not listed here: the chain is reported as absent, never silently skipped.
set -eu
exe=$1
secs=$2
shift 2
[ $# -gt 0 ] || { echo "no fixture" >&2; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
fail=0
for rom in "$@"; do
    name=$(basename "$rom")
    out=$tmp/${name%.*}
    echo "== $name"
    if ! "$exe" "$rom" --out "$out" --time "$secs" --no-dasm >"$out.log" 2>&1; then
        echo "campaign or build failed for $name" >&2
        sed -n '$p' "$out.log" >&2
        fail=1
        continue
    fi
    release=$(find "$out/build" -maxdepth 1 -name '*-pc-release.tar.gz' -print -quit 2>/dev/null)
    reldir=$(find "$out/build" -maxdepth 1 -type d -name '*-pc-release' -print -quit 2>/dev/null)
    if [ -z "$release" ] && [ -z "$reldir" ]; then
        echo "no native release for $name" >&2
        tail -20 "$out.log" >&2
        fail=1
        continue
    fi
    if [ -n "$release" ]; then echo "native binary: $(basename "$release")"; fi
    # The DOS release is a native host plus its program: run it, the same way a player would.
    if [ -n "$reldir" ] && [ -x "$reldir/dos_native_host" ]; then
        if ! "$reldir/run.sh" --steps 100 >/dev/null 2>&1; then
            echo "DOS native host failed on $name" >&2
            fail=1
            continue
        fi
        echo "native host: $(basename "$reldir") (program stopped)"
    fi
done
exit $fail
