#ifndef DP_NEOGEO_MACHINE_H
#define DP_NEOGEO_MACHINE_H

#include "../core/dpmachine.h"
#include "neogeo_rom.h"

const DpPlatform *dp_neogeo_platform(void);
DpMachine *dp_machine_neogeo(const NgRoms *roms);
uint8_t *dp_neogeo_image(const NgRoms *roms, size_t *size);
void dp_neogeo_capture(DpMachine *m, int picture, int raw_events);

#endif
