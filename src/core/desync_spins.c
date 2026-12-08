// deepeel desync spins A.dsy3 B.dsy3 [--min N] [--block NAME]: finds the frames each side spends spinning in one small piece of code (a
// busy-wait or delay loop: the master PC stays inside a 64-byte window for at least N frames, default 4) and pairs the spins of the two
// captures by code address.  A spin that lasts a different number of frames on each side is a timing disagreement that no state diff points at
// (the registers are equal at both ends, only the clock differs): the report gives both lengths, the first frame after the spin, and the
// per-frame gap it adds.  The block holds the SH-2 registers (r0..r15, pc at +64, big endian); other layouts: --pc-offset.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dsy_reader.h"

typedef struct { uint32_t pc, first, last, frames; } Spin;
typedef struct { Spin *s; unsigned n, cap; } Spins;

static int collect(const char *path, const char *block, unsigned off, unsigned min, Spins *out)
{
    DsyReader r = {0}; const char *want[1] = { block };
    if (!dsy_open(&r, path, 0)) return 0;
    r.allow_empty = 1; r.want = want; r.nwant = 1;
    DsyRec rec = {0}; Spin cur = {0}; int open = 0; uint32_t prev = 0;
    for (;;) {
        const int st = dsy_next(&r, &rec);
        const DsyBlk *b = st == 1 ? dsy_find(&rec, block) : NULL;
        int have = b && b->len >= off + 4;
        uint32_t pc = have ? (uint32_t)b->d[off] << 24 | (uint32_t)b->d[off + 1] << 16 | (uint32_t)b->d[off + 2] << 8 | b->d[off + 3] : 0;
        int same = open && have && pc - cur.pc + 32 < 64;
        if (open && !same) {
            if (cur.frames >= min) {
                if (out->n == out->cap) { out->cap = out->cap ? out->cap * 2 : 64; out->s = realloc(out->s, out->cap * sizeof *out->s); }
                out->s[out->n++] = cur;
            }
            open = 0;
        }
        if (st != 1) break;
        if (!have) continue;
        if (open) { cur.last = rec.frame; cur.frames += rec.frame - prev ? 1 : 1; }
        else { cur = (Spin){ .pc = pc, .first = rec.frame, .last = rec.frame, .frames = 1 }; open = 1; }
        prev = rec.frame;
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    return 1;
}

int dp_desync_spins(int argc, char **argv)
{
    const char *block = "sh2"; unsigned min = 4, off = 64;
    if (argc < 2) { fprintf(stderr, "usage: deepeel desync spins A.dsy3 B.dsy3 [--min N] [--block NAME] [--pc-offset N]\n"); return 2; }
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--min") && i + 1 < argc) min = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--block") && i + 1 < argc) block = argv[++i];
        else if (!strcmp(argv[i], "--pc-offset") && i + 1 < argc) off = (unsigned)atoi(argv[++i]);
        else { fprintf(stderr, "desync spins: unknown option %s\n", argv[i]); return 2; }
    }
    Spins a = {0}, b = {0};
    if (!collect(argv[0], block, off, min, &a) || !collect(argv[1], block, off, min, &b)) return 2;
    printf("spins (>= %u frames in a 64-byte window of %s pc): A %u, B %u\n", min, block, a.n, b.n);
    unsigned j = 0, diff = 0; int gap = 0;
    for (unsigned i = 0; i < a.n; i++) {
        unsigned k = j;
        while (k < b.n && b.s[k].pc - a.s[i].pc + 64 >= 128) k++;
        if (k == b.n) { printf("  A spin pc %08x frames %u-%u (%u): no match in B\n", a.s[i].pc, a.s[i].first, a.s[i].last, a.s[i].frames); diff++; continue; }
        j = k + 1;
        const int d = (int)b.s[k].frames - (int)a.s[i].frames;
        if (!d) continue;
        diff++; gap += d;
        printf("  spin pc %08x: A frames %u-%u (%u), B frames %u-%u (%u): B %+d frame(s); cumulative gap %+d, the code after it runs at A frame %u, B frame %u\n",
               a.s[i].pc, a.s[i].first, a.s[i].last, a.s[i].frames, b.s[k].first, b.s[k].last, b.s[k].frames, d, gap, a.s[i].last + 1, b.s[k].last + 1);
    }
    if (!diff) printf("  every paired spin lasts the same number of frames\n");
    free(a.s); free(b.s);
    return diff ? 1 : 0;
}
