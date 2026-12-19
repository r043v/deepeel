// domain_map.c: gather plan for declared machine state (see domain_map.h).
#include "domain_map.h"
#include "select.h"
#include "typemap.h"
#include "dpmachine.h"
#include <stdlib.h>
#include <string.h>

enum { RUN_RAW, RUN_FIELD, RUN_PAD, RUN_AT, RUN_VAR, RUN_FILL, RUN_VIEW };
typedef struct { uint8_t kind, sw, dw, be; const void *p; const void *const *pp; const size_t *plen; uint32_t len, off; uint32_t n, stride; DpDmFill fill; DpDmView view; void *ctx; } Run;
typedef struct { char name[32]; uint32_t off, len; } Field;
typedef int (*PreFn)(void *);

struct DpDm {
    char name[24];
    Run *run; unsigned nrun, crun;
    Field *fld; unsigned nfld, cfld;
    uint32_t size;                 // fixed part, bytes
    int be;                        // current declaration byte order
    const int *when, *unless;      // present only while *when != 0 / *unless == 0
    PreFn pre; void *pre_ctx;
    uint8_t *buf; size_t cap;      // assembled form (unused when the domain is one raw run)
    int var;                       // a variable-length run ends the domain
    char classes[64]; int level, tagged;   // selector tags (dp_dm_tag)
    int keep_empty;                // a variable-length domain stays present when it is empty (a zero-length block)
};
struct DpDomainMap {
    DpDm **dm; unsigned n, c;
    int aligned;                   // the capture being written is aligned (DSY2/3 "aligned" flag): set by the writer before each gather
    uint64_t epoch; PreFn last_fn; void *last_ctx; uint64_t last_epoch;
    void (*after)(void *); void *after_ctx; int failed;
    DpTypes *types;                // typed contents (dp_dm_types)
};

DpDomainMap *dp_dm_new(void) { return calloc(1, sizeof(DpDomainMap)); }
void dp_dm_free(DpDomainMap *m) {
    if (!m) return;
    for (unsigned i = 0; i < m->n; i++) { free(m->dm[i]->run); free(m->dm[i]->fld); free(m->dm[i]->buf); free(m->dm[i]); }
    free(m->dm); dp_types_free(m->types); free(m);
}
int dp_dm_types(DpDomainMap *m, const char *text) { if (!m->types) m->types = dp_types_new(); return m->types ? dp_types_text(m->types, text) : 0; }
const DpTypes *dp_dm_types_of(const DpDomainMap *m) { return m->types; }
DpDm *dp_dm_domain(DpDomainMap *m, const char *name) {
    for (unsigned i = 0; i < m->n; i++) if (!strcmp(m->dm[i]->name, name)) return m->dm[i];
    if (m->n == m->c) {
        DpDm **d = realloc(m->dm, (m->c ? m->c * 2 : 32) * sizeof *d);
        if (!d) return NULL;
        m->dm = d; m->c = m->c ? m->c * 2 : 32;
    }
    DpDm *z = calloc(1, sizeof *z);
    if (!z) return NULL;
    snprintf(z->name, sizeof z->name, "%s", name);
    return m->dm[m->n++] = z;
}
void dp_dm_order(DpDm *z, int be) { z->be = be != 0; }
void dp_dm_pre(DpDm *z, int (*fn)(void *), void *ctx) { z->pre = fn; z->pre_ctx = ctx; }
void dp_dm_when(DpDm *z, const int *flag) { z->when = flag; }
void dp_dm_unless(DpDm *z, const int *flag) { z->unless = flag; }
int *dp_dm_aligned(DpDomainMap *m) { return &m->aligned; }

