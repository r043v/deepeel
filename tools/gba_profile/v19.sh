#!/bin/bash
set -euo pipefail
out=$1
mkdir "$out"
exe=targets/gba/runtime/test_gba_mode3
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/radeon_icd.json
export M0_VK_READ_CACHED=1 M0_VK_READ_REUSE=1 M0_VK_SPLIT=1
ctest --output-on-failure | tee "$out/tests.log"
for c in 1 8 0; do
    VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation "$exe" 1x bench "$c" "${2:-barriers}" > "$out/validation-$c.log" 2>> "$out/validation.err"
done
i=0
for order in 180 801 018 081 810 108 108 810 081 018 801 180; do
    i=$((i+1))
    mode=${2:-barriers}
    if ((i % 2 == 0)); then mode=$mode-reverse; fi
    for j in 0 1 2; do
        c=${order:j:1}
        "$exe" 1x bench "$c" "$mode" > "$out/$i-$c.log" 2>> "$out/device.log"
    done
done
