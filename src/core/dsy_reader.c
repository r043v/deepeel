#define _GNU_SOURCE
#include "dsy_reader.h"
#include <stdlib.h>
#include <string.h>

static int rd(DsyReader *r, void *p, size_t n) {
    if (ftell(r->f) + (long)n > r->size) return 0;
    return fread(p, 1, n, r->f) == n;
}
void dsy_rec_free(DsyRec *rec) { for (unsigned i = 0; i < rec->n; i++) free(rec->b[i].d); free(rec->b); memset(rec, 0, sizeof *rec); }
const DsyBlk *dsy_find(const DsyRec *rec, const char *name) { for (unsigned i = 0; i < rec->n; i++) if (!strcmp(rec->b[i].name, name)) return &rec->b[i]; return NULL; }

int dsy_open(DsyReader *r, const char *path, int version) {
    memset(r, 0, sizeof *r);
    r->f = fopen(path, "rb"); r->path = path;
    if (!r->f) { perror(path); return 0; }
    fseek(r->f, 0, SEEK_END); r->size = ftell(r->f); fseek(r->f, 0, SEEK_SET);
    char m[4];
    if (!rd(r, m, 4) || memcmp(m, "DSY", 3) || (m[3] != '1' && m[3] != '2') || (version && m[3] != version)) {
        fprintf(stderr, "%s: expected DSY%c\n", path, version ? version : '2'); fclose(r->f); r->f = NULL; return 0;
    }
    r->magic = m[3];
    return 1;
}
void dsy_close(DsyReader *r) { if (r->f) fclose(r->f); r->f = NULL; }

static int fail(DsyReader *r, DsyRec *rec, const char *what, uint32_t frame) {
    dsy_rec_free(rec);
    if (r->in_progress) return 0;
    if (r->quiet) return -1;
    if (frame) fprintf(stderr, "%s: %s at frame %u\n", r->path, what, frame); else fprintf(stderr, "%s: %s\n", r->path, what);
    return -1;
}
int dsy_next(DsyReader *r, DsyRec *rec) {
    memset(rec, 0, sizeof *rec);
    if (ftell(r->f) >= r->size) return 0;
    uint8_t h[6];
    if (!rd(r, h, 6)) return fail(r, rec, "truncated capture", 0);
    uint32_t frame = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24; unsigned nb = h[4] | h[5] << 8;
    if (r->check_order && frame <= r->last && r->last) { fprintf(stderr, "%s: out-of-order frame %u\n", r->path, frame); return -1; }
    rec->frame = frame; rec->b = calloc(nb ? nb : 1, sizeof *rec->b);
    for (unsigned k = 0; k < nb; k++) {
        uint8_t nl, lb[4]; char name[256];
        if (!rd(r, &nl, 1) || !rd(r, name, nl) || !rd(r, lb, 4)) return fail(r, rec, "truncated capture", 0);
        name[nl] = 0; uint32_t len = lb[0] | lb[1] << 8 | lb[2] << 16 | (uint32_t)lb[3] << 24;
        if (!nl || (r->strict ? nl >= 24 || strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.") != nl : nl >= DSY_NAME_MAX))
            return fail(r, rec, "invalid domain", frame);
        if (r->strict) for (unsigned j = 0; j < rec->n; j++) if (!strcmp(name, rec->b[j].name)) return fail(r, rec, "duplicate domain", frame);
        if (r->strict ? len > (256u << 20) : (!len && !r->allow_empty)) return fail(r, rec, "invalid domain", frame);
        if (ftell(r->f) + (long)len > r->size) return fail(r, rec, "truncated domain", frame);
        int wanted = !r->want;
        for (int i = 0; !wanted && i < r->nwant; i++) wanted = !strcmp(r->want[i], name);
        if (!wanted) { fseek(r->f, (long)len, SEEK_CUR); continue; }
        DsyBlk *b = &rec->b[rec->n++]; memcpy(b->name, name, (size_t)nl + 1); b->len = len; b->d = malloc(len ? len : 1);
        if (!b->d || (len && fread(b->d, 1, len, r->f) != len)) return fail(r, rec, "truncated domain", frame);
    }
    r->last = frame;
    return 1;
}
