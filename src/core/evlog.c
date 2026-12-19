#include "evlog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EV_MAXK 32
#define EV_MAXMEM 8
struct DpEvLog {
    FILE *f; unsigned n; const DpEvKind *kinds; uint32_t mask; uint64_t from, to;
    unsigned nmem; struct { uint32_t lo, hi; } mem[EV_MAXMEM];
};

static const char *env2(const char *prefix, const char *name) { static char b[96]; snprintf(b, sizeof b, "%s%s", prefix, name); return getenv(b); }

DpEvLog *dp_evlog_open(const char *prefix, const char *platform, const DpEvKind *kinds, unsigned n) {
    const char *path = env2(prefix, "EVLOG"); if (!path || !*path || n > EV_MAXK) return NULL;
    DpEvLog *l = calloc(1, sizeof *l); if (!l) return NULL;
    l->f = strcmp(path, "-") ? fopen(path, "w") : stderr; if (!l->f) { free(l); return NULL; }
    if (l->f != stderr) setvbuf(l->f, NULL, _IOFBF, 1 << 20);
    l->n = n; l->kinds = kinds; l->from = 0; l->to = ~0ull;
    const char *e = env2(prefix, "EVLOG_FRAMES"); if (e) { unsigned long long a, b; if (sscanf(e, "%llu:%llu", &a, &b) == 2) { l->from = a; l->to = b; } }
    e = env2(prefix, "EVLOG_KINDS");
    if (e && *e) {
        char *copy = strdup(e); for (char *t = strtok(copy, ","); t; t = strtok(NULL, ",")) for (unsigned k = 0; k < n; k++) if (!strcmp(t, kinds[k].name)) l->mask |= 1u << k;
        free(copy);
    } else for (unsigned k = 0; k < n; k++) if (!kinds[k].heavy) l->mask |= 1u << k;
    e = env2(prefix, "EVLOG_MEM");
    if (e) { const char *p = e; while (*p && l->nmem < EV_MAXMEM) { char *q; unsigned long a = strtoul(p, &q, 16), len = *q == ':' ? strtoul(q + 1, &q, 16) : 1; l->mem[l->nmem].lo = (uint32_t)a; l->mem[l->nmem++].hi = (uint32_t)(a + (len ? len : 1)); if (*q != ',') break; p = q + 1; } }
    fprintf(l->f, "#evlog v1 platform=%s\n", platform ? platform : "-");
    for (unsigned k = 0; k < n; k++) fprintf(l->f, "#kind %s a=%s b=%s v=%s\n", kinds[k].name, kinds[k].a ? kinds[k].a : "-", kinds[k].b ? kinds[k].b : "-", kinds[k].v ? kinds[k].v : "-");
    return l;
}

int dp_evlog_wants(const DpEvLog *l, unsigned k, uint64_t frame) { return l && (l->mask >> k & 1u) && frame >= l->from && frame <= l->to; }

int dp_evlog_mem_hit(const DpEvLog *l, uint32_t addr, unsigned width) {
    if (!l) return 0;
    for (unsigned i = 0; i < l->nmem; i++) if (addr < l->mem[i].hi && addr + width > l->mem[i].lo) return 1;
    return 0;
}

void dp_evlog_emit(DpEvLog *l, uint64_t frame, uint64_t tick, unsigned cpu, unsigned k, uint32_t pc, uint32_t a, uint32_t b, uint32_t v) {
    if (!l || k >= l->n) return;
    fprintf(l->f, "ev f=%llu t=%llu x=%u k=%s pc=%08x a=%08x b=%08x v=%08x\n", (unsigned long long)frame, (unsigned long long)tick, cpu, l->kinds[k].name, pc, a, b, v);
}

void dp_evlog_close(DpEvLog *l) { if (!l) return; if (l->f != stderr) fclose(l->f); else fflush(l->f); free(l); }
