#define _GNU_SOURCE
#include "dsy4/writer.h"
#include "dsy4/select.h"
#include "dsy4/domain_map.h"
#include "dsy4/typemap.h"
#include <limits.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zstd.h>

#include "dsy4/reader.h"
typedef DsyBlk Blk;
typedef DsyRec Rec;

static int write_le(FILE *f, uint32_t value, unsigned size) {
    for (unsigned i = 0; i < size; i++, value >>= 8)
        if (fputc(value & 255, f) == EOF) return 0;
    return 1;
}
unsigned dp_dsy_env_interval(void) {
    const char *e = getenv("DEEPEEL_DSY_SNAP");
    unsigned n = e && *e ? (unsigned)strtoul(e, NULL, 10) : 240;
    return n ? n : 1;
}
int dp_dsy_open_ex(DpDsyWriter *w, const char *path, int aligned, unsigned interval) {
    memset(w, 0, sizeof *w);
    w->aligned = aligned; w->interval = interval ? interval : 1;   // interval 1 records every block in full
    w->f = fopen(path, "wb");
    if (!w->f) return 0;
    // the header waits for the first record: the producer sets the meta text (platform, domain map) before it
    const char *zl = getenv("DEEPEEL_DSY_ZSTD"); w->zlevel = zl && *zl ? atoi(zl) : 3;
    return 1;
}
// DEEPEEL_DSY_HASH=1 also writes <path>.dsh (a hash per block per frame); =only writes nothing but the hashes (the data stream stays empty)
int dp_dsy_open_capture(DpDsyWriter *w, const char *path, int aligned) {
    if (!dp_dsy_open_ex(w, path, aligned, dp_dsy_env_interval())) return 0;
    w->path = strdup(path);
    const char *h = getenv("DEEPEEL_DSY_HASH");
    if (h && *h && *h != '0') {
        char hp[1100]; snprintf(hp, sizeof hp, "%s.dsh", path);
        w->hf = fopen(hp, "wb");
        if (!w->hf || fwrite("DSH1", 1, 4, w->hf) != 4) { dp_dsy_close(w); return 0; }
        w->hash_only = !strcmp(h, "only");
    }
    return 1;
}
int dp_dsy_open(DpDsyWriter *w, const char *path) {
    return dp_dsy_open_ex(w, path, 0, 1);
}

struct DpDsyBase { unsigned n; struct { char name[256]; uint32_t len; uint8_t *d; uint64_t h; } *b; };   // h: DSY4, the hash of the image

