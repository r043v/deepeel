#define _GNU_SOURCE
#include "dsy_reader.h"
#include <stdlib.h>
#include <string.h>
#include <lz4.h>

static int rd(DsyReader *r, void *p, size_t n) {
    if (ftell(r->f) + (long)n > r->size) return 0;
    return fread(p, 1, n, r->f) == n;
}
void dsy_rec_free(DsyRec *rec) { for (unsigned i = 0; i < rec->n; i++) free(rec->b[i].d); free(rec->b); memset(rec, 0, sizeof *rec); }
const DsyBlk *dsy_find(const DsyRec *rec, const char *name) { for (unsigned i = 0; i < rec->n; i++) if (!strcmp(rec->b[i].name, name)) return &rec->b[i]; return NULL; }

// footer: "DSIX", u32 count, {u32 frame, u64 offset}..., u64 table offset, "DSIX"; the records end where the table starts
static void load_table(DsyReader *r) {
    uint8_t t[12];
    if (r->size < 40 || fseek(r->f, r->size - 12, SEEK_SET) || fread(t, 1, 12, r->f) != 12 || memcmp(t + 8, "DSIX", 4)) goto out;
    uint64_t at = 0; for (int k = 7; k >= 0; k--) at = at << 8 | t[k];
    uint8_t h[8];
    if (at < 14 || at + 8 + 12 > (uint64_t)r->size || fseek(r->f, (long)at, SEEK_SET) || fread(h, 1, 8, r->f) != 8 || memcmp(h, "DSIX", 4)) goto out;
    unsigned n = h[4] | h[5] << 8 | h[6] << 16 | (uint32_t)h[7] << 24;
    if ((uint64_t)n * 12 + at + 8 + 12 != (uint64_t)r->size) goto out;
    r->idx = calloc(n ? n : 1, sizeof *r->idx);
    if (!r->idx) goto out;
    for (unsigned i = 0; i < n; i++) {
        uint8_t e[12];
        if (fread(e, 1, 12, r->f) != 12) { free(r->idx); r->idx = NULL; goto out; }
        r->idx[i].frame = e[0] | e[1] << 8 | e[2] << 16 | (uint32_t)e[3] << 24;
        r->idx[i].off = (uint64_t)(e[4] | e[5] << 8 | e[6] << 16 | (uint32_t)e[7] << 24) | (uint64_t)(e[8] | e[9] << 8 | e[10] << 16 | (uint32_t)e[11] << 24) << 32;
    }
    r->nidx = n; r->size = (long)at;   // the sequential reader stops before the table
out:
    fseek(r->f, 9, SEEK_SET);   // just after the DSY3 header
}
int dsy_seek(DsyReader *r, uint32_t frame) {
    if (!r->idx || !r->nidx) return 0;
    unsigned k = 0;
    while (k + 1 < r->nidx && r->idx[k + 1].frame <= frame) k++;
    if (fseek(r->f, (long)r->idx[k].off, SEEK_SET)) return 0;
    dsy_rec_free(&r->base);
    r->last = 0;
    return 1;
}
int dsy_open(DsyReader *r, const char *path, int version) {
    memset(r, 0, sizeof *r);
    r->f = fopen(path, "rb"); r->path = path;
    if (!r->f) { perror(path); return 0; }
    fseek(r->f, 0, SEEK_END); r->size = ftell(r->f); fseek(r->f, 0, SEEK_SET);
    char m[4];
    if (!rd(r, m, 4) || memcmp(m, "DSY", 3) || (m[3] < '1' || m[3] > '3') || (version && m[3] != '3' && m[3] != version)) {
        if (version) fprintf(stderr, "%s: expected DSY%c\n", path, version);
        else fprintf(stderr, "%s: expected DSY capture\n", path);
        fclose(r->f); r->f = NULL; return 0;
    }
    r->magic = m[3];
    if (m[3] == '3') {
        uint8_t h[5];
        if (!rd(r, h, 5)) { fprintf(stderr, "%s: truncated DSY3 header\n", path); fclose(r->f); r->f = NULL; return 0; }
        r->aligned = h[0]; r->interval = h[1] | h[2] << 8 | h[3] << 16 | (uint32_t)h[4] << 24;
        if (version && (version == '2') != (r->aligned != 0)) { fprintf(stderr, "%s: expected DSY%c\n", path, version); fclose(r->f); r->f = NULL; return 0; }   // DSY3 stands for DSY1 (free-running) or DSY2 (aligned)
        load_table(r);
    }
    return 1;
}
void dsy_close(DsyReader *r) { if (r->f) fclose(r->f); r->f = NULL; free(r->idx); r->idx = NULL; r->nidx = 0; dsy_rec_free(&r->base); }

