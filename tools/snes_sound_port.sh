#!/usr/bin/env bash
# Measure fresh SPC700 exports against snes_sound_ref.py references.
# Usage: snes_sound_port.sh DEEPEEL M0RECOMP REF_DIR OUT_DIR ROM...
# Use fresh output directories. Leave 65816 coverage out to isolate the
# translated sound driver and block DSP from changes in CPU translation.
# SNES_CPU_COVERAGE=1 also translates the covered CPU code and checks the
# direct sound path against the same executable with I/O logging enabled.
# SNES_CPU_PC_RE selects instruction PCs (lowercase hex without @, variable
# width) for a differential run. Keep data and the entire SPC export.
set -euo pipefail
if (( $# < 5 )); then
    echo "Usage: $0 DEEPEEL M0RECOMP REF_DIR OUT_DIR ROM..." >&2
    exit 2
fi
export SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=dummy
dp=$1 recomp=$2 refs=$3 out=$4
shift 4
mkdir -p "$out"
failed=0
for rom in "$@"; do
    tag=$(basename "$rom")
    tag=${tag%.*}
    tag=${tag// /_}
    ref="$refs/$tag.dsy"
    test -s "$ref" || { echo "Missing $ref" >&2; exit 1; }
    info=$("$dp" desync info "$ref")
    grep -q '^1800 records (frames 1[.][.]1800)' <<< "$info" || {
        echo "Expected a 1800-frame reference: $ref" >&2
        exit 1
    }
    dir="$out/$tag"
    mkdir "$dir"
    echo "=== $tag"
    "$dp" snes explore "$rom" --attract-frames 1800 --attract-min 600 --attract-stall 600 \
        --max-total 20000000 --cov "$dir/game.cov" --spx "$dir/game.spx" > "$dir/explore.log" 2>&1
    cpu=()
    if [[ -n ${SNES_CPU_PC_RE:-} ]]; then
        awk -v re="$SNES_CPU_PC_RE" '
            $5 !~ /^@/ { print; next }
            substr($5, 2) ~ re { print; found=1 }
            END { if (!found) exit 1 }
        ' "$dir/game.cov" > "$dir/subset.cov" || {
            echo "Invalid or empty CPU selection: $SNES_CPU_PC_RE" >&2
            exit 1
        }
        cpu=(--coverage "$dir/subset.cov")
    elif [[ ${SNES_CPU_COVERAGE:-0} == 1 ]]; then
        cpu=(--coverage "$dir/game.cov")
    fi
    "$recomp" --system snes "$rom" --target desktop --output "$dir/project" \
        --snes-port "${cpu[@]}" --spx "$dir/game.spx" > "$dir/generate.log"
    cmake -S "$dir/project/host" -B "$dir/build" -DM0BOY_LTO=OFF > "$dir/build.log"
    cmake --build "$dir/build" -j2 >> "$dir/build.log"
    DEEPEEL_REF_PIPE="$dir/port.drp" \
        "$dir"/build/*_host --frames 1800 --no-render 2>&1 | tee "$dir/run.log"
    grep -Eq '^s-smp: [1-9][0-9]* translated steps' "$dir/run.log"
    grep -q '^frames=1800 ' "$dir/run.log"
    "$dp" desync ingest "$dir/port.drp" "$dir/port.dsy" --aligned
    if (( ${#cpu[@]} )); then
        DEEPEEL_REF_PIPE="$dir/bus.drp" \
            "$dir"/build/*_host --frames 1800 --no-render --io-log /dev/null > "$dir/bus.log" 2>&1
        grep -q '^sound direct: 0 sends, 0 polls,' "$dir/bus.log"
        "$dp" desync ingest "$dir/bus.drp" "$dir/bus.dsy" --aligned
        "$dp" desync audible "$dir/bus.dsy" "$dir/port.dsy" | tee "$dir/bus-audible.log" || failed=1
        diff -u <(grep '^frames=' "$dir/bus.log") <(grep '^frames=' "$dir/run.log") || failed=1
    fi
    "$dp" desync audible "$ref" "$dir/port.dsy" | tee "$dir/audible.log" || failed=1
done
exit "$failed"
