#!/bin/sh
# live_vulkan.sh XVFB_RUN TEST LAYER_DIR: the live window on lavapipe under a private X server, with the validation
# layer and the probe layer.  No validation message is allowed, except after the injected device loss: SDL 3.4 then ends
# and submits its lost command buffer again, and the probe refuses a submission without passing it on.  77: skipped, a piece is missing on this machine.
icd=$(ls /usr/share/vulkan/icd.d/lvp_icd*.json 2>/dev/null | head -1)
[ -n "$icd" ] && [ -f /usr/share/vulkan/explicit_layer.d/VkLayer_khronos_validation.json ] || exit 77
unset DISPLAY WAYLAND_DISPLAY SDL_RENDER_DRIVER
out=$(env VK_ICD_FILENAMES="$icd" VK_DRIVER_FILES="$icd" VK_ADD_LAYER_PATH="$3" \
      VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation:VK_LAYER_DEEPEEL_probe \
      SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy DP_TEST_VULKAN=1 DP_TEST_PROBE=1 \
      "$1" -a -s "-screen 0 1920x1080x24" "$2" 2>&1)
rc=$?
printf '%s\n' "$out"
if printf '%s\n' "$out" | sed '/^injecting a device loss/,$d' | grep -q 'Validation Error\|Validation Warning\|VUID-'; then
    echo "validation messages before the injected loss"; exit 1
fi
exit $rc