static int put_name(FILE *f, const char *name) {
    size_t nl = strlen(name);
    return nl && nl <= UINT8_MAX && fputc((int)nl, f) != EOF && fwrite(name, 1, nl, f) == nl;
}
// First index >= i where d and o differ (len if none): 8 bytes at a time over the long identical stretches of a frame diff.
static inline uint32_t next_diff(const uint8_t *d, const uint8_t *o, uint32_t i, uint32_t len) {
    while (i + 8 <= len) {
        uint64_t a, b; memcpy(&a, d + i, 8); memcpy(&b, o + i, 8);
        if (a != b) {
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
            break;
#else
            return i + ((uint32_t)__builtin_ctzll(a ^ b) >> 3);
#endif
        }
        i += 8;
    }
    while (i < len && d[i] == o[i]) i++;
    return i;
}
// DEEPEEL_DSY_COMPRESS=0 opts out of the zstd packing of the blocks (the default packs when strictly smaller, so a capture never grows)
static int dsy_compress(void) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("DEEPEEL_DSY_COMPRESS"); v = !(e && *e == '0'); }
    return v;
}
// ---- capture pipeline -------------------------------------------------------------------------------------------------------
// A machine only declares memory (name, pointer, length: DpDomain).  dp_dsy_frame owns everything else, in two steps:
//   encode  (the producer's thread): per block, compare against the previous record, copy only what changed into a pooled job
//           buffer and patch the previous image in place; a full record copies the block once for the job and once for the image.
//           Nothing else is copied, so the emulator's memory is read once and its cost is a memcmp-speed scan.
//   emit    (the writer thread when async, the same thread otherwise): zstd, framing and fwrite.
// Optionally (DEEPEEL_DSY_HASH) a per-frame, per-block 64-bit hash goes to <capture>.dsh: "only" skips the data stream entirely.
uint64_t dp_dsy_hash(const void *data, size_t len) {
    const uint8_t *p = data; uint64_t h[4] = { 0x9E3779B97F4A7C15ull, 0xC2B2AE3D27D4EB4Full, 0x165667B19E3779F9ull, 0x27D4EB2F165667C5ull };
    const uint64_t K = 0xFF51AFD7ED558CCDull;
    size_t i = 0;
    for (; i + 32 <= len; i += 32)
        for (int k = 0; k < 4; k++) { uint64_t v; memcpy(&v, p + i + k * 8, 8); h[k] = (h[k] ^ v) * K; h[k] ^= h[k] >> 29; }
    for (; i + 8 <= len; i += 8) { uint64_t v; memcpy(&v, p + i, 8); h[0] = (h[0] ^ v) * K; h[0] ^= h[0] >> 29; }
    uint64_t t = 0; for (unsigned s = 0; i < len; i++, s += 8) t |= (uint64_t)p[i] << s;
    h[1] = (h[1] ^ t ^ (uint64_t)len) * K;
    uint64_t r = h[0] ^ (h[1] << 7 | h[1] >> 57) ^ (h[2] << 13 | h[2] >> 51) ^ (h[3] << 29 | h[3] >> 35);
    r ^= r >> 32; r *= K; return r ^ r >> 29;
}

// DEEPEEL_DSY_DOMAINS=rule,rule,...: which blocks are captured (every platform); unset or empty: every block, every frame.
// A rule is NAME, .class, #level, * or -exclusion, each with an optional @FROM-TO (see select.h; NAME@FROM-TO and *@FROM-TO as before) ('*' = every block; FROM-TO are inclusive frame numbers, either may be left out:
// @8500-, @-100).  A block is captured on a frame when any rule names it and its range, if any, holds that frame.
// "wram,vram,*@8500-8620" captures wram and vram always, and the whole console for frames 8500 to 8620 only.
size_t dp_queue_limit_bytes(void) {
    const char *e = getenv("DEEPEEL_QUEUE_MB");
    long mb = e ? atol(e) : 1024;
    return (size_t)(mb > 0 ? mb : 1024) << 20;
}

int dp_dsy_domain_wanted(const char *name, uint32_t frame) {
    static const char *list; static int init;
    if (!init) { init = 1; list = getenv("DEEPEEL_DSY_DOMAINS"); if (list && !*list) list = NULL; }
    return dp_sel_domain(list, name, frame);   // select.h: NAME, .class, #level, *, -exclusion, @FROM-TO
}

enum { K_NONE, K_FULL, K_PAGES, K_SAME };   // NONE: hash only; FULL/PAGES/SAME: block kinds 0/1/2
typedef struct { char name[256]; int kind; uint32_t len, plen; uint8_t *buf; size_t cap; uint64_t hash; } DsyOut;
struct DsyIdx { uint32_t frame; uint64_t off; };
typedef struct DsyJob { struct DsyJob *next; uint32_t frame; uint64_t tick; unsigned n, cap; int snap; DsyOut *b; size_t bytes; } DsyJob;
struct DpDsyAsync {
    pthread_t th; pthread_mutex_t mu; pthread_cond_t cv;
    DsyJob *head, *tail, *pool; size_t queued; int busy, stop, err;
};
// the producer waits past dp_queue_limit_bytes() (DEEPEEL_QUEUE_MB, default 1 GiB): bounded memory, back-pressure on a slow disk
#define DSY_ASYNC_MAX_BYTES dp_queue_limit_bytes()

