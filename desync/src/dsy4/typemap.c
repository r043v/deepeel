// typemap.c: see typemap.h.
#include "dsy4/typemap.h"
#include "dsy4/select.h"
#include <stdlib.h>
#include <string.h>

typedef struct { char name[24]; uint16_t byteoff, wordsize, lo, width; int8_t level; } Fld;
typedef struct { char name[24]; uint32_t size; Fld *f; unsigned nf, cf; } Type;
typedef struct { char dom[24], name[24], type[24]; uint32_t off, count, stride; char access[4]; Type *ty; } At;
typedef struct { char dom[24]; uint32_t base; } Base;
struct DpTypes { Type *ty; unsigned nt, ct; At *at; unsigned na, ca; Base *bs; unsigned nb, cb; };

DpTypes *dp_types_new(void) { return calloc(1, sizeof(DpTypes)); }
void dp_types_free(DpTypes *t) {
    if (!t) return;
    for (unsigned i = 0; i < t->nt; i++) free(t->ty[i].f);
    free(t->ty); free(t->at); free(t->bs); free(t);
}
unsigned dp_types_count(const DpTypes *t) { return t ? t->na : 0; }

static Type *find_type(DpTypes *t, const char *n) { for (unsigned i = 0; i < t->nt; i++) if (!strcmp(t->ty[i].name, n)) return &t->ty[i]; return NULL; }
#define GROW(arr, n, c) do { if ((n) == (c)) { void *p_ = realloc(arr, ((c) = (c) ? (c) * 2 : 16) * sizeof *(arr)); if (!p_) return 0; (arr) = p_; } } while (0)

int dp_types_line(DpTypes *t, const char *line) {
    char a[24], b[24], c[24], d[24], lv[16] = "info"; unsigned long v1, v2, v3, v4, v5; unsigned long cnt, stride;
    while (*line == ' ') line++;
    if (!strncmp(line, "#base\t", 6) || !strncmp(line, "#base ", 6)) {
        if (sscanf(line + 6, "%23s %lx", a, &v1) != 2) return 0;
        GROW(t->bs, t->nb, t->cb); snprintf(t->bs[t->nb].dom, sizeof t->bs[t->nb].dom, "%s", a); t->bs[t->nb++].base = (uint32_t)v1 & 0x1fffffffu; return 1;
    }
    if (!strncmp(line, "#type", 5) && (line[5] == '\t' || line[5] == ' ')) {
        if (sscanf(line + 6, "%23s %lu", a, &v1) != 2 || !v1) return 0;
        if (find_type(t, a)) return 0;
        GROW(t->ty, t->nt, t->ct); Type *ty = &t->ty[t->nt++]; memset(ty, 0, sizeof *ty);
        snprintf(ty->name, sizeof ty->name, "%s", a); ty->size = (uint32_t)v1; return 1;
    }
    if (!strncmp(line, "#f", 2) && (line[2] == '\t' || line[2] == ' ')) {
        if (!t->nt || sscanf(line + 3, "%23s %lu %lu %lu %lu %15s", a, &v1, &v2, &v3, &v4, lv) < 5) return 0;
        Type *ty = &t->ty[t->nt - 1];
        if (v2 < 1 || v2 > 8 || v1 + v2 > ty->size || v4 < 1 || v3 + v4 > v2 * 8) return 0;
        GROW(ty->f, ty->nf, ty->cf); Fld *f = &ty->f[ty->nf++];
        snprintf(f->name, sizeof f->name, "%s", a); f->byteoff = (uint16_t)v1; f->wordsize = (uint16_t)v2; f->lo = (uint16_t)v3; f->width = (uint16_t)v4; f->level = (int8_t)dp_sel_level(lv, DP_LV_INFO);
        return 1;
    }
    if (!strncmp(line, "#at", 3) && (line[3] == '\t' || line[3] == ' ')) {
        char ac[8] = "cfg";
        if (sscanf(line + 4, "%23s %lx %23s %23s %lu %lu %7s", a, &v1, b, c, &cnt, &stride, ac) < 6) return 0;
        (void)d; (void)v5;
        GROW(t->at, t->na, t->ca); At *p = &t->at[t->na++]; memset(p, 0, sizeof *p);
        snprintf(p->dom, sizeof p->dom, "%s", a); p->off = (uint32_t)v1; snprintf(p->name, sizeof p->name, "%s", b); snprintf(p->type, sizeof p->type, "%s", c);
        p->count = cnt ? (uint32_t)cnt : 1; p->stride = (uint32_t)stride; snprintf(p->access, sizeof p->access, "%s", ac);
        return 1;
    }
    return 0;
}
int dp_types_text(DpTypes *t, const char *text) {
    int n = 0; char line[256];
    while (*text) {
        size_t l = strcspn(text, "\n"); if (l >= sizeof line) l = sizeof line - 1;
        memcpy(line, text, l); line[l] = 0; n += dp_types_line(t, line);
        text += strcspn(text, "\n"); if (*text) text++;
    }
    return n;
}
static void bind(DpTypes *t) { for (unsigned i = 0; i < t->na; i++) if (!t->at[i].ty) { t->at[i].ty = find_type(t, t->at[i].type); if (t->at[i].ty && !t->at[i].stride) t->at[i].stride = t->at[i].ty->size; } }

