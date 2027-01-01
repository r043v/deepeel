#include <stdlib.h>
#include <string.h>
#include "ramarch.h"

static uint64_t key_of(uint32_t pc, const uint8_t *b, int len) {
    // the pc is multiplied in before the first byte: xored together, ($C102, $12) and ($C103, $13) were one key
    uint64_t h = (1469598103934665603ull ^ pc) * 1099511628211ull;
    for (int i = 0; i < len; i++) h = (h ^ b[i]) * 1099511628211ull;
    return h | 1;
}
// slot index: a Fibonacci mix of the whole key (the pc-only keys differ in their low 16 bits only, which `key >> 7` crowded into 512 slots)
static inline uint32_t idx(uint64_t key, uint32_t mask) { return (uint32_t)((key * 0x9E3779B97F4A7C15ull) >> 32) & mask; }
static int grow(DpRamArch *a) {
    uint32_t nc = a->cap ? a->cap * 2 : 1024;
    DpRamEntry *nt = calloc(nc, sizeof *nt);
    if (!nt) return 0;
    for (uint32_t i = 0; i < a->cap; i++) {
        if (!a->e[i].key) continue;
        uint32_t j = idx(a->e[i].key, nc - 1);
        while (nt[j].key) j = (j + 1) & (nc - 1);
        nt[j] = a->e[i];
    }
    free(a->e); a->e = nt; a->cap = nc;
    return 1;
}
static DpRamEntry *slot(DpRamArch *a, uint64_t key) {
    uint32_t j = idx(key, a->cap - 1);
    while (a->e[j].key && a->e[j].key != key) j = (j + 1) & (a->cap - 1);
    return &a->e[j];
}
static void add_hits(DpRamArch *a, uint32_t pc, const uint8_t *b, int len, int32_t src, int32_t prod, uint32_t hits) {
    if (len < 1) return;
    if (len > 10) len = 10;
    if (a->n * 2 >= a->cap && !grow(a)) return;
    uint64_t key = key_of(pc, b, len);
    DpRamEntry *e = slot(a, key);
    if (!e->key) {
        e->key = key; e->pc = pc; e->len = (uint8_t)len; memcpy(e->b, b, (size_t)len); e->src = src; e->prod = prod;
        a->n++;
        if (src >= 0) a->attached++;
        else if (prod >= 0) a->derived++;
        // same pc under other bytes: rewritten code (linear scan of the pc's variants is avoided
        // by checking the neighbours that share the pc through a second probe key)
        uint64_t pk = key_of(pc, NULL, 0);
        DpRamEntry *p = slot(a, pk);
        if (!p->key) { p->key = pk; p->pc = pc; p->len = 0; p->hits = 1; a->n++; }
        else { p->hits++; a->poly++; }
    }
    e->hits = e->hits + hits < e->hits ? 0xFFFFFFFFu : e->hits + hits;
}
void dp_ramarch_add(DpRamArch *a, uint32_t pc, const uint8_t *b, int len, int32_t src) { add_hits(a, pc, b, len, src, -1, 1); }
void dp_ramarch_add_p(DpRamArch *a, uint32_t pc, const uint8_t *b, int len, int32_t src, int32_t prod) { add_hits(a, pc, b, len, src, prod, 1); }
void dp_ramarch_add_static(DpRamArch *a, uint32_t pc, const uint8_t *b, int len) { add_hits(a, pc, b, len, -1, -1, 0); }
int dp_ramarch_has(const DpRamArch *a, uint32_t pc, const uint8_t *b, int len) {
    return a->cap && slot((DpRamArch *)a, key_of(pc, b, len > 10 ? 10 : len))->key != 0;
}
void dp_ramarch_merge(DpRamArch *d, const DpRamArch *s) {
    for (uint32_t i = 0; i < s->cap; i++)
        if (s->e[i].key && s->e[i].len) add_hits(d, s->e[i].pc, s->e[i].b, s->e[i].len, s->e[i].src, s->e[i].prod, s->e[i].hits);
}
static int cmp(const void *x, const void *y) {
    const DpRamEntry *a = x, *b = y;
    if (a->pc != b->pc) return a->pc < b->pc ? -1 : 1;
    return memcmp(a->b, b->b, 10);
}
void dp_ramarch_write_cov(const DpRamArch *a, FILE *out) {
    DpRamEntry *o = malloc(sizeof *o * (a->n ? a->n : 1));
    if (!o) return;
    uint32_t k = 0;
    for (uint32_t i = 0; i < a->cap; i++)
        if (a->e[i].key && a->e[i].len && a->e[i].src >= 0 && a->e[i].pc > 0xFFFFu) o[k++] = a->e[i];
    qsort(o, k, sizeof *o, cmp);
    for (uint32_t i = 0; i < k; i++) fprintf(out, "#ram %08x %06x\n", o[i].pc, (unsigned)o[i].src);
    free(o);
}
static int cmp_line(const void *x, const void *y) { return strcmp(x, y); }
void dp_ramarch_append_lines(const char *lines, const char *cov) {
    FILE *in = fopen(lines, "r");
    if (!in) return;
    char (*v)[32] = NULL, row[32];
    size_t n = 0, cap = 0;
    while (fgets(row, sizeof row, in)) {
        if (strncmp(row, "#ram ", 5) || !strchr(row, '\n')) continue;   // a torn line
        if (n == cap) {
            void *grown = realloc(v, (cap = cap ? cap * 2 : 1024) * sizeof *v);
            if (!grown) break;
            v = grown;
        }
        memcpy(v[n++], row, sizeof row);
    }
    fclose(in);
    FILE *out = n ? fopen(cov, "a") : NULL;
    if (out) {
        qsort(v, n, sizeof *v, cmp_line);
        for (size_t i = 0; i < n; i++)
            if (!i || strcmp(v[i], v[i - 1])) fputs(v[i], out);
        fclose(out);
    }
    free(v);
}
void dp_ramarch_write(const DpRamArch *a, FILE *out, const char *platform) {
    DpRamEntry *o = malloc(sizeof *o * (a->n ? a->n : 1));
    if (!o) return;
    uint32_t k = 0;
    for (uint32_t i = 0; i < a->cap; i++) if (a->e[i].key && a->e[i].len && !(a->e[i].pc & DP_RAM_COPROC)) o[k++] = a->e[i];
    qsort(o, k, sizeof *o, cmp);
    fprintf(out, "# deepeel rtcode v1 (%s): pc bytes hits rom_index(-1=unattached) producer(-1=none)\n", platform);
    for (uint32_t i = 0; i < k; i++) {
        fprintf(out, "%04x ", o[i].pc);
        for (int j = 0; j < o[i].len; j++) fprintf(out, "%02x", o[i].b[j]);
        fprintf(out, " %u %d %d\n", o[i].hits, o[i].src, o[i].prod);
    }
    free(o);
}
void dp_ramarch_free(DpRamArch *a) { free(a->e); memset(a, 0, sizeof *a); }
