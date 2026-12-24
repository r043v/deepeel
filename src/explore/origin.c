// Origin of RAM bytes in the game image (origin.h): an open hash of the image's aligned blocks, first copy wins.
#include "origin.h"

#include <stdlib.h>
#include <string.h>

struct DpOrigin { uint8_t *image; size_t size; uint32_t *blocks; uint32_t mask; };   // blocks: offset + 1, 0 empty
enum { TRIES = 32 };

static uint64_t mix(uint64_t v)
{
    v = (v ^ (v >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    v = (v ^ (v >> 27)) * UINT64_C(0x94d049bb133111eb);
    return v ^ (v >> 31);
}

static uint32_t slot(const DpOrigin *o, const uint8_t *p)
{
    uint64_t a, b;
    memcpy(&a, p, 8); memcpy(&b, p + 8, 8);
    return (uint32_t)(mix(a ^ mix(b)) >> 32) & o->mask;
}

static int plain(const uint8_t *p) { return !memcmp(p, p + 4, DP_ORIGIN_BLOCK - 4); }   // one word repeated: says nothing

DpOrigin *dp_origin_new(uint8_t *image, size_t size)
{
    DpOrigin *o = calloc(1, sizeof *o);
    size_t slots = 1024;
    while (slots < size / DP_ORIGIN_BLOCK * 2) slots <<= 1;
    if (o) { o->image = image; o->size = size; o->mask = (uint32_t)(slots - 1); o->blocks = calloc(slots, sizeof *o->blocks); }
    if (!o || !o->blocks || !image || size > UINT32_MAX - 1) { if (!o) free(image); dp_origin_free(o); return NULL; }
    for (size_t at = 0; at + DP_ORIGIN_BLOCK <= size; at += DP_ORIGIN_BLOCK) {
        if (plain(image + at)) continue;
        uint32_t h = slot(o, image + at);
        unsigned tries = 0;
        while (o->blocks[h] && tries++ < TRIES && memcmp(image + o->blocks[h] - 1, image + at, DP_ORIGIN_BLOCK)) h = (h + 1) & o->mask;
        if (!o->blocks[h]) o->blocks[h] = (uint32_t)at + 1;
    }
    return o;
}

void dp_origin_free(DpOrigin *o)
{
    if (!o) return;
    free(o->image); free(o->blocks); free(o);
}

int dp_origin_next(const DpOrigin *o, const uint8_t *ram, size_t size, size_t *at, DpOriginRun *run)
{
    const size_t floor = *at;
    for (size_t p = (floor + 1) & ~(size_t)1; p + DP_ORIGIN_BLOCK <= size; p += 2) {
        if (plain(ram + p)) continue;
        uint32_t h = slot(o, ram + p);
        for (unsigned tries = 0; tries <= TRIES && o->blocks[h]; tries++, h = (h + 1) & o->mask) {
            size_t from = o->blocks[h] - 1, start = p, end = p + DP_ORIGIN_BLOCK;
            if (memcmp(o->image + from, ram + p, DP_ORIGIN_BLOCK)) continue;
            while (start > floor && from && o->image[from - 1] == ram[start - 1]) { start--; from--; }
            while (end < size && from + (end - start) < o->size && o->image[from + (end - start)] == ram[end]) end++;
            if (end - start < DP_ORIGIN_RUN) break;
            *run = (DpOriginRun){ from, start, end };
            *at = end;
            return 1;
        }
    }
    *at = size;
    return 0;
}
