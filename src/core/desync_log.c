// deepeel desync log A.dsy B.dsy [--domain NAME] [--entry N] [--header N] [--context K] [--ignore-word W]...
// Compares an ORDERED EVENT LOG exported as a DSY domain, independently of the frames the entries landed in.
// Convention (the machine's `domains`, the oracle's memory block): `header` bytes whose first u32 is the total number of
// entries ever logged, then a ring of entries of `entry` bytes, oldest first, newest last.  Each frame the reader
// extracts the entries logged since the previous frame; the two sequences are then aligned on their longest common run
// (a boot ROM or HLE stand-in may log a different prefix) and the first mismatch after it is reported with the frames
// it landed in.  Used for the Saturn CD block (`cdlog`: command words in, response words out).
#include "dsy_reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *e; uint32_t *frame; size_t n, cap; unsigned lost; } Seq;

static int load(const char *path, const char *domain, unsigned header, unsigned entry, Seq *q) {
    DsyReader r = {0}; const char *want[1] = { domain };
    if (!dsy_open(&r, path, 0)) return 0;   // dsy_open clears the reader: the options come after it
    r.want = want; r.nwant = 1; r.allow_empty = 1;
    DsyRec rec; uint32_t prev = 0; int seen = 0;
    while (dsy_next(&r, &rec) == 1) {
        const DsyBlk *b = dsy_find(&rec, domain);
        if (b && b->len >= header + entry) {
            uint32_t total = b->d[0] | b->d[1] << 8 | b->d[2] << 16 | (uint32_t)b->d[3] << 24;
            unsigned ring = (b->len - header) / entry;
            if (!seen) { prev = total > ring ? total - ring : 0; seen = 1; if (total > ring) q->lost = total - ring; }
            if (getenv("DP_LOG_DEBUG")) fprintf(stderr, "f%u total %u prev %u\n", rec.frame, total, prev);
            uint32_t fresh = total - prev;
            if (fresh > ring) { q->lost += fresh - ring; fresh = ring; }
            for (uint32_t k = 0; k < fresh; k++) {
                if (q->n == q->cap) { q->cap = q->cap ? q->cap * 2 : 256; q->e = realloc(q->e, q->cap * entry); q->frame = realloc(q->frame, q->cap * sizeof *q->frame); }
                memcpy(q->e + q->n * entry, b->d + header + (ring - fresh + k) * entry, entry);
                q->frame[q->n++] = rec.frame;
            }
            prev = total;
        }
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    return 1;
}

static void show(const char *tag, const Seq *q, size_t i, unsigned entry, const uint8_t *other) {
    if (i >= q->n) { printf("    %s #%zu: (none)\n", tag, i); return; }
    printf("    %s #%zu f%u:", tag, i, q->frame[i]);
    for (unsigned w = 0; w + 1 < entry; w += 2) {
        if (w == entry / 2) printf("  ->");
        printf(" %04x%s", q->e[i * entry + w] | q->e[i * entry + w + 1] << 8, other && memcmp(q->e + i * entry + w, other + w, 2) ? "*" : "");
    }
    printf("\n");
}

// --mask-op HH=w,w: the 16-bit words w (0-7: command CR1..CR4, response CR1..CR4) of the entries whose command opcode is HH are
// ignored (zeroed in both logs): a field that depends on the INPUT (disc size, ...) rather than on the behaviour under test.
typedef struct { unsigned op, words; } Mask;
static void apply_mask(Seq *q, unsigned entry, const Mask *m, int nm) {
    for (size_t i = 0; i < q->n; i++) for (int k = 0; k < nm; k++) {
        uint8_t *e = q->e + i * entry;
        if (e[1] != m[k].op) continue;
        for (unsigned w = 0; w < 8 && w * 2 + 1 < entry; w++) if (m[k].words >> w & 1) e[w * 2] = e[w * 2 + 1] = 0;
    }
}

int dp_desync_log(int argc, char **argv) {
    const char *a = NULL, *b = NULL, *domain = "cdlog"; unsigned entry = 16, header = 16, ctx = 4, list = 0; Mask mask[16]; int nm = 0; unsigned ign = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--domain") && i + 1 < argc) domain = argv[++i];
        else if (!strcmp(argv[i], "--entry") && i + 1 < argc) entry = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--header") && i + 1 < argc) header = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--mask-op") && i + 1 < argc && nm < 16) {
            char *eq; mask[nm].op = (unsigned)strtoul(argv[++i], &eq, 16); mask[nm].words = 0;
            while (*eq == '=' || *eq == ',') mask[nm].words |= 1u << (strtoul(eq + 1, &eq, 10) & 7);
            nm++;
        }
        else if (!strcmp(argv[i], "--ignore-word") && i + 1 < argc) ign |= 1u << (atoi(argv[++i]) & 31);
        else if (!strcmp(argv[i], "--list") && i + 1 < argc) list = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--context") && i + 1 < argc) ctx = (unsigned)atoi(argv[++i]);
        else if (!a) a = argv[i]; else if (!b) b = argv[i];
    }
    if (!a || !b || entry < 2) { fprintf(stderr, "usage: deepeel desync log A.dsy B.dsy [--domain cdlog] [--entry 16] [--header 16] [--context 4]\n"); return 2; }
    Seq x = {0}, y = {0};
    if (!load(a, domain, header, entry, &x) || !load(b, domain, header, entry, &y)) return 2;
    apply_mask(&x, entry, mask, nm); apply_mask(&y, entry, mask, nm);
    if (ign) for (Seq *q = &x; q; q = q == &x ? &y : NULL)   // --ignore-word W: 16-bit word W (entry byte 2W) is zeroed in both logs (clock, source numbering...)
        for (size_t i = 0; i < q->n; i++) for (unsigned w = 0; w * 2 + 1 < entry; w++) if (ign >> w & 1) q->e[i * entry + w * 2] = q->e[i * entry + w * 2 + 1] = 0;
    if (list) {   // --list N: print the first N entries of each log, no comparison
        for (size_t k = 0; k < list; k++) show("A", &x, k, entry, NULL);
        for (size_t k = 0; k < list; k++) show("B", &y, k, entry, NULL);
        return 0;
    }
    printf("%s: A %zu entries (%u lost before the first frame), B %zu entries (%u lost)\n", domain, x.n, x.lost, y.n, y.lost);
    // longest common run over every alignment (the logs are short: a few thousand entries)
    size_t best = 0, bi = 0, bj = 0;
    for (size_t i = 0; i < x.n; i++) for (size_t j = 0; j < y.n; j++) {
        if (i && j && !memcmp(x.e + (i - 1) * entry, y.e + (j - 1) * entry, entry)) continue;   // not the start of a run
        size_t l = 0; while (i + l < x.n && j + l < y.n && !memcmp(x.e + (i + l) * entry, y.e + (j + l) * entry, entry)) l++;
        if (l > best) { best = l; bi = i; bj = j; }
    }
    if (!best) { printf("no entry in common\n"); return 1; }
    printf("longest common run: %zu entries, A #%zu (f%u) = B #%zu (f%u)\n", best, bi, x.frame[bi], bj, y.frame[bj]);
    size_t ea = bi + best, eb = bj + best;
    if (ea == x.n && eb == y.n) { printf("the logs agree to their end\n"); return 0; }
    printf("DIVERGENCE after the run: A #%zu, B #%zu\n", ea, eb);
    for (size_t k = best > ctx ? best - ctx : 0; k < best; k++) show("A", &x, bi + k, entry, NULL);
    for (unsigned k = 0; k < ctx; k++) {
        show("A", &x, ea + k, entry, ea + k < x.n && eb + k < y.n ? y.e + (eb + k) * entry : NULL);
        show("B", &y, eb + k, entry, ea + k < x.n && eb + k < y.n ? x.e + (ea + k) * entry : NULL);
    }
    return 1;
}
