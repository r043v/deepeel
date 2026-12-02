#ifndef DP_SATURN_PLATFORM_H
#define DP_SATURN_PLATFORM_H

#include "../../core/dpmachine.h"
#include "saturn_image.h"

const DpPlatform *dp_saturn_platform(void);
const DpIsa *dp_isa_sh2(void);
// the BIOS image every machine created afterwards boots from (kept by the caller); NULL: the HLE stand-in
void dp_saturn_set_bios(const uint8_t *bios, size_t size);
// Seeds the BIOS work area of the post-BIOS state (the BIOS is shunted, not executed) through write32.
void dp_saturn_hle_seed(void *context, void (*write32)(void *context, uint32_t address, uint32_t value));
DpMachine *dp_machine_saturn(const SaturnImage *image);
const struct DpPlatformHooks *dp_saturn_hooks(void);
void dp_saturn_report(DpMachine *m, FILE *out);

#endif
