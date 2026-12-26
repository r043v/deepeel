#define _GNU_SOURCE
#include "dsy4/reader.h"
#include <stdlib.h>
#include <string.h>
#include <zstd.h>

uint64_t dp_dsy_hash(const void *data, size_t len);   // desync.c: the writer's per-block hash (DSY4 verification)
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t le64(const uint8_t *p) { return le32(p) | (uint64_t)le32(p + 4) << 32; }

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
    fseek(r->f, r->data_off ? r->data_off : 9, SEEK_SET);   // just after the header
}
int dsy_seek(DsyReader *r, uint32_t frame) {
    if ((!r->idx || !r->nidx) && !r->in_progress && !r->idx_tried) dsy_rebuild_index(r);
    if (!r->idx || !r->nidx) return 0;
    unsigned k = 0;
    while (k + 1 < r->nidx && r->idx[k + 1].frame <= frame) k++;
    if (fseek(r->f, (long)r->idx[k].off, SEEK_SET)) return 0;
    dsy_rec_free(&r->base);
    r->last = 0;
    return 1;
}
int dsy_open(DsyReader *r, const char *path, int aligned_only) {
    memset(r, 0, sizeof *r);
    r->f = fopen(path, "rb"); r->path = path;
    if (!r->f) { perror(path); return 0; }
    fseek(r->f, 0, SEEK_END); r->size = ftell(r->f); fseek(r->f, 0, SEEK_SET);
    char m[4]; uint8_t h[9];
    if (!rd(r, m, 4) || memcmp(m, "DSY4", 4)) { fprintf(stderr, "%s: expected a DSY4 capture (the DSY1/2/3 formats are no longer supported)\n", path); fclose(r->f); r->f = NULL; return 0; }
    if (!rd(r, h, 9)) { fprintf(stderr, "%s: truncated DSY4 header\n", path); fclose(r->f); r->f = NULL; return 0; }
    r->aligned = h[0]; r->interval = le32(h + 1); r->metalen = le32(h + 5);
    if (r->metalen > (16u << 20) || ftell(r->f) + (long)r->metalen > r->size) { fprintf(stderr, "%s: bad DSY4 header\n", path); fclose(r->f); r->f = NULL; return 0; }
    r->meta = calloc(1, (size_t)r->metalen + 1);
    if (!r->meta || (r->metalen && !rd(r, r->meta, r->metalen))) { free(r->meta); r->meta = NULL; fclose(r->f); r->f = NULL; return 0; }
    r->data_off = ftell(r->f);
    if (aligned_only && !r->aligned) { fprintf(stderr, "%s: expected an aligned capture (completed movie frame boundaries)\n", path); free(r->meta); r->meta = NULL; fclose(r->f); r->f = NULL; return 0; }
    load_table(r);
    return 1;
}
void dsy_close(DsyReader *r) { if (r->f) fclose(r->f); r->f = NULL; free(r->meta); r->meta = NULL; free(r->idx); r->idx = NULL; r->nidx = 0; dsy_rec_free(&r->base); }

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

