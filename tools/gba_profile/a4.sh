#!/usr/bin/env bash
# Run in the M1 directory. Keep native snapshots local to this ABI.
set -euo pipefail
mkdir a4
for mode in ref off on unit event; do
    (
    src=aot
    flags=(-DM0_GBA_AOT)
    case "$mode" in
        ref) src=ref; flags=();;
        on) flags+=(-DM0_ARM_PORT_CLOCK);;
        event) flags+=(-DM0_ARM_EVENT_WAIT);;
    esac
    mkdir "a4/$mode"
    cp -r "$src"/{gba,common} "a4/$mode/"
    if [[ $src == aot ]]; then cp -r aot/aot "a4/$mode/"; fi
    cd "a4/$mode"
    if [[ $mode == unit ]]; then
        sed -i '/unsigned cost = gba_poll_cost(g, 0x0800052eu,/c\            unsigned cost = 0;' aot/game.part000.c
    fi
    sed -i '/^        gba_run_frame(g);$/a\
        if (sizeof(GbaBus) != 612800) return 1;\
        GbaBus snapshot;\
        memcpy(\&snapshot, g, sizeof snapshot);\
        snapshot.bios = snapshot.rom = NULL;\
        snapshot.steps = 0;\
        if (fwrite(\&snapshot, sizeof snapshot, 1, stderr) != 1) return 1;' gba/runtime/gba_boot.c
    shopt -s nullglob
    clang -O2 -DNDEBUG "${flags[@]}" -Igba/runtime gba/runtime/gba_{audio,bios,boot,bus,code,ppu,run,save}.c aot/*.c -o replay
    ./replay "$ROM" --frames 300 --trace frames >result 2>raw
    ) &
    jobs_list+=("$!")
done
for pid in "${jobs_list[@]}"; do wait "$pid"; done
cd a4
cmp ref/frames ../oracle.trace
for mode in unit off on event; do
    cmp -n 183840000 ref/raw "$mode/raw"
    if [[ $mode == event ]]; then
        cmp <(cut -d' ' -f1,3- ref/frames) <(cut -d' ' -f1,3- event/frames)
        paste ref/frames event/frames | awk '$2!=$10 && !seen++ {print "first step difference", $1, $2, $10}
            END {print "steps removed", $2-$10}'
    else
        cmp ref/frames "$mode/frames"
    fi
done