static int add_field(DpDm *z, const char *name, uint32_t len) {
    if (z->nfld == z->cfld) {
        Field *f = realloc(z->fld, (z->cfld ? z->cfld * 2 : 16) * sizeof *f);
        if (!f) return 0;
        z->fld = f; z->cfld = z->cfld ? z->cfld * 2 : 16;
    }
    Field *f = &z->fld[z->nfld++];
    snprintf(f->name, sizeof f->name, "%s", name ? name : "");
    f->off = z->size; f->len = len;
    return 1;
}
static Run *add_run(DpDm *z) {
    if (z->var) return NULL;   // nothing follows a variable-length run
    if (z->nrun == z->crun) {
        Run *r = realloc(z->run, (z->crun ? z->crun * 2 : 16) * sizeof *r);
        if (!r) return NULL;
        z->run = r; z->crun = z->crun ? z->crun * 2 : 16;
    }
    Run *r = &z->run[z->nrun++];
    memset(r, 0, sizeof *r);
    r->off = z->size;
    return r;
}
static int host_le(void) { const uint16_t one = 1; return *(const uint8_t *)&one == 1; }
// a run of memory that is already in the stored form: merge with the previous one when the bytes are contiguous
static int raw_run(DpDm *z, const char *name, const void *p, uint32_t len) {
    if (!len) return add_field(z, name, 0);
    if (!add_field(z, name, len)) return 0;
    Run *l = z->nrun ? &z->run[z->nrun - 1] : NULL;
    if (l && l->kind == RUN_RAW && (const uint8_t *)l->p + l->len == (const uint8_t *)p) { l->len += len; z->size += len; return 1; }
    Run *r = add_run(z);
    if (!r) { z->nfld--; return 0; }
    r->kind = RUN_RAW; r->p = p; r->len = len; z->size += len;
    return 1;
}
int dp_dm_bytes(DpDm *z, const char *name, const void *p, uint32_t len) { return raw_run(z, name, p, len); }
int dp_dm_field(DpDm *z, const char *name, const void *p, unsigned sw, unsigned dw) {
    if (!sw || sw > 8 || !dw || dw > 8) return 0;
    if (sw == dw && (dw == 1 || z->be == !host_le())) return raw_run(z, name, p, dw);
    return dp_dm_strided(z, name, p, sw, dw, 1, 0);
}
int dp_dm_array(DpDm *z, const char *name, const void *p, unsigned w, unsigned count) {
    if (!w || w > 8 || !count) return 0;
    if (w == 1 || z->be == !host_le()) return raw_run(z, name, p, w * count);
    return dp_dm_strided(z, name, p, w, w, count, w);
}
int dp_dm_strided(DpDm *z, const char *name, const void *p, unsigned sw, unsigned dw, unsigned count, unsigned stride) {
    if (!sw || sw > 8 || !dw || dw > 8 || !count) return 0;
    if (!add_field(z, name, dw * count)) return 0;
    Run *r = add_run(z);
    if (!r) { z->nfld--; return 0; }
    r->kind = RUN_FIELD; r->p = p; r->sw = (uint8_t)sw; r->dw = (uint8_t)dw; r->be = (uint8_t)z->be; r->n = count; r->stride = stride ? stride : sw;
    r->len = dw * count; z->size += r->len;
    return 1;
}
int dp_dm_bytes_at(DpDm *z, const char *name, const void *const *pp, uint32_t len) {
    if (!add_field(z, name, len)) return 0;
    Run *r = add_run(z);
    if (!r) { z->nfld--; return 0; }
    r->kind = RUN_AT; r->pp = pp; r->len = len; z->size += len;
    return 1;
}
int dp_dm_bytes_var(DpDm *z, const char *name, const void *const *pp, const size_t *len) {
    if (!add_field(z, name, 0)) return 0;
    Run *r = add_run(z);
    if (!r) { z->nfld--; return 0; }
    r->kind = RUN_VAR; r->pp = pp; r->plen = len; z->var = 1;
    return 1;
}
int dp_dm_fill(DpDm *z, const char *name, uint32_t len, DpDmFill fn, void *ctx) {
    if (!fn || !len || !add_field(z, name, len)) return 0;
    Run *r = add_run(z);
    if (!r) { z->nfld--; return 0; }
    r->kind = RUN_FILL; r->len = len; r->fill = fn; r->ctx = ctx; z->size += len;
    return 1;
}
int dp_dm_view(DpDm *z, const char *name, DpDmView fn, void *ctx) {
    if (!fn || !add_field(z, name, 0)) return 0;
    Run *r = add_run(z);
    if (!r) { z->nfld--; return 0; }
    r->kind = RUN_VIEW; r->view = fn; r->ctx = ctx; z->var = 1;
    return 1;
}
int dp_dm_pad(DpDm *z, unsigned n) {
    if (!n) return 1;
    if (!add_field(z, "pad", n)) return 0;
    Run *r = add_run(z);
    if (!r) { z->nfld--; return 0; }
    r->kind = RUN_PAD; r->len = n; z->size += n;
    return 1;
}