static void job_free(DsyJob *j) { if (!j) return; for (unsigned i = 0; i < j->cap; i++) free(j->b[i].buf); free(j->b); free(j); }
static DsyJob *job_get(DpDsyWriter *w) {
    DsyJob *j = NULL;
    if (w->async) { DpDsyAsync *a = w->async; pthread_mutex_lock(&a->mu); if ((j = a->pool)) a->pool = j->next; pthread_mutex_unlock(&a->mu); }
    else if ((j = (DsyJob *)w->spare)) w->spare = NULL;
    if (!j) j = calloc(1, sizeof *j);
    if (j) j->next = NULL;
    return j;
}
static void job_put(DpDsyWriter *w, DsyJob *j) {   // back to the pool: the buffers keep their capacity for the next frame
    if (w->async) { DpDsyAsync *a = w->async; j->next = a->pool; a->pool = j; }   // the caller holds a->mu
    else if (!w->spare) w->spare = (struct DsyJob *)j;
    else job_free(j);
}
static int job_blocks(DsyJob *j, unsigned n) {
    if (n <= j->cap) return 1;
    DsyOut *nb = realloc(j->b, (size_t)n * sizeof *nb);
    if (!nb) return 0;
    memset(nb + j->cap, 0, (size_t)(n - j->cap) * sizeof *nb);
    j->b = nb; j->cap = n; return 1;
}
static uint8_t *out_buf(DsyOut *o, size_t need) {
    if (o->cap < need) { uint8_t *nb = realloc(o->buf, need); if (!nb) return NULL; o->buf = nb; o->cap = need; }
    return o->buf;
}

// The previous record's image, one buffer per block, matched to this record's blocks by position (then by name).
// fresh[i] is set when block i has no usable image (new name or new length): it is written whole.
static int prev_layout(DpDsyWriter *w, unsigned n, const char *const *names, const uint32_t *len, uint8_t *fresh) {
    if (!w->prev) w->prev = calloc(1, sizeof *w->prev);
    DpDsyBase *p = w->prev;
    if (!p) return 0;
    int same = p->n == n;
    for (unsigned i = 0; same && i < n; i++) same = p->b[i].len == len[i] && !strcmp(p->b[i].name, names[i]);
    if (same) { memset(fresh, 0, n); return 1; }
    typeof(p->b) nb = calloc(n ? n : 1, sizeof *nb);
    if (!nb) return 0;
    uint8_t *used = calloc(p->n ? p->n : 1, 1);
    if (!used) { free(nb); return 0; }
    for (unsigned i = 0; i < n; i++) {
        snprintf(nb[i].name, sizeof nb[i].name, "%s", names[i]); nb[i].len = len[i];
        fresh[i] = 1;
        for (unsigned k = 0; k < p->n; k++)
            if (!used[k] && p->b[k].len == len[i] && !strcmp(p->b[k].name, names[i])) { nb[i].d = p->b[k].d; nb[i].h = p->b[k].h; used[k] = 1; fresh[i] = 0; break; }
        if (!nb[i].d && !(nb[i].d = malloc(len[i] ? len[i] : 1))) { fresh[i] = 1; }
    }
    for (unsigned k = 0; k < p->n; k++) if (!used[k]) free(p->b[k].d);
    free(used); free(p->b); p->b = nb; p->n = n;
    return 1;
}

