// desync picdiff A B --frame N [--frame-b N] --picture BLOCK:WxH [--ppm OUT]: where two pictures of the same frame differ.  Prints the
// lines and the columns concerned with the first values of each, so that a raster effect (a few lines, everything else equal) shows as
// such; --ppm writes A, B and the differing pixels side by side.
#include "dsy4/reader.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *picture(const char *path, uint32_t frame, const char *block, size_t bytes) {
    DsyReader r; DsyRec rec; memset(&r, 0, sizeof r); const char *const want[] = { block };
    if (!dsy_open(&r, path, 0)) return NULL;
    r.want = want; r.nwant = 1;   // opening clears the reader
    uint8_t *out = NULL;
    if (dsy_goto(&r, frame) && dsy_next(&r, &rec) == 1) {
        const DsyBlk *b = dsy_find(&rec, block);
        if (rec.frame == frame && b && b->len == bytes && (out = malloc(bytes))) memcpy(out, b->d, bytes);
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    if (!out) fprintf(stderr, "desync picdiff: %s: no such picture at frame %u\n", path, frame);
    return out;
}

static unsigned pixel(const uint8_t *p, size_t i) { return p[2 * i] | (unsigned)p[2 * i + 1] << 8; }

static void put(FILE *f, unsigned v) {
    for (int c = 0; c < 3; c++) { const unsigned x = v >> (5 * c) & 31; fputc((int)(x << 3 | x >> 2), f); }
}

int dp_desync_picdiff(int argc, char **argv) {
    const char *path[2] = { 0 }, *ppm = NULL; int np = 0, w = 0, h = 0; long fa = -1, fb = -1; char block[32] = "";
    for (int i = 0; i < argc; i++) {
        if (argv[i][0] != '-') { if (np == 2) goto usage; path[np++] = argv[i]; continue; }
        const char *v = i + 1 < argc ? argv[i + 1] : NULL; if (!v) goto usage;
        if (!strcmp(argv[i], "--frame")) fa = strtol(v, NULL, 0);
        else if (!strcmp(argv[i], "--frame-b")) fb = strtol(v, NULL, 0);
        else if (!strcmp(argv[i], "--ppm")) ppm = v;
        else if (!strcmp(argv[i], "--picture")) { if (sscanf(v, "%31[^:]:%dx%d", block, &w, &h) != 3) goto usage; }
        else goto usage;
        i++;
    }
    if (np != 2 || fa < 0 || w < 1 || h < 1 || w > 4096 || h > 4096) goto usage;
    const size_t n = (size_t)w * (size_t)h;
    uint8_t *a = picture(path[0], (uint32_t)fa, block, 2 * n), *b = a ? picture(path[1], (uint32_t)(fb < 0 ? fa : fb), block, 2 * n) : NULL;
    if (!b) { free(a); return 2; }
    size_t total = 0; int lines = 0;
    for (int y = 0; y < h; y++) {
        int lo = w, hi = -1, k = 0;
        for (int x = 0; x < w; x++) if (pixel(a, (size_t)y * w + x) != pixel(b, (size_t)y * w + x)) { if (x < lo) lo = x; hi = x; k++; }
        if (!k) continue;
        total += (size_t)k; lines++;
        printf("  line %d: %d pixel(s), x %d-%d ", y, k, lo, hi);
        for (int x = lo, s = 0; x <= hi && s < 6; x++) {
            const unsigned p = pixel(a, (size_t)y * w + x), q = pixel(b, (size_t)y * w + x);
            if (p != q) { printf(" %d=%04x/%04x", x, p, q); s++; }
        }
        putchar('\n');
    }
    printf("%zu of %zu pixels differ, on %d line(s)\n", total, n, lines);
    int rc = total != 0;
    if (ppm) {
        FILE *f = fopen(ppm, "wb");
        if (!f) { fprintf(stderr, "desync picdiff: cannot write %s\n", ppm); rc = 2; }
        else {
            fprintf(f, "P6\n%d %d\n255\n", 3 * w, h);
            for (int y = 0; y < h; y++) {
                const size_t o = (size_t)y * w;
                for (int x = 0; x < w; x++) put(f, pixel(a, o + x));
                for (int x = 0; x < w; x++) put(f, pixel(b, o + x));
                for (int x = 0; x < w; x++) put(f, pixel(a, o + x) != pixel(b, o + x) ? 0x7fff : 0);
            }
            if (fclose(f)) rc = 2;
        }
    }
    free(a); free(b);
    return rc;
usage:
    fputs("usage: desync picdiff A.dsy B.dsy --frame N [--frame-b N] --picture BLOCK:WxH [--ppm OUT.ppm]\n", stderr);
    return 2;
}