static uint64_t load(const uint8_t *p, unsigned w) {   // host-order value of w bytes
    uint64_t v = 0;
    memcpy(&v, p, w);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    v >>= 8 * (8 - w);
#endif
    return v;
}
static unsigned gather(DpDm *z, const uint8_t **data) {
    if (z->nrun == 1 && z->run[0].kind == RUN_RAW) { *data = z->run[0].p; return z->run[0].len; }   // in place, no copy
    if (z->nrun == 1 && z->run[0].kind == RUN_AT) { *data = z->run[0].pp ? *z->run[0].pp : NULL; return *data ? z->run[0].len : 0; }
    size_t total = z->size, vlen = 0; const void *vp = NULL;
    if (z->var) {
        const Run *l = &z->run[z->nrun - 1];
        if (l->kind == RUN_VIEW) {
            vp = l->view(l->ctx, &vlen);
            if (!vp) vlen = 0;
            if (z->nrun == 1) { *data = vp; return (unsigned)vlen; }   // alone: in place
        } else vlen = *l->plen;
        total += vlen;
    }
    if (total > z->cap) {
        uint8_t *b = realloc(z->buf, total + (total >> 1) + 64);
        if (!b) return 0;
        z->buf = b; z->cap = total + (total >> 1) + 64;
    }
    uint8_t *o = z->buf;
    for (unsigned i = 0; i < z->nrun; i++) {
        const Run *r = &z->run[i];
        switch (r->kind) {
        case RUN_RAW: memcpy(o, r->p, r->len); o += r->len; break;
        case RUN_AT: if (*r->pp) memcpy(o, *r->pp, r->len); else memset(o, 0, r->len); o += r->len; break;
        case RUN_PAD: memset(o, 0, r->len); o += r->len; break;
        case RUN_VAR: { const size_t n = *r->plen; if (n) memcpy(o, *r->pp, n); o += n; break; }
        case RUN_VIEW: if (vlen) memcpy(o, vp, vlen); o += vlen; break;
        case RUN_FILL: { memset(o, 0, r->len); r->fill(r->ctx, o, r->len); o += r->len; break; }
        case RUN_FIELD:
            for (uint32_t k = 0; k < r->n; k++) {
                const uint64_t v = load((const uint8_t *)r->p + (size_t)k * r->stride, r->sw);
                for (unsigned b = 0; b < r->dw; b++) *o++ = (uint8_t)(v >> 8 * (r->be ? r->dw - 1 - b : b));
            }
            break;
        }
    }
    *data = z->buf;
    return (unsigned)(o - z->buf);
}

unsigned dp_dm_domains(DpDomainMap *m, DpDomain *out, unsigned max, int (*wanted)(const char *)) {
    unsigned n = 0;
    m->epoch++;
    for (unsigned i = 0; i < m->n && n < max; i++) {
        DpDm *z = m->dm[i];
        if (!z->nrun || (z->when && !*z->when) || (z->unless && *z->unless) || (wanted && !wanted(z->name))) continue;
        if (z->pre && !(z->pre == m->last_fn && z->pre_ctx == m->last_ctx && m->last_epoch == m->epoch)) {
            if (!z->pre(z->pre_ctx)) { m->failed = 1; continue; }
            m->last_fn = z->pre; m->last_ctx = z->pre_ctx; m->last_epoch = m->epoch;
        }
        const uint8_t *d = NULL;
        const unsigned len = gather(z, &d);
        if ((!d && len) || (z->var && !len && !z->keep_empty)) continue;
        out[n++] = (DpDomain){ z->name, d, len };
    }
    return n;
}

