// platform_types.c: the typed contents (typemap.h) known for each platform, so a tool that only has a platform name (an event log header)
// can name a register without a capture at hand.  The text is generated from the platform's memory map (tools/memmap2regs.py).
#include <string.h>
#include "regs_saturn.h"
const char *dp_platform_types(const char *platform) {
    if (platform && !strcmp(platform, "saturn")) return g_sat_regs_txt;
    return NULL;
}
