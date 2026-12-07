#ifndef DP_NEOGEO_MACHINE_H
#define DP_NEOGEO_MACHINE_H

#include "../core/dpmachine.h"
#include "neogeo_rom.h"

const struct DpPlatformHooks *dp_neogeo_hooks(void);
const DpPlatform *dp_neogeo_platform(void);
DpMachine *dp_machine_neogeo(const NgRoms *roms, int sound_cpu);
int dp_neogeo_boot_profile(DpMachine *m, const char *path, uint32_t *frame);
int dp_neogeo_ref_profile(const char *capture, uint32_t frame, const char *items_path,
                          const char *out_path, char *err, size_t cap);
uint8_t *dp_neogeo_image(const NgRoms *roms, size_t *size);
void dp_neogeo_capture(DpMachine *m, int picture, int raw_events);

#endif