// One DSY4 block: name, u8 kind (0 full, 1 page delta, 2 unchanged), u8 codec (0 raw, 1 zstd), u32 len, u64 hash, then for kinds 0/1 u32 payload size
// (+ u32 packed size with codec 1) and the bytes.  A page delta is a bitmap of the 256-byte pages that changed, then those pages.
#define DSY4_PAGE 256u
static int blk4(DsyReader *r, DsyRec *rec, uint8_t *patched, uint32_t frame) {
    uint8_t nl, hb[14], pb[8]; char name[256];
    if (!rd(r, &nl, 1) || !nl || !rd(r, name, nl) || !rd(r, hb, 14)) return fail(r, rec, "truncated capture", 0, 1);
    name[nl] = 0;
    const uint8_t kind = hb[0], codec = hb[1]; const uint32_t len = le32(hb + 2); const uint64_t hash = le64(hb + 6);
    uint32_t plen = 0, clen = 0;
    if (kind > 2 || codec > 1 || len > (256u << 20) || nl >= DSY_NAME_MAX) return fail(r, rec, "invalid domain", frame, 0);
    if (kind != 2) {
        if (!rd(r, pb, 4) || (codec && !rd(r, pb + 4, 4))) return fail(r, rec, "truncated capture", 0, 1);
        plen = le32(pb); clen = codec ? le32(pb + 4) : plen;
        if (plen > (256u << 20) || clen > (256u << 20) || (kind == 0 && plen != len)) return fail(r, rec, "invalid domain", frame, 0);
    }
    for (unsigned j = 0; j < rec->n; j++) if (!strcmp(name, rec->b[j].name)) return fail(r, rec, "duplicate domain", frame, 0);
    int wanted = !r->want;
    for (int i = 0; !wanted && i < r->nwant; i++) wanted = !strcmp(r->want[i], name);
    if (!wanted) {
        if (clen && (ftell(r->f) + (long)clen > r->size || fseek(r->f, (long)clen, SEEK_CUR))) return fail(r, rec, "truncated domain", frame, 1);
        return 1;
    }
    uint8_t *buf = NULL, *z = NULL; const uint8_t *pl = NULL;
    if (kind != 2) {
        buf = malloc(clen ? clen : 1);
        if (!buf) return fail(r, rec, "out of memory", frame, 0);
        if (!rd(r, buf, clen)) { free(buf); return fail(r, rec, "truncated domain", frame, 1); }
        pl = buf;
        if (codec) {
            z = malloc(plen ? plen : 1);
            if (!z || ZSTD_decompress(z, plen, buf, clen) != plen) { free(buf); free(z); return fail(r, rec, "bad packed block", frame, 0); }
            pl = z;
        }
    }
    DsyBlk *b = &rec->b[rec->n];
    memcpy(b->name, name, (size_t)nl + 1); b->len = len; b->hash = hash; b->same = kind == 2; b->d = malloc(len ? len : 1);
    if (!b->d) { free(buf); free(z); return fail(r, rec, "out of memory", frame, 0); }
    rec->n++;
    if (kind == 0) memcpy(b->d, pl, len);
    else {
        DsyBlk *old = (DsyBlk *)dsy_find(&r->base, name);
        if (!old || old->len != len) { free(buf); free(z); return fail(r, rec, "diff without a base block", frame, 0); }
        if (kind == 1) {
            const uint32_t np = (len + DSY4_PAGE - 1) / DSY4_PAGE, bm = (np + 7) / 8;
            uint32_t at = bm; int bad = plen < bm;
            for (uint32_t p = 0; !bad && p < np; p++) {
                if (!(pl[p >> 3] >> (p & 7) & 1)) continue;
                const uint32_t o = p * DSY4_PAGE, n = len - o < DSY4_PAGE ? len - o : DSY4_PAGE;
                if (at + n > plen) { bad = 1; break; }
                for (uint32_t x = 0; x < n; x++) old->d[o + x] ^= pl[at + x];
                at += n;
            }
            if (bad || at != plen) { free(buf); free(z); return fail(r, rec, "bad page delta", frame, 0); }
        }
        memcpy(b->d, old->d, len);
        patched[rec->n - 1] = 1;
    }
    free(buf); free(z);
    if (r->verify && dp_dsy_hash(b->d, len) != hash) return fail(r, rec, "block hash mismatch (corrupted capture or writer bug)", frame, 0);
    return 1;
}
int dsy_next(DsyReader *r, DsyRec *rec) {
    memset(rec, 0, sizeof *rec);
    if (ftell(r->f) >= r->size) return 0;
    uint8_t h[6];
    if (!rd(r, h, 6)) return fail(r, rec, "truncated capture", 0, 1);
    uint32_t frame = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24; unsigned nb = h[4] | h[5] << 8;
    { uint8_t x[9]; if (!rd(r, x, 9)) return fail(r, rec, "truncated capture", 0, 1); rec->key = x[0] & 1; rec->tick = le64(x + 1); }
    if (r->check_order && frame <= r->last && r->last) { fprintf(stderr, "%s: out-of-order frame %u\n", r->path, frame); return -1; }
    rec->frame = frame; rec->b = calloc(nb ? nb : 1, sizeof *rec->b);
    uint8_t patched[UINT16_MAX + 1] = {0};   // record blocks whose base block was already updated in place
    if (!rec->b) return fail(r, rec, "out of memory", frame, 0);
    for (unsigned k = 0; k < nb; k++) {
        const int e = blk4(r, rec, patched, frame); if (e != 1) return e;
    }
    {   // the next record's diffs apply to this one: keep the base blocks, refresh the ones not patched in place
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

int dsy_next_hdr(DsyReader *r, DsyHdr *h) {
    memset(h, 0, sizeof *h);
    if (ftell(r->f) >= r->size) return 0;
    uint8_t x[15]; const long rec_at = ftell(r->f);
    if (!rd(r, x, 15)) return r->in_progress ? 0 : -1;
    h->frame = le32(x); const unsigned nb = x[4] | x[5] << 8; h->key = x[6] & 1; h->tick = le64(x + 7);
    for (unsigned k = 0; k < nb; k++) {
        uint8_t nl, hb[14], pb[8]; char name[256]; const long blk_at = ftell(r->f);
        if (!rd(r, &nl, 1) || !nl || !rd(r, name, nl) || !rd(r, hb, 14)) return r->in_progress ? 0 : -1;
        uint32_t clen = 0;
        if (hb[0] > 2 || hb[1] > 1) return -1;
        if (hb[0] != 2) {
            if (!rd(r, pb, 4) || (hb[1] && !rd(r, pb + 4, 4))) return r->in_progress ? 0 : -1;
            clen = hb[1] ? le32(pb + 4) : le32(pb);
            if (ftell(r->f) + (long)clen > r->size || fseek(r->f, (long)clen, SEEK_CUR)) return r->in_progress ? 0 : -1;
        }
        if (h->n < 64) { name[nl < DSY_NAME_MAX ? nl : DSY_NAME_MAX - 1] = 0; snprintf(h->b[h->n].name, DSY_NAME_MAX, "%s", name); h->b[h->n].kind = hb[0]; h->b[h->n].len = le32(hb + 2); h->b[h->n].hash = le64(hb + 6); h->b[h->n].stored = (uint32_t)(ftell(r->f) - blk_at); h->n++; }
    }
    h->stored = (uint32_t)(ftell(r->f) - rec_at);
    return 1;
}
int dsy_rebuild_index(DsyReader *r) {
    r->idx_tried = 1;
    if (r->idx) return r->idx != NULL;
    const long keep = ftell(r->f);
    unsigned cap = 256, n = 0;
    typeof(r->idx) ix = malloc(cap * sizeof *ix);
    if (!ix) return 0;
    fseek(r->f, r->data_off, SEEK_SET);
    for (;;) {
        const long at = ftell(r->f); DsyHdr h;
        if (dsy_next_hdr(r, &h) != 1) break;
        if (!h.key) continue;
        if (n == cap) { typeof(ix) nx = realloc(ix, (cap *= 2) * sizeof *ix); if (!nx) break; ix = nx; }
        ix[n].frame = h.frame; ix[n].off = (uint64_t)at; n++;
    }
    fseek(r->f, keep, SEEK_SET);
    if (!n) { free(ix); return 0; }
    r->idx = ix; r->nidx = n;
    return 1;
}
