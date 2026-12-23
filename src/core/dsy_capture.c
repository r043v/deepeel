// dsy_capture.c: what a deepeel machine puts in a DSY4 capture.  The format is libdsy4's (../desync); this file only knows DpMachine.
#define _GNU_SOURCE
#include "dsy_capture.h"
#include "dpmachine.h"
#include <stdlib.h>
#include <string.h>

void dp_dsy_sh2_stop(FILE *out, uint32_t pc, uint32_t pr, uint32_t r4)
{
    static const char *const names[] = {
        "library", "SelPart", "Format", "Stat", "Write", "Read", "Delete", "Dir",
        "Verify", "GetDate", "SetDate", "internal"
    };
    uint32_t offset = pc - 0x0007d700u;
    if (offset && !(offset & 1) && offset / 2 < sizeof names / sizeof *names)
        fprintf(out, "desync: unhandled Saturn HLE BUP[%u] %s pc=%08x pr=%08x r4=%08x\n",
                offset / 2, names[offset / 2], pc, pr, r4);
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

static _Thread_local uint32_t g_cap_frame;
static int domain_wanted(const char *name) { return dp_dsy_domain_wanted(name, g_cap_frame); }

int dp_dsy_capture(DpDsyWriter *w, DpMachine *m, uint32_t frame) {
    if (!m->dmap && !m->dump_dsy && (m->domains || m->events)) m->dmap = dp_dm_adopt(m);   // lists only: deepeel builds the map
    if (m->dmap && !w->hdr_done && !w->meta) {   // DSY4: the header carries the producer and the domain map (names, classes, levels)
        char *mb = NULL; size_t ms = 0; FILE *mf = open_memstream(&mb, &ms);
        if (mf) { fputs("producer=deepeel\n", mf); dp_dm_describe(m->dmap, mf); fclose(mf); w->meta = mb; w->metalen = (uint32_t)ms; }
    }
    if (m->dmap) {   // declared domains: assembled here, the field names written once beside the capture
        if (w->path && !w->named) {
            char np[1100]; snprintf(np, sizeof np, "%s.map", w->path);
            FILE *nf = fopen(np, "w");
            if (nf) { dp_dm_describe(m->dmap, nf); fclose(nf); }
            w->named = 1;
        }
        *dp_dm_aligned(m->dmap) = w->aligned;
        DpDomain d[64];
        g_cap_frame = frame;
        unsigned n = dp_dm_domains(m->dmap, d, 64, domain_wanted);
        const char *names[64]; const uint8_t *data[64]; uint32_t lens[64];
        for (unsigned i = 0; i < n; i++) { names[i] = d[i].name; data[i] = d[i].data; lens[i] = d[i].len; }
        const int ok = !dp_dm_failed(m->dmap) && dp_dsy_frame(w, frame, n, names, data, lens);
        dp_dm_done(m->dmap);
        return ok;
    }
    if (m->dump_dsy) return m->dump_dsy(m, w, frame);
    if (m->domains) {   // the machine's declared domains: one DSY block each
        DpDomain d[32];
        unsigned n = m->domains(m, d, 32);
        const char *names[32]; const uint8_t *data[32]; uint32_t lens[32];
        for (unsigned i = 0; i < n; i++) { names[i] = d[i].name; data[i] = d[i].data; lens[i] = d[i].len; }
        uint8_t evb[256 * 16]; DpEvent ev[256];
        if (m->events && n < 32) {
            unsigned ne = m->events(m, ev, 256);
            for (unsigned i = 0; i < ne; i++) {
                uint8_t *q = evb + i * 16; const uint32_t v[4] = { ev[i].clock, (uint32_t)ev[i].kind | (uint32_t)ev[i].arg << 16, ev[i].pc, ev[i].value };
                for (unsigned k = 0; k < 4; k++) { q[k * 4] = (uint8_t)v[k]; q[k * 4 + 1] = (uint8_t)(v[k] >> 8); q[k * 4 + 2] = (uint8_t)(v[k] >> 16); q[k * 4 + 3] = (uint8_t)(v[k] >> 24); }
            }
            names[n] = "events"; data[n] = evb; lens[n] = ne * 16; n++;
        }
        return dp_dsy_frame(w, frame, n, names, data, lens);
    }
    uint32_t len = m->work_ram_len;
    if (!len || !m->fetch) return dp_dsy_frame(w, frame, 0, NULL, NULL, NULL);
    const uint8_t *view = NULL;
    if (m->ram_view && m->ram_addr && m->ram_view_len >= len &&
        m->ram_addr(m, 0) == m->work_ram_base &&
        m->ram_addr(m, len - 1) == m->work_ram_base + len - 1)
        view = m->ram_view(m);
    uint8_t *copy = NULL;
    if (!view) {
        copy = malloc(len);
        if (!copy) return 0;
        if (m->fetch_n) m->fetch_n(m, m->work_ram_base, copy, len);   // one call when the machine can fill a run
        else for (uint32_t i = 0; i < len; i++) copy[i] = m->fetch(m, m->work_ram_base + i);
        view = copy;
    }
    const char *name = "wram";
    int ok = dp_dsy_frame(w, frame, 1, &name, &view, &len);
    free(copy);
    return ok;
}