int dsy_goto(DsyReader *r, uint32_t frame) {
    dsy_seek(r, frame);   // without a table the scan starts where the reader is
    for (;;) {
        uint8_t h[6]; const long at = ftell(r->f);
        if (at + 6 > r->size || fread(h, 1, 6, r->f) != 6) return 0;
        fseek(r->f, at, SEEK_SET);
        if ((uint32_t)(h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24) >= frame) return 1;
        DsyRec rec;
        if (dsy_next(r, &rec) != 1) return 0;
        dsy_rec_free(&rec);
    }
}
static int fail(DsyReader *r, DsyRec *rec, const char *what, uint32_t frame, int truncated) {
    dsy_rec_free(rec);
    if (r->in_progress && truncated) return 0;
    if (r->quiet) return -1;
    if (frame) fprintf(stderr, "%s: %s at frame %u\n", r->path, what, frame); else fprintf(stderr, "%s: %s\n", r->path, what);
    return -1;
}
int dsy_next(DsyReader *r, DsyRec *rec) {
    memset(rec, 0, sizeof *rec);
    if (ftell(r->f) >= r->size) return 0;
    uint8_t h[6];
    if (!rd(r, h, 6)) return fail(r, rec, "truncated capture", 0, 1);
    uint32_t frame = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24; unsigned nb = h[4] | h[5] << 8;
    if (r->check_order && frame <= r->last && r->last) { fprintf(stderr, "%s: out-of-order frame %u\n", r->path, frame); return -1; }
    rec->frame = frame; rec->b = calloc(nb ? nb : 1, sizeof *rec->b);
    uint8_t patched[UINT16_MAX + 1] = {0};   // record blocks whose base block was already updated in place
    if (!rec->b) return fail(r, rec, "out of memory", frame, 0);
    for (unsigned k = 0; k < nb; k++) {
        uint8_t nl, lb[4], kind = 0; char name[256];
        if (!rd(r, &nl, 1) || !rd(r, name, nl) || (r->magic == '3' && !rd(r, &kind, 1)) || !rd(r, lb, 4)) return fail(r, rec, "truncated capture", 0, 1);
        name[nl] = 0; uint32_t len = lb[0] | lb[1] << 8 | lb[2] << 16 | (uint32_t)lb[3] << 24;
        if (!nl || (r->strict ? nl >= 24 || strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.") != nl : nl >= DSY_NAME_MAX))
            return fail(r, rec, "invalid domain", frame, 0);
        if (r->strict) for (unsigned j = 0; j < rec->n; j++) if (!strcmp(name, rec->b[j].name)) return fail(r, rec, "duplicate domain", frame, 0);
        int wanted = !r->want;
        for (int i = 0; !wanted && i < r->nwant; i++) wanted = !strcmp(r->want[i], name);
        // Empty event logs are valid alongside a requested memory domain.
        if (r->strict ? len > (256u << 20) : (wanted && !len && !r->allow_empty)) return fail(r, rec, "invalid domain", frame, 0);
        uint8_t *z = NULL;   // kind 2: decompressed stream [inner kind byte][inner payload]
        uint32_t zlen = 0;   // its size (inner payload + the kind byte)
        if (kind == 2) {
            uint8_t cb[8];
            if (!rd(r, cb, 8)) return fail(r, rec, "truncated capture", 0, 1);
            const uint32_t clen = cb[0] | cb[1] << 8 | cb[2] << 16 | (uint32_t)cb[3] << 24;
            const uint32_t plen = cb[4] | cb[5] << 8 | cb[6] << 16 | (uint32_t)cb[7] << 24;
            if (!clen || clen > (256u << 20) || plen > (256u << 20)) return fail(r, rec, "invalid domain", frame, 0);
            uint8_t *cz = malloc(clen);
            z = malloc((size_t)plen + 1);
            if (!cz || !z) { free(cz); free(z); return fail(r, rec, "out of memory", frame, 0); }
            if (!rd(r, cz, clen) || LZ4_decompress_safe((const char *)cz, (char *)z, (int)clen, (int)plen + 1) != (int)plen + 1) {
                free(cz); free(z); return fail(r, rec, "truncated domain", frame, 1);
            }
            zlen = plen + 1;
            free(cz);
        }
        const int inner = kind == 2 ? z[0] : kind;
        if (inner == 1) {   // DSY3 diff: runs of changed bytes over the previous record's block
            const DsyBlk *old = wanted ? dsy_find(&r->base, name) : NULL;
            if (wanted && (!old || old->len != len)) { free(z); return fail(r, rec, "diff without a base block", frame, 0); }
            DsyBlk *b = NULL;
            if (wanted) {
                b = &rec->b[rec->n++];
                memcpy(b->name, name, (size_t)nl + 1); b->len = len; b->d = malloc(len ? len : 1);
                if (!b->d) { free(z); return fail(r, rec, "out of memory", frame, 0); }
                patched[rec->n - 1] = 1;   // the runs land in the base block (its buffer is kept); the record takes one copy at the end
            }
            if (kind == 1) {   // runs straight from the file
                uint8_t nb4[4];
                if (!rd(r, nb4, 4)) { free(z); return fail(r, rec, "truncated capture", 0, 1); }
                const uint32_t runs = nb4[0] | nb4[1] << 8 | nb4[2] << 16 | (uint32_t)nb4[3] << 24;
                for (uint32_t k2 = 0; k2 < runs; k2++) {
                    uint8_t rh[8];
                    if (!rd(r, rh, 8)) { free(z); return fail(r, rec, "truncated capture", 0, 1); }
                    uint32_t off = rh[0] | rh[1] << 8 | rh[2] << 16 | (uint32_t)rh[3] << 24, n = rh[4] | rh[5] << 8 | rh[6] << 16 | (uint32_t)rh[7] << 24;
                    if ((uint64_t)off + n > len) { free(z); return fail(r, rec, "bad diff run", frame, 0); }
                    if (ftell(r->f) + (long)n > r->size) { free(z); return fail(r, rec, "truncated diff run", frame, 1); }
                    if (b) { if (fread(old->d + off, 1, n, r->f) != n) { free(z); return fail(r, rec, "truncated domain", frame, 1); } }
                    else fseek(r->f, (long)n, SEEK_CUR);
                }
            } else {   // packed runs (kind 2): u32 count + entries inside the LZ4 stream
                const uint8_t *s = z + 1;
                const uint8_t *end = z + zlen;
                if (zlen < 5) { free(z); return fail(r, rec, "invalid domain", frame, 0); }
                const uint32_t runs = s[0] | s[1] << 8 | s[2] << 16 | (uint32_t)s[3] << 24;
                s += 4;
                for (uint32_t k2 = 0; k2 < runs; k2++) {
                    if (s + 8 > end) { free(z); return fail(r, rec, "bad diff run", frame, 0); }
                    const uint32_t off = s[0] | s[1] << 8 | s[2] << 16 | (uint32_t)s[3] << 24, n = s[4] | s[5] << 8 | s[6] << 16 | (uint32_t)s[7] << 24;
                    s += 8;
                    if ((uint64_t)off + n > len || s + n > end) { free(z); return fail(r, rec, "bad diff run", frame, 0); }
                    if (b) memcpy(old->d + off, s, n);
                    s += n;
                }
            }
            free(z);
            if (b) memcpy(b->d, old->d, len);
            continue;
        }
        const uint8_t *payload = kind == 2 ? z + 1 : NULL;
        if (!payload && ftell(r->f) + (long)len > r->size) return fail(r, rec, "truncated domain", frame, 1);
        if (payload && zlen - 1 < len) return fail(r, rec, "invalid domain", frame, 0);
        if (!wanted) { if (!payload) fseek(r->f, (long)len, SEEK_CUR); free(z); continue; }
        DsyBlk *b = &rec->b[rec->n++]; memcpy(b->name, name, (size_t)nl + 1); b->len = len; b->d = malloc(len ? len : 1);
        if (!b->d) { free(z); return fail(r, rec, "out of memory", frame, 0); }
        if (payload) memcpy(b->d, payload, len);
        else if (len && fread(b->d, 1, len, r->f) != len) { free(z); return fail(r, rec, "truncated domain", frame, 1); }
        free(z);
    }
    if (r->magic == '3') {   // the next record's diffs apply to this one: keep the base blocks, refresh the ones not patched in place
        DsyBlk *nbk = calloc(rec->n ? rec->n : 1, sizeof *nbk);
        if (nbk) {
            for (unsigned i = 0; i < rec->n; i++) {
                DsyBlk *o = (DsyBlk *)dsy_find(&r->base, rec->b[i].name);
                if (o && o->len == rec->b[i].len) { nbk[i] = *o; o->d = NULL; if (!patched[i]) memcpy(nbk[i].d, rec->b[i].d, rec->b[i].len); continue; }
                nbk[i] = rec->b[i]; nbk[i].d = malloc(rec->b[i].len ? rec->b[i].len : 1);
                if (nbk[i].d) memcpy(nbk[i].d, rec->b[i].d, rec->b[i].len);
            }
            dsy_rec_free(&r->base);
            r->base.n = rec->n; r->base.b = nbk;
        }
    }
    r->last = frame;
    return 1;
}
