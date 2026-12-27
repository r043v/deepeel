#!/usr/bin/env bash
# Run in a fresh directory with GEN, ROM_DIR and MAP set to absolute paths.
set -euo pipefail
p=$(dirname "$(realpath "$0")")
rom=("$ROM_DIR/Super Mario Advance 2 - Super Mario World (USA, Australia).gba"
     "$ROM_DIR/Legend of Zelda, The - A Link to the Past & Four Swords (USA).gba"
     "$ROM_DIR/Zelda no Densetsu - Fushigi no Boushi (Japan).gba")
for i in 0 1 2; do ln -s "${rom[i]}" "$i.gba"; done
ln -s 0.gba 3.gba
unset M0_FRAMES M0_PPM M0_GBA_ROM M0BOY_VIDEO
for i in 0 1; do
    args=()
    if [ "$i" = 0 ]; then args=(--coverage "$MAP"); fi
    "$GEN" "${rom[i]}" --target pc -o "e$i" "${args[@]}"
    if [ "$i" = 0 ]; then
        cmake -G Ninja -S e0 -B soft -DM0_GBA_VULKAN=OFF
        ninja -C soft -j4
        soft/m0_gba 0.gba --frames 300 --trace soft.trace --sound soft.pcm --dump soft.iwram
    fi
    (cd "e$i" && python3 "$p/v5.py")
    cmake -G Ninja -S "e$i" -B "b$i" -DCMAKE_C_COMPILER=clang
    ninja -C "b$i" -j4
done
# Synthetic key masks, independent of host keyboard state.
python3 -c 'open("keys","wb").write(bytes(x for i in range(900) for x in ((8,1,16,1)[i//30%4] if i%30<12 else 0,0)))'
ulimit -c 0
export SDL_AUDIODRIVER=dummy
for i in 0 1 2 3; do
    b=b1; n=900; args=()
    if [ $i = 0 ]; then b=b0; n=300; else args=(--input keys); fi
    for pass in check 1 2 3; do
        unset WINDOW_CHECK; if [ "$i" = 3 ] && [ "$pass" = check ]; then export WINDOW_CHECK=1; fi
        for m in sdl off vk; do
            unset SDL_VIDEODRIVER CHECK
            v=vulkan
            if [ $m = off ]; then export SDL_VIDEODRIVER=dummy; fi
            if [ $m = sdl ]; then v=sdl; fi
            f=$i.$pass.$m
            if [ $pass = check ]; then export CHECK=1; fi
            echo "$f"
            perf stat -x, -o "$f.stat" -e instructions:u "$b/m0_gba" "$i.gba" --play --video "$v" --frames "$n" --save "$f.sav" "${args[@]}" >"$f"
            if [ $pass = check ]; then cmp "$i.check.sdl" "$f"; fi
        done
    done
done
python3 "$p/v5_stats.py"