void dp_dm_after(DpDomainMap *m, void (*fn)(void *), void *ctx) { m->after = fn; m->after_ctx = ctx; }
int dp_dm_failed(const DpDomainMap *m) { return m->failed; }
void dp_dm_done(DpDomainMap *m) { if (m->after) m->after(m->after_ctx); m->failed = 0; }

int dp_dm_describe(const DpDomainMap *m, FILE *out) {
    for (unsigned i = 0; i < m->n; i++)
        if (m->dm[i]->tagged && fprintf(out, "#tag\t%s\t%s\t%s\n", m->dm[i]->name, m->dm[i]->classes, dp_sel_level_name(m->dm[i]->level)) < 0) return 0;
    for (unsigned i = 0; i < m->n; i++)
        for (unsigned k = 0; k < m->dm[i]->nfld; k++) {
            const Field *f = &m->dm[i]->fld[k];
            if (fprintf(out, "%s\t%u\t%u\t%s\n", m->dm[i]->name, f->off, f->len, f->name) < 0) return 0;
        }
    return dp_types_emit(m->types, out);
}

struct DpDmNames { DpTypes *ty; unsigned n; struct { char dom[24]; uint32_t off, len; char name[32]; } *e; };
static void names_line(DpDmNames *t, unsigned *cap, const char *line) {
    char dom[24], name[32]; unsigned off, len;
    if (line[0] == '#') { if (!t->ty) t->ty = dp_types_new(); if (t->ty) dp_types_line(t->ty, line); return; }
    if (sscanf(line, "%23[^\t]\t%u\t%u\t%31[^\n]", dom, &off, &len, name) != 4) return;
    if (t->n == *cap) { void *e = realloc(t->e, (*cap = *cap ? *cap * 2 : 128) * sizeof *t->e); if (!e) return; t->e = e; }
    memcpy(t->e[t->n].dom, dom, sizeof dom); t->e[t->n].off = off; t->e[t->n].len = len; memcpy(t->e[t->n].name, name, sizeof name);
    t->n++;
}
static DpDmNames *names_done(DpDmNames *t) { if (t && !t->n && !dp_types_count(t->ty)) { dp_dm_names_free(t); return NULL; } return t; }
DpDmNames *dp_dm_names_load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    DpDmNames *t = calloc(1, sizeof *t);
    unsigned cap = 0; char line[256];
    while (t && fgets(line, sizeof line, f)) names_line(t, &cap, line);
    fclose(f);
    return names_done(t);
}
DpDmNames *dp_dm_names_parse(const char *text) {
    DpDmNames *t = calloc(1, sizeof *t); unsigned cap = 0; char line[256];
    while (t && text && *text) {
        size_t l = strcspn(text, "\n"); if (l >= sizeof line) l = sizeof line - 1;
        memcpy(line, text, l); line[l] = 0; names_line(t, &cap, line);
        text += strcspn(text, "\n"); if (*text) text++;
    }
    return names_done(t);
}
const DpTypes *dp_dm_names_types(const DpDmNames *t) { return t ? t->ty : NULL; }
const char *dp_dm_names_at(const DpDmNames *t, const char *domain, uint32_t off, uint32_t *field_off) {
    if (!t) return NULL;
    for (unsigned i = 0; i < t->n; i++)
        if (!strcmp(t->e[i].dom, domain) && off >= t->e[i].off && off < t->e[i].off + t->e[i].len) { if (field_off) *field_off = t->e[i].off; return t->e[i].name; }
    return NULL;
}
void dp_dm_names_free(DpDmNames *t) { if (t) { dp_types_free(t->ty); free(t->e); free(t); } }

