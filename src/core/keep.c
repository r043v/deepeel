#include "keep.h"

#include <stdlib.h>
#include <string.h>

#include "dirty.h"
#include "dpmachine.h"

enum { KEEP_PARTS = 8 };
struct DpKeep {
    DpDirty *dirty;
    uint8_t *base;
    size_t total, words;               // bytes of a saved state; words of a slot's bit map
    DpKeepPart part[KEEP_PARTS];
    unsigned parts, same;              // same: the slot the pages being collected do not make stale
    struct { uint8_t *data; uint64_t *stale; } slot[DP_KEEP_SLOTS];
};

DpKeep *dp_keep_open(void *base, size_t size, const DpKeepPart *parts, unsigned count)
{
    if (count > KEEP_PARTS) return NULL;
    DpKeep *k = calloc(1, sizeof *k);
    if (!k) return NULL;
    k->base = base;
    k->words = (size / DP_DIRTY_PAGE + 64) / 64;
    k->parts = count;
    for (unsigned i = 0; i < count; i++) { k->part[i] = parts[i]; k->total += parts[i].len; }
    k->dirty = dp_dirty_open(base, size);
    if (!k->dirty) { free(k); return NULL; }
    return k;
}

void dp_keep_close(DpKeep *k)
{
    if (!k) return;
    dp_dirty_close(k->dirty);
    for (unsigned s = 0; s < DP_KEEP_SLOTS; s++) {
        if (s != DP_KEEP_BASE) free(k->slot[s].data);   // the base is borrowed
        free(k->slot[s].stale);
    }
    free(k);
}

static void mark_stale(void *user, size_t from, size_t to)
{
    DpKeep *k = user;
    for (unsigned s = 0; s < DP_KEEP_SLOTS; s++)
        if (k->slot[s].data && s != k->same)
            for (size_t p = from / DP_DIRTY_PAGE; p < to / DP_DIRTY_PAGE; p++) k->slot[s].stale[p / 64] |= 1ull << (p % 64);
}

static void collect(DpKeep *k, unsigned same)
{
    k->same = same;
    if (!dp_dirty_collect(k->dirty, mark_stale, k)) { k->same = DP_KEEP_SLOTS; mark_stale(k, 0, k->words * 64 * DP_DIRTY_PAGE); }
}

// The bytes [from, to) of the instance, between it and the snapshot `data`.
static void copy_range(DpKeep *k, uint8_t *data, size_t from, size_t to, int rewind)
{
    size_t out = 0;
    for (unsigned i = 0; i < k->parts; out += k->part[i++].len) {
        const size_t start = k->part[i].at, end = start + k->part[i].len;
        const size_t a = from > start ? from : start, b = to < end ? to : end;
        if (a >= b) continue;
        if (rewind) memcpy(k->base + a, data + out + (a - start), b - a);
        else memcpy(data + out + (a - start), k->base + a, b - a);
    }
}

static void sync_slot(DpKeep *k, unsigned s, int rewind)
{
    collect(k, DP_KEEP_SLOTS);
    for (size_t w = 0; w < k->words; w++)
        while (k->slot[s].stale[w]) {
            const unsigned bit = (unsigned)__builtin_ctzll(k->slot[s].stale[w]);
            unsigned end = bit;
            while (end < 64 && k->slot[s].stale[w] >> end & 1u) end++;
            k->slot[s].stale[w] &= end == 64 ? (1ull << bit) - 1 : ~(((1ull << (end - bit)) - 1) << bit);
            copy_range(k, k->slot[s].data, (w * 64 + bit) * DP_DIRTY_PAGE, (w * 64 + end) * DP_DIRTY_PAGE, rewind);
        }
    if (rewind) collect(k, s);
}

const uint8_t *dp_keep_save(DpKeep *k, unsigned s)
{
    if (!k->slot[s].data) {
        uint8_t *data = malloc(k->total);
        if (!k->slot[s].stale) k->slot[s].stale = malloc(k->words * sizeof(uint64_t));
        if (!data || !k->slot[s].stale) { free(data); return NULL; }
        memset(k->slot[s].stale, 0xff, k->words * sizeof(uint64_t));
        k->slot[s].data = data;
    }
    sync_slot(k, s, 0);
    return k->slot[s].data;
}

void dp_keep_rewind(DpKeep *k, unsigned s) { sync_slot(k, s, 1); }

int dp_keep_load_over(DpKeep *k, const uint8_t *base, const uint16_t *pages, uint32_t count, const uint8_t *data)
{
    if (!base) { k->slot[DP_KEEP_BASE].data = NULL; return 1; }
    if (!k->slot[DP_KEEP_BASE].stale && !(k->slot[DP_KEEP_BASE].stale = malloc(k->words * sizeof(uint64_t)))) return 0;
    if (k->slot[DP_KEEP_BASE].data != base) {
        memset(k->slot[DP_KEEP_BASE].stale, 0xff, k->words * sizeof(uint64_t));
        k->slot[DP_KEEP_BASE].data = (uint8_t *)base;   // only read: nothing takes a snapshot in this slot
    }
    sync_slot(k, DP_KEEP_BASE, 1);
    for (uint32_t i = 0; i < count; i++, data += DP_STATE_PAGE) {
        const size_t at = (size_t)pages[i] * DP_STATE_PAGE, end = at + DP_STATE_PAGE < k->total ? at + DP_STATE_PAGE : k->total;
        size_t start = 0;
        for (unsigned p = 0; p < k->parts; start += k->part[p++].len) {
            const size_t a = at > start ? at : start, b = end < start + k->part[p].len ? end : start + k->part[p].len;
            if (a < b) memcpy(k->base + k->part[p].at + (a - start), data + (a - at), b - a);
        }
    }
    return 1;
}

const uint8_t *dp_keep_written_over(DpKeep *k, uint64_t *pages)
{
    if (!k->slot[DP_KEEP_BASE].data) return NULL;
    collect(k, DP_KEEP_SLOTS);
    memset(pages, 0, (k->total / DP_STATE_PAGE + 64) / 64 * sizeof *pages);
    for (size_t w = 0; w < k->words; w++)
        for (uint64_t left = k->slot[DP_KEEP_BASE].stale[w]; left; left &= left - 1) {
            const size_t at = (w * 64 + (size_t)__builtin_ctzll(left)) * DP_DIRTY_PAGE, end = at + DP_DIRTY_PAGE;
            size_t start = 0;
            for (unsigned p = 0; p < k->parts; start += k->part[p++].len) {
                const size_t a = at > k->part[p].at ? at : k->part[p].at;
                const size_t b = end < k->part[p].at + k->part[p].len ? end : k->part[p].at + k->part[p].len;
                if (a >= b) continue;
                for (size_t q = (start + a - k->part[p].at) / DP_STATE_PAGE; q <= (start + b - 1 - k->part[p].at) / DP_STATE_PAGE; q++)
                    pages[q / 64] |= 1ull << (q % 64);
            }
        }
    return k->slot[DP_KEEP_BASE].data;
}
