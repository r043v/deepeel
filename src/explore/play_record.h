// The hands-on session's recording: the state it started from and the pad of every frame run since, so the
// player can watch the same inputs again. Generic: any machine with state save and load.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "core/dpmachine.h"

// Pads are indexed by frame number: the loop may pass twice over one frame (right after a load), and the last pad wins.
typedef struct { uint8_t *start; uint32_t *pad; size_t n, cap; uint64_t first; int replaying;
                 FILE *disk; size_t state_bytes, written; } DpPlayRecord;

// On disk: magic, state size, frame count, the starting state, then one pad per frame (host endian: the file replays
// on the build that wrote it). The count is written after the pads it covers, so a killed session leaves a whole prefix.
#define DP_PLAY_MAGIC 0x31525044u   /* "DPR1" */
typedef struct { uint32_t magic, state_bytes; uint64_t n; } DpPlayHead;

static inline void play_record_close(DpPlayRecord *r) {
    if (r->disk) fclose(r->disk);
    r->disk = NULL;
}
// Appends what was recorded since the last call; on a write error the file is closed and the session goes on.
static inline int play_record_flush(DpPlayRecord *r) {
    if (!r->disk || r->written == r->n) return 1;
    const DpPlayHead h = { DP_PLAY_MAGIC, (uint32_t)r->state_bytes, r->n };
    const long at = (long)(sizeof h + r->state_bytes + r->written * sizeof *r->pad);
    if (fseek(r->disk, at, SEEK_SET) || fwrite(r->pad + r->written, sizeof *r->pad, r->n - r->written, r->disk) != r->n - r->written ||
        fflush(r->disk) || fseek(r->disk, 0, SEEK_SET) || fwrite(&h, sizeof h, 1, r->disk) != 1 || fflush(r->disk)) {
        play_record_close(r); return 0;
    }
    r->written = r->n;
    return 1;
}
// Writes the recording that just started to path (called after play_record_start).
static inline int play_record_open(DpPlayRecord *r, const char *path, size_t bytes) {
    play_record_close(r);
    if (!r->start) return 0;
    const DpPlayHead h = { DP_PLAY_MAGIC, (uint32_t)bytes, 0 };
    r->disk = fopen(path, "wb");
    r->state_bytes = bytes; r->written = 0;
    if (r->disk && (fwrite(&h, sizeof h, 1, r->disk) != 1 || fwrite(r->start, 1, bytes, r->disk) != bytes || fflush(r->disk)))
        play_record_close(r);
    play_record_flush(r);   // a recording read back is whole from the start
    return r->disk != NULL;
}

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
// Reads a recording and starts replaying it; 0 and nothing changed when the file is not one of this machine.
static inline int play_record_load(DpPlayRecord *r, DpMachine *m, const char *path, void *(*alloc)(size_t), size_t bytes) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    DpPlayHead h;
    uint8_t *start = NULL; uint32_t *pad = NULL;
    const int ok = fread(&h, sizeof h, 1, f) == 1 && h.magic == DP_PLAY_MAGIC && h.state_bytes == bytes && h.n && h.n < (1u << 26) &&
        (start = alloc(bytes)) && fread(start, 1, bytes, f) == bytes &&
        (pad = malloc((size_t)h.n * sizeof *pad)) && fread(pad, sizeof *pad, (size_t)h.n, f) == h.n;
    fclose(f);
    if (!ok) { free(pad); return 0; }   // the state block belongs to alloc (a state arena): it stays there
    free(r->pad);
    r->start = start; r->pad = pad; r->n = r->cap = (size_t)h.n;
    m->load(m, start);
    r->first = m->frame ? m->frame(m) : 0; r->replaying = 1;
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
