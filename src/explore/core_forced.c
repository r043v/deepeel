// core_forced.c: the forced path rules declared in core_forced.h.
#include "core_forced.h"
#include <string.h>

int forced_start_level(const DpCoreConfig *cfg, uint32_t origin, int level) {
    return cfg->fabricated_forced && (origin & DP_SRC_DYN_FABRICATED) && forced_is_real(level) ? DP_FORCED_SUSPECT : level;
}

int suspect_ends(SuspectWatch *s, DpCoreResult *r, DpMachine *m, uint32_t pc, const uint8_t *bytes, int len) {
    s->straight = pc == s->next ? s->straight + 1 : 0;
    s->next = pc + (uint32_t)len;
    uint32_t word = 0;
    memcpy(&word, bytes, len < 4 ? (size_t)len : 4);
    s->repeat = s->straight && word == s->word ? s->repeat + 1 : 0;
    s->word = word;
    if (s->straight >= DP_SUSPECT_STRAIGHT || s->repeat >= DP_SUSPECT_REPEAT) { r->slide_cuts++; return 1; }
    int64_t k = m->rom_index(m, pc);
    if (k < 0 || (size_t)k >= r->rom_size) return 0;
    // a byte the game reads and never runs is data
    uint8_t f = __atomic_load_n(&r->flags[k], __ATOMIC_RELAXED);
    if ((f & DP_CORE_DATA) && !(f & (DP_CORE_NATURAL | DP_CORE_FORCED)) &&
        !(__atomic_load_n(&r->src_flags[k], __ATOMIC_RELAXED) & SRC_SWEEP)) { r->data_cuts++; return 1; }
    return 0;
}

int covered_index(const DpCoreResult *r, size_t k, int level) {
    uint8_t f = __atomic_load_n(&r->flags[k], __ATOMIC_RELAXED);
    if (f & DP_CORE_NATURAL) return 1;
    if (!(f & DP_CORE_FORCED)) return 0;
    // a path still counted as real code has something to prove on a byte only suspect paths have run
    return !forced_is_real(level) || !r->src_flags || (__atomic_load_n(&r->src_flags[k], __ATOMIC_RELAXED) & SRC_ONE_TEST);
}
int covered_at(DpCoreResult *r, DpMachine *m, uint32_t pc, int level) {
    int64_t k = m->rom_index(m, pc);
    return k >= 0 && (size_t)k < r->rom_size && covered_index(r, (size_t)k, level);
}
int covered(DpCoreResult *r, DpMachine *m, uint32_t pc) { return covered_at(r, m, pc, DP_FORCED_SUSPECT); }

unsigned forced_cov_flags(const DpCoreResult *r, size_t k) {
    if (r->flags[k] & DP_CORE_NATURAL) return 1;
    if (!(r->flags[k] & DP_CORE_FORCED)) return 0;
    return r->src_flags && (r->src_flags[k] & SRC_ONE_TEST) ? 5 : 21;
}