int dp_types_emit(const DpTypes *t, FILE *out) {
    if (!t) return 1;
    for (unsigned i = 0; i < t->nb; i++) if (fprintf(out, "#base\t%s\t0x%x\n", t->bs[i].dom, t->bs[i].base) < 0) return 0;
    for (unsigned i = 0; i < t->nt; i++) {
        const Type *ty = &t->ty[i]; if (fprintf(out, "#type\t%s\t%u\n", ty->name, ty->size) < 0) return 0;
        for (unsigned k = 0; k < ty->nf; k++) { const Fld *f = &ty->f[k]; if (fprintf(out, "#f\t%s\t%u\t%u\t%u\t%u\t%s\n", f->name, f->byteoff, f->wordsize, f->lo, f->width, dp_sel_level_name(f->level)) < 0) return 0; }
    }
    for (unsigned i = 0; i < t->na; i++) { const At *p = &t->at[i]; if (fprintf(out, "#at\t%s\t0x%x\t%s\t%s\t%u\t%u\t%s\n", p->dom, p->off, p->name, p->type, p->count, p->stride, p->access) < 0) return 0; }
    return 1;
}

static uint64_t word(const uint8_t *p, unsigned n) { uint64_t v = 0; for (unsigned i = 0; i < n; i++) v = v << 8 | p[i]; return v; }
static uint64_t fval(const Fld *f, const uint8_t *rec) { return (word(rec + f->byteoff, f->wordsize) >> f->lo) & (f->width >= 64 ? ~0ull : ((1ull << f->width) - 1)); }

// the placement holding `off` of `domain`; *rec = the offset inside its record, *idx = the record index
static const At *locate(const DpTypes *t, const char *domain, uint32_t off, uint32_t *rec, uint32_t *idx) {
    bind((DpTypes *)t);
    for (unsigned i = 0; i < t->na; i++) {
        const At *p = &t->at[i];
        if (!p->ty || strcmp(p->dom, domain) || off < p->off) continue;
        const uint32_t d = off - p->off, k = d / p->stride;
        if (k >= p->count || d % p->stride >= p->ty->size) continue;
        *rec = d % p->stride; *idx = k; return p;
    }
    return NULL;
}
const char *dp_types_label(const DpTypes *t, const char *domain, uint32_t off, const uint8_t *a, const uint8_t *b, uint32_t len, char *buf, size_t cap) {
    uint32_t ro, idx; const At *p;
    if (!t || !(p = locate(t, domain, off, &ro, &idx))) return NULL;
    const uint32_t rbase = off - ro;
    char *o = buf; size_t left = cap;
#define PUT(...) do { int n_ = snprintf(o, left, __VA_ARGS__); if (n_ < 0 || (size_t)n_ >= left) { o += left ? left - 1 : 0; left = left ? 1 : 0; } else { o += n_; left -= (size_t)n_; } } while (0)
    if (p->count > 1) PUT("%s[%u]", p->name, idx); else PUT("%s", p->name);
    unsigned shown = 0, overlap = 0;
    for (unsigned k = 0; k < p->ty->nf; k++) {
        const Fld *f = &p->ty->f[k];
        if (ro < f->byteoff || ro >= (unsigned)f->byteoff + f->wordsize) continue;
        overlap++;
        if (a && b && rbase + p->ty->size <= len) {
            const uint64_t x = fval(f, a + rbase), y = fval(f, b + rbase);
            if (x == y) continue;
            if (shown++ < 4) PUT("%s%s %llx->%llx", shown == 1 ? "." : ", ", f->name, (unsigned long long)x, (unsigned long long)y);
        } else if (shown++ < 4) PUT("%s%s", shown == 1 ? "." : ", ", f->name);
    }
    if (a && b && overlap && !shown) PUT(" (unnamed bits)");
    if (!strcmp(p->access, "vol")) PUT(" [volatile]"); else if (!strcmp(p->access, "w1c")) PUT(" [w1c]");
    return buf;
#undef PUT
}
const char *dp_types_addr(const DpTypes *t, uint32_t bus, char *buf, size_t cap, const char **access) {
    if (!t) return NULL;
    bind((DpTypes *)t); bus &= 0x1fffffffu;
    for (unsigned i = 0; i < t->na; i++) {
        const At *p = &t->at[i]; uint32_t base = 0; int have = 0;
        for (unsigned k = 0; k < t->nb; k++) if (!strcmp(t->bs[k].dom, p->dom)) { base = t->bs[k].base; have = 1; }
        if (!p->ty || !have) continue;
        const uint32_t lo = base + p->off;
        if (bus < lo) continue;
        const uint32_t d = bus - lo, k = d / p->stride;
        if (k >= p->count || d % p->stride >= p->ty->size) continue;
        if (p->count > 1) snprintf(buf, cap, "%s.%s[%u]", p->dom, p->name, k); else snprintf(buf, cap, "%s.%s", p->dom, p->name);
        if (access) *access = p->access;
        return buf;
    }
    return NULL;
}

static struct { char platform[16]; const char *text; } g_known[64];
static unsigned g_nknown;
void dp_types_register(const char *platform, const char *text) {
    for (unsigned i = 0; i < g_nknown; i++) if (!strcmp(g_known[i].platform, platform)) { g_known[i].text = text; return; }
    if (g_nknown == sizeof g_known / sizeof *g_known) return;
    snprintf(g_known[g_nknown].platform, sizeof g_known[0].platform, "%s", platform);
    g_known[g_nknown++].text = text;
}
const char *dp_platform_types(const char *platform) {
    for (unsigned i = 0; platform && i < g_nknown; i++) if (!strcmp(g_known[i].platform, platform)) return g_known[i].text;
    return NULL;
}
