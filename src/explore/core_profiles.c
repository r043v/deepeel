// core_profiles.c: apply the exploration profile a platform declares in its registry row (core/platforms.c).
#include "core.h"
#include "../core/platforms.h"

static void apply(DpCoreConfig *c, const DpExploreProfile *p) {
    if (p->visits) c->visits_per_pc = p->visits;
    if (p->path_steps) c->max_path_steps = p->path_steps;
    if (p->total) c->max_total = p->total;
    if (p->flags & DP_X_NO_CLOSURE) c->no_closure = 1;
    if (p->flags & DP_X_NO_SPEC) c->no_spec = 1;
    if (p->flags & DP_X_NO_INFER) c->no_infer = 1;
    if (p->flags & DP_X_CODE_IN_RAM) c->no_forced_ram_cut = 1;
    if (p->flags & DP_X_PACK_STATES) c->frontier_lz4 = 1;
    if (p->flags & DP_X_NO_IRQ_JITTER) c->no_irq_jitter = 1;
    if (p->flags & DP_X_LEAN_SESSIONS) c->lean_sessions = 1;
}

void dp_core_profile(DpCoreConfig *c, const char *id) {
    const DpPlatInfo *p = dp_platform_find(id);
    if (p) apply(c, &p->explore);
}

void dp_core_profile_disc(DpCoreConfig *c, const char *id) {
    const DpPlatInfo *p = dp_platform_find(id);
    if (p) apply(c, &p->disc);
}