void dp_dm_keep_empty(DpDm *z) { z->keep_empty = 1; }
void dp_dm_tags(DpDomainMap *m, const DpDmTag *t, unsigned n) {
    for (unsigned k = 0; k < n; k++) for (unsigned i = 0; i < m->n; i++) if (!strcmp(m->dm[i]->name, t[k].domain)) dp_dm_tag(m->dm[i], t[k].classes, t[k].level);
}
void dp_dm_tag(DpDm *z, const char *classes, int level) {
    snprintf(z->classes, sizeof z->classes, "%s", classes ? classes : ""); z->level = level; z->tagged = 1;
    dp_sel_tag(z->name, z->classes, level);
}

// Adapter for machines that only list their memory areas (`domains`, `events`): every area becomes a view re-read through the machine at capture
// time, the event rows become one fixed-layout "events" domain.  The machine writes nothing else.
#define ADOPT_MAX 48
#define ADOPT_EVENTS 256
typedef struct { struct DpMachine *m; DpDomain d[ADOPT_MAX]; unsigned n; uint8_t ev[ADOPT_EVENTS * 16]; size_t evlen; } Adopt;
typedef struct { Adopt *a; unsigned idx; char name[24]; } AdoptSlot;
static int adopt_pre(void *c) { Adopt *a = c; a->n = a->m->domains(a->m, a->d, ADOPT_MAX); return 1; }
static const void *adopt_view(void *c, size_t *len) {
    AdoptSlot *s = c; Adopt *a = s->a;
    unsigned i = s->idx;
    if (i >= a->n || strcmp(a->d[i].name, s->name)) { for (i = 0; i < a->n && strcmp(a->d[i].name, s->name); i++) ; if (i >= a->n) { *len = 0; return NULL; } }
    *len = a->d[i].len;
    return a->d[i].data;
}
static int adopt_events_pre(void *c) {
    Adopt *a = c; DpEvent ev[ADOPT_EVENTS];
    const unsigned ne = a->m->events(a->m, ev, ADOPT_EVENTS);
    for (unsigned i = 0; i < ne; i++) {
        uint8_t *q = a->ev + i * 16; const uint32_t v[4] = { ev[i].clock, (uint32_t)ev[i].kind | (uint32_t)ev[i].arg << 16, ev[i].pc, ev[i].value };
        for (unsigned k = 0; k < 4; k++) for (unsigned b = 0; b < 4; b++) q[k * 4 + b] = (uint8_t)(v[k] >> (8 * b));
    }
    a->evlen = (size_t)ne * 16;
    return 1;
}
static const void *adopt_events_view(void *c, size_t *len) { Adopt *a = c; *len = a->evlen; return a->ev; }

DpDm *dp_dm_machine_events(DpDomainMap *map, struct DpMachine *m) {
    if (!m->events) return NULL;
    Adopt *a = calloc(1, sizeof *a);
    if (!a) return NULL;
    a->m = m;
    DpDm *z = dp_dm_domain(map, "events");
    dp_dm_pre(z, adopt_events_pre, a);
    dp_dm_view(z, "events", adopt_events_view, a);
    dp_dm_keep_empty(z);
    return z;
}

DpDomainMap *dp_dm_adopt(struct DpMachine *m) {
    if (!m || (!m->domains && !m->events)) return NULL;
    DpDomainMap *map = dp_dm_new();
    Adopt *a = calloc(1, sizeof *a);
    AdoptSlot *slots = calloc(ADOPT_MAX, sizeof *slots);
    if (!map || !a || !slots) { free(a); free(slots); dp_dm_free(map); return NULL; }
    a->m = m;
    if (m->domains) {
        adopt_pre(a);   // the names are learnt once, from the first listing
        for (unsigned i = 0; i < a->n; i++) {
            DpDm *z = dp_dm_domain(map, a->d[i].name);
            slots[i] = (AdoptSlot){ a, i, "" }; snprintf(slots[i].name, sizeof slots[i].name, "%s", a->d[i].name);
            dp_dm_pre(z, adopt_pre, a);
            dp_dm_view(z, a->d[i].name, adopt_view, &slots[i]);
            dp_dm_keep_empty(z);
        }
    }
    dp_dm_machine_events(map, m);
    return map;   // a and slots live as long as the machine (a capture runs for the whole session)
}
