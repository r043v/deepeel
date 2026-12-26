#include "dsy4/evlog.h"
#include "dsy4/select.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EV_MAXK 32
#define EV_MAXMEM 8
#define EV_MAXTRIG 16
struct DpEvLog {
    FILE *f; unsigned n; const DpEvKind *kinds; uint32_t mask; uint64_t from, to;
    unsigned nmem; struct { uint32_t lo, hi; } mem[EV_MAXMEM];
    unsigned ntrig, fired, fire_max;   // dump triggers (EVLOG_DUMP): a matching event calls the trigger hook
    struct { unsigned k; int has_range, has_v; uint32_t lo, hi, v; } trig[EV_MAXTRIG];
};
static void (*g_trigger)(const char *why);
void dp_evlog_set_trigger(void (*fn)(const char *why)) { g_trigger = fn; }

static const char *env2(const char *prefix, const char *name) { static char b[96]; snprintf(b, sizeof b, "%s%s", prefix, name); return getenv(b); }

DpEvLog *dp_evlog_open(const char *prefix, const char *platform, const DpEvKind *kinds, unsigned n) {
    const char *path = env2(prefix, "EVLOG"); if (!path || !*path) path = NULL;
    char dump[256]; { const char *d = env2(prefix, "EVLOG_DUMP"); snprintf(dump, sizeof dump, "%s", d ? d : ""); }   // env2 reuses its buffer
    if ((!path && !*dump) || n > EV_MAXK) return NULL;
    DpEvLog *l = calloc(1, sizeof *l); if (!l) return NULL;
    if (path) {
        l->f = strcmp(path, "-") ? fopen(path, "w") : stderr; if (!l->f) { free(l); return NULL; }
        if (l->f != stderr) setvbuf(l->f, NULL, _IOFBF, 1 << 20);
    }
    l->n = n; l->kinds = kinds; l->from = 0; l->to = ~0ull;
    const char *e = env2(prefix, "EVLOG_FRAMES"); if (e) { unsigned long long a, b; if (sscanf(e, "%llu:%llu", &a, &b) == 2) { l->from = a; l->to = b; } }
    e = env2(prefix, "EVLOG_KINDS"); if (!e || !*e) e = "#debug";
    if (path) for (unsigned k = 0; k < n; k++) if (dp_sel_match(e, kinds[k].name, kinds[k].classes, kinds[k].level, 0)) l->mask |= 1u << k;
    // EVLOG_DUMP=RULE[,RULE]: KIND (any event of it), KIND@LO-HI (its `a` word in a hex range), KIND=V (its `v` word); the first matches
    // call the trigger hook (a flight dump), at most EVLOG_DUMP_MAX times (default 3)
    l->fire_max = 3; e = env2(prefix, "EVLOG_DUMP_MAX"); if (e && *e) l->fire_max = (unsigned)strtoul(e, NULL, 0);
    for (char *p = dump, *next; *p && l->ntrig < EV_MAXTRIG; p = next) {
        next = strchr(p, ','); if (next) *next++ = 0; else next = p + strlen(p);
        char *at = strchr(p, '@'), *eq = strchr(p, '='); if (at) *at = 0; if (eq) *eq = 0;
        unsigned k = 0; while (k < n && strcmp(kinds[k].name, p)) k++;
        if (k == n) { fprintf(stderr, "deepeel: EVLOG_DUMP: unknown event kind '%s'\n", p); continue; }
        unsigned i = l->ntrig++; l->trig[i].k = k; l->mask |= 1u << k;
        if (at) { char *q; l->trig[i].lo = (uint32_t)strtoul(at + 1, &q, 16); l->trig[i].hi = *q == '-' ? (uint32_t)strtoul(q + 1, NULL, 16) : l->trig[i].lo; l->trig[i].has_range = 1; }
        if (eq) { l->trig[i].v = (uint32_t)strtoul(eq + 1, NULL, 16); l->trig[i].has_v = 1; }
    }
    if (!l->f) return l;
    e = env2(prefix, "EVLOG_MEM");
    if (e) { const char *p = e; while (*p && l->nmem < EV_MAXMEM) { char *q; unsigned long a = strtoul(p, &q, 16), len = *q == ':' ? strtoul(q + 1, &q, 16) : 1; l->mem[l->nmem].lo = (uint32_t)a; l->mem[l->nmem++].hi = (uint32_t)(a + (len ? len : 1)); if (*q != ',') break; p = q + 1; } }
    fprintf(l->f, "#evlog v1 platform=%s\n", platform ? platform : "-");
    for (unsigned k = 0; k < n; k++) fprintf(l->f, "#kind %s a=%s b=%s v=%s class=%s level=%s\n", kinds[k].name, kinds[k].a ? kinds[k].a : "-", kinds[k].b ? kinds[k].b : "-", kinds[k].v ? kinds[k].v : "-", kinds[k].classes && *kinds[k].classes ? kinds[k].classes : "-", dp_sel_level_name(kinds[k].level));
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
    for (unsigned i = 0; i < l->ntrig && l->fired < l->fire_max; i++) {
        if (l->trig[i].k != k || (l->trig[i].has_range && (a < l->trig[i].lo || a > l->trig[i].hi)) || (l->trig[i].has_v && v != l->trig[i].v)) continue;
        l->fired++;
        char why[96]; snprintf(why, sizeof why, "event-%s-f%llu-pc%08x-a%08x", l->kinds[k].name, (unsigned long long)frame, pc, a);
        if (g_trigger) g_trigger(why);
        break;
    }
    if (!l->f) return;
    fprintf(l->f, "ev f=%llu t=%llu x=%u k=%s pc=%08x a=%08x b=%08x v=%08x\n", (unsigned long long)frame, (unsigned long long)tick, cpu, l->kinds[k].name, pc, a, b, v);
}

void dp_evlog_close(DpEvLog *l) { if (!l) return; if (l->f != stderr) fclose(l->f); else fflush(l->f); free(l); }
