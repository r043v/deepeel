// explore.h: the bounded NES explorer contract, mirroring the GB/Z80
// explorer options.  The machine is m0boy's NES runtime (src/mach/nesmach.h);
// the records of the retired engine are gone, the generic kernel owns them.
#ifndef DP_NES_EXPLORE_H
#define DP_NES_EXPLORE_H
#include "../../core/hashset.h"
#include "../../core/coverage.h"
#include "../../mach/nesmach.h"
#include "../../explore/ramarch.h"
#include <stdint.h>
#include <stdio.h>

struct DpNesResults_;

// the hardware registry (src/profiles/nes.c)
struct DpPlatform;
const struct DpPlatform *dp_nes_platform(void);
void dp_nes_regs(FILE *out);
#endif
