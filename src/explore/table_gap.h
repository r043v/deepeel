#pragma once
#include <stdint.h>
#include <stddef.h>

// Direct-mapped per-session cache. Collisions discard hints, never merge readers.
#define TABLE_SLOTS 1024u
typedef struct {
    uint64_t bits, first;
    size_t base, reader;
    uint32_t cpu_base;
} TableReads;

static inline void table_note(TableReads *cache, size_t index, size_t reader,
                              uint32_t addr, uint64_t frame, uint64_t window) {
    size_t base = index & ~(size_t)63;
    unsigned bit = index & 63;
    if (addr < bit) return;
    TableReads *r = &cache[((base >> 6) ^ (reader * 2654435761u)) % TABLE_SLOTS];
    if (!r->bits || r->base != base || r->reader != reader ||
        r->cpu_base != addr - bit || frame - r->first >= window)
        *r = (TableReads){0, frame, base, reader, addr - bit};
    r->bits |= UINT64_C(1) << bit;
}

// Require two reads on each side at the same stride. Shifts clip at block edges.
static inline uint64_t table_gaps(uint64_t bits, unsigned stride) {
    return ~bits & (bits << stride) & (bits >> stride) &
           (bits << (2 * stride)) & (bits >> (2 * stride));
}
