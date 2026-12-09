// desync_hash.c: first-pass comparison on per-frame, per-domain hashes ("DSH1" files written by DEEPEEL_DSY_HASH, or DSY captures hashed on
// the fly).  It answers "where": the first frame and domain that differ, per domain, at a hash's cost; the full state of the window around it
// is then captured or read on demand (--from jumps through the DSY3 snapshot table).
#include "desync.h"
#include "dsy_reader.h"
#include <stdlib.h>
#include <string.h>

#define HMAX 64
typedef struct { uint32_t frame; unsigned n; char name[HMAX][DSY_NAME_MAX]; uint64_t h[HMAX]; } HRec;
typedef struct { FILE *f; int hash; DsyReader d; const char *const *want; int nwant; } HSrc;

static int wanted(const HSrc *s, const char *name) {
    if (!s->want) return 1;
    for (int i = 0; i < s->nwant; i++) if (!strcmp(s->want[i], name)) return 1;
    return 0;
}
static int hs_open(HSrc *s, const char *path, const char *const *want, int nwant) {
    memset(s, 0, sizeof *s); s->want = want; s->nwant = nwant;
    FILE *f = fopen(path, "rb"); char m[4];
    if (f && fread(m, 1, 4, f) == 4 && !memcmp(m, "DSH1", 4)) { s->f = f; s->hash = 1; return 1; }
    if (f) fclose(f);
    if (!dsy_open(&s->d, path, 0)) return 0;
    s->d.allow_empty = 1;
    return 1;   // every block is read: a hash needs them all, the filter applies to what is compared
}
static void hs_close(HSrc *s) { if (s->f) fclose(s->f); else dsy_close(&s->d); }
static int hs_next(HSrc *s, HRec *r) {   // 1 record, 0 end, -1 error
    r->n = 0;
    if (!s->hash) {
        DsyRec rec; int st = dsy_next(&s->d, &rec);
        if (st != 1) return st;
        r->frame = rec.frame;
        for (unsigned i = 0; i < rec.n && r->n < HMAX; i++) {
            snprintf(r->name[r->n], DSY_NAME_MAX, "%s", rec.b[i].name);
            r->h[r->n++] = dp_dsy_hash(rec.b[i].d, rec.b[i].len);
        }
        dsy_rec_free(&rec);
        return 1;
    }
    uint8_t h[6];
    if (fread(h, 1, 6, s->f) != 6) return 0;
    r->frame = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24;
    const unsigned nb = h[4] | h[5] << 8;
    for (unsigned i = 0; i < nb; i++) {
        uint8_t nl; char name[256]; uint64_t v;
        if (fread(&nl, 1, 1, s->f) != 1 || fread(name, 1, nl, s->f) != nl || fread(&v, 8, 1, s->f) != 1) return 0;
        if (r->n < HMAX && nl < DSY_NAME_MAX) { memcpy(r->name[r->n], name, nl); r->name[r->n][nl] = 0; r->h[r->n++] = v; }
    }
    return 1;
}
static int hs_goto(HSrc *s, uint32_t frame) {   // the next hs_next returns the first record at or after `frame`
    if (!s->hash) return dsy_goto(&s->d, frame);
    for (;;) {
        long at = ftell(s->f); uint8_t h[6];
        if (fread(h, 1, 6, s->f) != 6) return 0;
        if ((uint32_t)(h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24) >= frame) { fseek(s->f, at, SEEK_SET); return 1; }
        fseek(s->f, at, SEEK_SET);
        HRec skip; if (hs_next(s, &skip) != 1) return 0;
    }
}

int dp_dsy_is_hash(const char *path) {
    FILE *f = fopen(path, "rb"); char m[4]; int is = 0;
    if (f) { is = fread(m, 1, 4, f) == 4 && !memcmp(m, "DSH1", 4); fclose(f); }
    return is;
}

typedef struct { char name[DSY_NAME_MAX]; uint32_t first, last, count; } DomStat;

int dp_dsh_compare(const char *pa, const char *pb, const DpDsyOptions *o, FILE *out, uint32_t *compared) {
    HSrc a, b; HRec *ra = malloc(sizeof *ra), *rb = malloc(sizeof *rb);
    if (!ra || !rb || !hs_open(&a, pa, o->domains, o->domain_count)) { fprintf(out, "desync: cannot open %s\n", pa); free(ra); free(rb); return -1; }
    if (!hs_open(&b, pb, o->domains, o->domain_count)) { fprintf(out, "desync: cannot open %s\n", pb); hs_close(&a); free(ra); free(rb); return -1; }
    int rc = 0;
    if (o->from && (!hs_goto(&a, o->from) || !hs_goto(&b, o->from))) { fprintf(out, "desync: capture ended before frame %u\n", o->from); rc = -1; goto done; }
    for (int i = 0; i < o->offset_a; i++) if (hs_next(&a, ra) != 1) { rc = -1; goto done; }
    for (int i = 0; i < o->offset_b; i++) if (hs_next(&b, rb) != 1) { rc = -1; goto done; }
    DomStat st[HMAX]; unsigned nst = 0; uint32_t n = 0, bad_frames = 0, first_bad = 0, first_a = 0;
    for (;; n++) {
        const int sa = hs_next(&a, ra), sb = sa == 1 ? hs_next(&b, rb) : 0;
        if (sa < 0 || sb < 0) { rc = -1; goto done; }
        if (sa != 1 || sb != 1) break;
        if (!n) first_a = ra->frame;
        int bad = 0;
        for (unsigned i = 0; i < ra->n; i++) {
            if (!wanted(&a, ra->name[i])) continue;
            for (unsigned k = 0; k < rb->n; k++) {
                if (strcmp(ra->name[i], rb->name[k]) || ra->h[i] == rb->h[k]) continue;
                unsigned d = 0; while (d < nst && strcmp(st[d].name, ra->name[i])) d++;
                if (d == nst && nst < HMAX) { snprintf(st[nst].name, DSY_NAME_MAX, "%s", ra->name[i]); st[nst].first = ra->frame; st[nst].count = 0; nst++; }
                if (d < HMAX) { st[d].last = ra->frame; st[d].count++; }
                bad = 1;
            }
        }
        if (bad) { if (!bad_frames) first_bad = ra->frame; bad_frames++; }
    }
    if (compared) *compared = n;
    if (!bad_frames) { fprintf(out, "identical over %u frame(s) (hashes)\n", n); goto done; }
    fprintf(out, "hash: %u of %u compared frame(s) differ (A frames from %u); first at frame %u\n", bad_frames, n, first_a, first_bad);
    for (unsigned d = 0; d < nst; d++)
        fprintf(out, "  %-14s first frame %-8u last %-8u in %u frame(s)\n", st[d].name, st[d].first, st[d].last, st[d].count);
    {
        const uint32_t iv = dp_dsy_env_interval(), from = first_bad > iv ? first_bad - iv : 1;
        fprintf(out, "next: the state of the window, from the snapshot before the first frame:\n"
                     "  deepeel desync A.dsy B.dsy --from %u      (full captures; jumps through the snapshot table)\n"
                     "  or capture it on demand: DEEPEEL_DSY_FROM=%u DEEPEEL_DSY_FRAMES=%u (the machine side)\n", from, from, first_bad + iv);
    }
    rc = 1;
done:
    hs_close(&a); hs_close(&b); free(ra); free(rb);
    return rc;
}
