// `desync dedup A B` : compare two raw byte streams with consecutive
// duplicates dropped on each side.  Cores which legitimately poll at their
// own pace (a coroutine against a clock-paced engine) still have to agree
// on the SEQUENCE of values each side produced.  The verdict is exact:
// one stream's deduplicated sequence must equal the other's — a missing or
// extra value, or a different one, names itself.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

static unsigned char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "dedup: cannot read %s\n", path); return NULL; }
    size_t cap = 1 << 16, len = 0;
    unsigned char *b = malloc(cap);
    if (!b) { fclose(f); return NULL; }
    size_t got;
    while ((got = fread(b + len, 1, cap - len, f)) > 0) {
        len += got;
        if (len == cap) { cap *= 2; unsigned char *nb = realloc(b, cap); if (!nb) { free(b); fclose(f); return NULL; } b = nb; }
    }
    fclose(f);
    *n = len;
    return b;
}

static size_t dedup(unsigned char *b, size_t n, size_t *lost) {
    // keep the first of every run of equal bytes; *lost counts what fell
    size_t w = 0;
    for (size_t i = 0; i < n; i++)
        if (!i || b[i] != b[i - 1]) { b[w++] = b[i]; (*lost)++; }
    return w;
}

int dp_desync_dedup(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: desync dedup A B   (two raw byte streams; consecutive duplicates drop)\n"); return 2; }
    size_t na, nb, la = 0, lb = 0;
    unsigned char *a = slurp(argv[0], &na), *b = slurp(argv[1], &nb);
    if (!a || !b) return 2;
    const size_t wa = dedup(a, na, &la), wb = dedup(b, nb, &lb);
    size_t i = 0;
    while (i < wa && i < wb && a[i] == b[i]) i++;
    if (i < wa || i < wb) {
        printf("dedup: DIFFER at %zu: A %02x vs B %02x%s\n", i,
               i < wa ? a[i] : 0, i < wb ? b[i] : 0,
               i >= wa ? " (A ended)" : i >= wb ? " (B ended)" : "");
        printf("  A %zu bytes, %zu kept (%zu duplicates); B %zu bytes, %zu kept (%zu duplicates)\n",
               na, wa, na - la, nb, wb, nb - lb);
        free(a); free(b);
        return 1;
    }
    printf("dedup: same sequence, %zu bytes (A %zu/%zu duplicates, B %zu/%zu duplicates)\n",
           wa, na, na - la, nb, nb - lb);
    free(a); free(b);
    return 0;
}
