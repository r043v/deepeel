#ifndef DP_SATURN_PLATFORM_H
#define DP_SATURN_PLATFORM_H

#include "../../core/dpmachine.h"
#include "saturn_image.h"

const DpPlatform *dp_saturn_platform(void);
const DpIsa *dp_isa_sh2(void);
DpMachine *dp_machine_saturn(const SaturnImage *image);
const struct DpPlatformHooks *dp_saturn_hooks(void);
void dp_saturn_report(DpMachine *m, FILE *out);

#endif
