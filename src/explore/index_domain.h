#pragma once
#include <stdint.h>
#include <stddef.h>

// One session, one machine. Never merge aliases on a hash collision.
#define INDEX_SITES 1024u
#define INDEX_WINDOW 16u
#define INDEX_TRIALS 512u
#define INDEX_HINTS (2u * INDEX_TRIALS) // One read and one control-flow hint per trial.
typedef struct {
    size_t load, reader, first_rom;
    uint32_t addr, physical;
    uint64_t seen[4], tried[4], frame;
    unsigned lo, hi, distinct, varied, exhausted;
    uint8_t last;
    uint32_t pad_up, pad_down;
} IndexSite;

typedef struct {
    size_t target;
    unsigned site, value, follow;
    uint64_t frame;
    unsigned branch;
} IndexHint;

typedef struct {
    IndexSite sites[INDEX_SITES];
    IndexHint hints[INDEX_HINTS];
    unsigned pending[INDEX_SITES]; // load hash -> site + 1
    unsigned used, count, collisions, trials, rejected, saturated;
    uint32_t addr, physical, pad;
    size_t load;
    unsigned age;
    uint8_t value;
    int active;
    uint8_t *state;
    struct IndexRunner *runner;
    int unavailable;
} IndexLab;

static inline uint64_t index_bit(unsigned v) { return UINT64_C(1) << (v & 63); }

static inline int index_missing(const IndexSite *s, unsigned v) {
    return v > s->lo && v < s->hi && !((s->seen[v >> 6] | s->tried[v >> 6]) & index_bit(v));
}

static inline void index_source(IndexLab *lab, size_t load, uint32_t addr, uint32_t physical, uint8_t v) {
    lab->load = load;
    lab->addr = addr;
    lab->physical = physical;
    lab->value = v;
    lab->age = 0;
    lab->active = 1;
}

// A temporal association only. Require a counterfactual replay before using it.
static inline void index_consumer(IndexLab *lab, size_t reader, size_t rom, uint64_t frame) {
    if (!lab->active) return;
    lab->active = 0;
    if (lab->age > INDEX_WINDOW || lab->load == reader) return;
    unsigned h = (lab->load * 31u ^ reader * 131u ^ lab->physical * 2654435761u) % INDEX_SITES;
    for (unsigned n = 0; n < 8; n++, h = (h + 1) % INDEX_SITES) {
        IndexSite *s = &lab->sites[h];
        unsigned v = lab->value;
        if (!s->distinct) {
            *s = (IndexSite){ .load = lab->load, .reader = reader, .addr = lab->addr,
                .physical = lab->physical, .lo = v, .hi = v, .first_rom = rom, .last = v };
            lab->used++;
        } else if (s->load != lab->load || s->reader != reader ||
                   s->physical != lab->physical || s->addr != lab->addr) continue;
        if (v > s->last) s->pad_up = lab->pad;
        if (v < s->last) s->pad_down = lab->pad;
        s->last = v;
        s->frame = frame;
        if (rom != s->first_rom) s->varied = 1;
        if (!(s->seen[v >> 6] & index_bit(v))) {
            s->seen[v >> 6] |= index_bit(v);
            s->distinct++;
            s->exhausted = 0;
            if (v < s->lo) s->lo = v;
            if (v > s->hi) s->hi = v;
        }
        if (!s->exhausted && s->varied && s->distinct < s->hi - s->lo + 1) {
            unsigned *slot = &lab->pending[s->load % INDEX_SITES];
            if (!*slot || *slot == h + 1) *slot = h + 1;
            else lab->collisions++;
        }
        return;
    }
    lab->collisions++;
}