static int dsy_encode(DpDsyWriter *w, DsyJob *j, uint32_t frame, unsigned n, const char *const *names, const uint8_t *const *data, const uint32_t *len) {
    if (n > 4096 || !job_blocks(j, n)) return 0;
    j->frame = frame; j->tick = w->tick; j->n = n; j->bytes = 0; j->snap = 0;
    uint8_t fresh[4096];
    const int hash_only = w->hash_only;
    if (!hash_only && !prev_layout(w, n, names, len, fresh)) return 0;
    const int snap = w->since % w->interval == 0;
    j->snap = snap && !hash_only;
    for (unsigned i = 0; i < n; i++) {
        DsyOut *o = &j->b[i];
        snprintf(o->name, sizeof o->name, "%s", names[i]);
        o->len = len[i]; o->plen = 0;
        o->hash = w->hf ? dp_dsy_hash(data[i], len[i]) : 0;
        if (hash_only) { o->kind = K_NONE; continue; }
        {   // pages of 256 bytes against the image; the hash of the whole block rides in the stream
            DpDsyBase *pv = w->prev;
            if (snap || fresh[i]) {
                o->kind = K_FULL;
                uint8_t *b = out_buf(o, len[i] ? len[i] : 1);
                if (!b) return 0;
                if (len[i]) { memcpy(b, data[i], len[i]); memcpy(pv->b[i].d, data[i], len[i]); }
                o->plen = len[i]; j->bytes += len[i];
                o->hash = pv->b[i].h = dp_dsy_hash(data[i], len[i]);
                continue;
            }
            const uint8_t *d = data[i]; uint8_t *img = pv->b[i].d;
            const uint32_t np = (len[i] + 255) / 256, bm = (np + 7) / 8;
            uint8_t *b = out_buf(o, (size_t)bm + len[i] + 1);
            if (!b) return 0;
            memset(b, 0, bm);
            uint8_t *q = b + bm; unsigned changed = 0;
            for (uint32_t k = next_diff(d, img, 0, len[i]); k < len[i]; k = next_diff(d, img, (k | 255) + 1, len[i])) {
                const uint32_t p = k >> 8, off = p << 8, n = len[i] - off < 256 ? len[i] - off : 256;
                b[p >> 3] |= (uint8_t)(1u << (p & 7));
                for (uint32_t x = 0; x < n; x++) q[x] = d[off + x] ^ img[off + x];   // XOR against the image: a counter or a pointer moves a few bits, the page is mostly zeros
                memcpy(img + off, d + off, n); q += n; changed++;
            }
            if (!changed) { o->kind = K_SAME; o->plen = 0; o->hash = pv->b[i].h; continue; }
            o->kind = K_PAGES; o->plen = (uint32_t)(q - b); j->bytes += o->plen;
            o->hash = pv->b[i].h = dp_dsy_hash(d, len[i]);
            continue;
        }
    }
    if (!hash_only) w->since++;
    return 1;
}

static int v4_header(DpDsyWriter *w) {
    if (w->hdr_done || !w->f) return 1;
    w->hdr_done = 1;
    return fwrite("DSY4", 1, 4, w->f) == 4 && fputc(w->aligned != 0, w->f) != EOF && write_le(w->f, w->interval, 4) && write_le(w->f, w->metalen, 4) &&
           (!w->metalen || fwrite(w->meta, 1, w->metalen, w->f) == w->metalen);
}
// DSY4 block: header, then the payload as zstd when that is strictly smaller (a full 2 MiB WRAM keyframe or a page delta alike)
static int emit4_block(DpDsyWriter *w, const DsyOut *o) {
    FILE *f = w->f;
    const int kind = o->kind == K_FULL ? 0 : o->kind == K_PAGES ? 1 : 2;
    uint8_t *z = NULL; uint32_t clen = 0;
    if (kind != 2 && dsy_compress() && o->plen > 64) {
        const size_t bound = ZSTD_compressBound(o->plen);
        if (!w->zctx) w->zctx = ZSTD_createCCtx();
        z = malloc(bound);
        if (z && w->zctx) { const size_t c = ZSTD_compressCCtx(w->zctx, z, bound, o->buf, o->plen, w->zlevel ? w->zlevel : 3); if (!ZSTD_isError(c) && c < o->plen) clen = (uint32_t)c; }
    }
    int ok = put_name(f, o->name) && fputc(kind, f) != EOF && fputc(clen ? 1 : 0, f) != EOF && write_le(f, o->len, 4) &&
             write_le(f, (uint32_t)o->hash, 4) && write_le(f, (uint32_t)(o->hash >> 32), 4);
    if (ok && kind != 2) {
        ok = write_le(f, o->plen, 4) && (!clen || write_le(f, clen, 4));
        if (ok && clen) ok = fwrite(z, 1, clen, f) == clen;
        else if (ok && o->plen) ok = fwrite(o->buf, 1, o->plen, f) == o->plen;
    }
    free(z);
    return ok;
}

