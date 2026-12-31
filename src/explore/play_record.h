// The hands-on session's recording: the state it started from and the pad of every frame run since, so the
// player can watch the same inputs again. Generic: any machine with state save and load.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include "core/dpmachine.h"

// Pads are indexed by frame number: the loop may pass twice over one frame (right after a load), and the last pad wins.
typedef struct { uint8_t *start; uint32_t *pad; size_t n, cap; uint64_t first; int replaying; } DpPlayRecord;

// The recording restarts from the machine's current state (session start, or a state the player loaded).
static inline void play_record_start(DpPlayRecord *r, DpMachine *m, void *(*alloc)(size_t), size_t bytes) {
    if (!r->start) r->start = alloc(bytes);
    if (r->start) m->save(m, r->start);
    r->first = m->frame ? m->frame(m) : 0; r->n = 0; r->replaying = 0;
}
static inline int play_record_replay(DpPlayRecord *r, DpMachine *m) {
    if (!r->start || !r->n) return 0;
    m->load(m, r->start);
    r->replaying = 1;
    return 1;
}
// The pad of the frame about to run: the recorded one while replaying, else the player's, which is recorded.
static inline uint32_t play_record_pad(DpPlayRecord *r, DpMachine *m, uint32_t human) {
    const uint64_t f = m->frame ? m->frame(m) : r->first + r->n;
    const size_t at = f > r->first ? (size_t)(f - r->first) : 0;
    if (r->replaying) {
        if (at < r->n) return r->pad[at];
        r->replaying = 0;
    }
    if (at >= r->cap) {
        size_t cap = r->cap ? r->cap * 2 : 4096;
        while (cap <= at) cap *= 2;
        uint32_t *p = realloc(r->pad, cap * sizeof *p);
        if (!p) return human;
        r->pad = p; r->cap = cap;
    }
    while (r->n < at) r->pad[r->n++] = human;
    r->pad[at] = human; r->n = at + 1;
    return human;
}
