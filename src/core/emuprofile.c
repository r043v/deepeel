#include "emuprofile.h"
#include <stdlib.h>
#include <string.h>

static const DpEmuKnob GENS[] = { { "DP_MD_GENS", "1", 0 }, { "DP_TAS_PAD_SHIFT", "1", 1 } };

static const DpEmuProfile PROFILES[] = {
    { "md", "Gens", GENS, sizeof GENS / sizeof *GENS,
      "Gens-rr profile: 488-cycle lines, Starscream timings, Gens DMA and input latch; the film's input is seen one frame later" },
};

size_t dp_emu_profile_count(void) { return sizeof PROFILES / sizeof *PROFILES; }
const DpEmuProfile *dp_emu_profile_at(size_t i) { return i < dp_emu_profile_count() ? &PROFILES[i] : NULL; }
const DpEmuProfile *dp_emu_profile_find(const char *platform, const char *emu) {
    if (!platform || !emu) return NULL;
    for (size_t i = 0; i < dp_emu_profile_count(); i++)
        if (!strcmp(PROFILES[i].platform, platform) && !strncmp(emu, PROFILES[i].emu_prefix, strlen(PROFILES[i].emu_prefix))) return &PROFILES[i];
    return NULL;
}
int dp_emu_profile_apply(const char *platform, const char *emu, int aligned) {
    const DpEmuProfile *p = dp_emu_profile_find(platform, emu); int n = 0;
    if (!p) return 0;
    for (size_t i = 0; i < p->n; i++) { if (aligned && p->knobs[i].replay_only) continue; setenv(p->knobs[i].key, p->knobs[i].value, 0); n++; }
    return n;
}