static int dsy_emit(DpDsyWriter *w, const DsyJob *j) {
    int ok = 1;
    if (!w->hash_only && w->f) {
        FILE *f = w->f;
        if (!v4_header(w)) return 0;
        if (j->snap) {   // the snapshot table: where the full record starts
            if (w->nidx == w->cidx) {
                struct DsyIdx *ni = realloc(w->idx, (w->cidx ? w->cidx * 2 : 256) * sizeof *ni);
                if (ni) { w->idx = ni; w->cidx = w->cidx ? w->cidx * 2 : 256; }
            }
            if (w->nidx < w->cidx) { w->idx[w->nidx].frame = j->frame; w->idx[w->nidx].off = (uint64_t)ftell(f); w->nidx++; }
        }
        ok = write_le(f, j->frame, 4) && write_le(f, j->n, 2);
        if (ok) ok = fputc(j->snap ? 1 : 0, f) != EOF && write_le(f, (uint32_t)j->tick, 4) && write_le(f, (uint32_t)(j->tick >> 32), 4);
        for (unsigned i = 0; ok && i < j->n; i++) {
            const DsyOut *o = &j->b[i];
            ok = emit4_block(w, o);
        }
    }
    if (w->hf) {   // frame, block count, then per block name + hash
        ok = ok && write_le(w->hf, j->frame, 4) && write_le(w->hf, j->n, 2);
        for (unsigned i = 0; ok && i < j->n; i++) {
            uint64_t h = j->b[i].hash;
            ok = put_name(w->hf, j->b[i].name) && fwrite(&h, 8, 1, w->hf) == 1;   // little-endian host, as the rest of the format
        }
    }
    return ok;
}

static void *dsy_writer_main(void *arg) {
    DpDsyWriter *w = arg; DpDsyAsync *a = w->async;
    pthread_mutex_lock(&a->mu);
    for (;;) {
        while (!a->head && !a->stop) pthread_cond_wait(&a->cv, &a->mu);
        if (!a->head) break;
        DsyJob *j = a->head; a->head = j->next; if (!a->head) a->tail = NULL;
        a->busy = 1;
        pthread_mutex_unlock(&a->mu);
        const int ok = dsy_emit(w, j) && (!w->live || !w->f || !fflush(w->f));   // a live reader sees each record as soon as it is complete
        pthread_mutex_lock(&a->mu);
        if (!ok) a->err = 1;
        a->queued -= j->bytes; a->busy = 0;
        job_put(w, j);
        pthread_cond_broadcast(&a->cv);
    }
    pthread_mutex_unlock(&a->mu);
    return NULL;
}
int dp_dsy_async_start(DpDsyWriter *w) {
    const char *e = getenv("DEEPEEL_DSY_ASYNC");
    if ((e && *e == '0') || !w->f || w->async) return 0;
    DpDsyAsync *a = calloc(1, sizeof *a);
    if (!a) return 0;
    pthread_mutex_init(&a->mu, NULL); pthread_cond_init(&a->cv, NULL);
    w->async = a;
    if (pthread_create(&a->th, NULL, dsy_writer_main, w)) { w->async = NULL; free(a); return 0; }
    return 1;
}
static int dsy_drain(DpDsyWriter *w) {
    DpDsyAsync *a = w->async;
    if (!a) return 1;
    pthread_mutex_lock(&a->mu);
    while (a->head || a->busy) pthread_cond_wait(&a->cv, &a->mu);
    const int ok = !a->err;
    pthread_mutex_unlock(&a->mu);
    return ok;
}
int dp_dsy_flush(DpDsyWriter *w) { return dsy_drain(w) && (!w->f || !fflush(w->f)) && (!w->hf || !fflush(w->hf)); }

int dp_dsy_frame(DpDsyWriter *w, uint32_t frame, unsigned n, const char *const *names, const uint8_t *const *data, const uint32_t *len) {
    if (!w->f || n > UINT16_MAX) return 0;
    const char *kn[n ? n : 1]; const uint8_t *kd[n ? n : 1]; uint32_t kl[n ? n : 1]; unsigned k = 0;
    for (unsigned i = 0; i < n; i++) if (dp_dsy_domain_wanted(names[i], frame)) { kn[k] = names[i]; kd[k] = data[i]; kl[k] = len[i]; k++; }
    DpDsyAsync *a = w->async;
    if (a) {   // back-pressure before taking a pooled job
        pthread_mutex_lock(&a->mu);
        while (a->queued > DSY_ASYNC_MAX_BYTES) pthread_cond_wait(&a->cv, &a->mu);
        const int err = a->err;
        pthread_mutex_unlock(&a->mu);
        if (err) return 0;
    }
    DsyJob *j = job_get(w);
    if (!j) return 0;
    if (!dsy_encode(w, j, frame, k, kn, kd, kl)) { if (a) pthread_mutex_lock(&a->mu); job_put(w, j); if (a) pthread_mutex_unlock(&a->mu); return 0; }
    if (!a) { const int ok = dsy_emit(w, j); job_put(w, j); return ok; }
    pthread_mutex_lock(&a->mu);
    if (a->tail) a->tail->next = j; else a->head = j;
    a->tail = j; a->queued += j->bytes;
    pthread_cond_broadcast(&a->cv);
    pthread_mutex_unlock(&a->mu);
    return 1;
}
void dp_dsy_close(DpDsyWriter *w) {
    if (w->async) {
        DpDsyAsync *a = w->async;
        pthread_mutex_lock(&a->mu); a->stop = 1; pthread_cond_broadcast(&a->cv); pthread_mutex_unlock(&a->mu);
        pthread_join(a->th, NULL);
        for (DsyJob *j = a->pool, *nx; j; j = nx) { nx = j->next; job_free(j); }
        pthread_mutex_destroy(&a->mu); pthread_cond_destroy(&a->cv);
        free(a); w->async = NULL;
    }
    job_free((DsyJob *)w->spare); w->spare = NULL;
    if (!w->hash_only) v4_header(w);   // a capture without a record is still a valid, self-describing file
    if (w->zctx) { ZSTD_freeCCtx(w->zctx); w->zctx = NULL; }
    free(w->meta); w->meta = NULL;
    if (w->f && w->interval && w->nidx) {   // footer: the snapshot table, then its own offset
        const uint64_t table = (uint64_t)ftell(w->f);
        uint8_t t[8];
        fwrite("DSIX", 1, 4, w->f); write_le(w->f, w->nidx, 4);
        for (unsigned i = 0; i < w->nidx; i++) {
            write_le(w->f, w->idx[i].frame, 4);
            write_le(w->f, (uint32_t)w->idx[i].off, 4); write_le(w->f, (uint32_t)(w->idx[i].off >> 32), 4);
        }
        for (int k = 0; k < 8; k++) t[k] = (uint8_t)(table >> (8 * k));
        fwrite(t, 1, 8, w->f); fwrite("DSIX", 1, 4, w->f);
    }
    free(w->idx); w->idx = NULL; w->nidx = w->cidx = 0;
    free(w->path); w->path = NULL;
    if (w->f) fclose(w->f);
    w->f = NULL;
    if (w->hf) fclose(w->hf);
    w->hf = NULL;
    if (w->prev) { for (unsigned i = 0; i < w->prev->n; i++) free(w->prev->b[i].d); free(w->prev->b); free(w->prev); w->prev = NULL; }
}

