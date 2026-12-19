#define _GNU_SOURCE
#include "desync.h"
#include "select.h"
#include "domain_map.h"
#include "typemap.h"
#include "dpmachine.h"
#include <limits.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <lz4.h>
#include <zstd.h>

#include "dsy_reader.h"
#include "screencmp.h"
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
    w->aligned = aligned; w->interval = interval ? interval : 1;   // DSY3 only: interval 1 records every block in full
    w->f = fopen(path, "wb");
    if (!w->f) return 0;
    { const char *fm = getenv("DEEPEEL_DSY_FORMAT"); w->v4 = !(fm && *fm == '3'); }   // DSY4 by default; DEEPEEL_DSY_FORMAT=3 writes the older layout
    if (w->v4) {   // the header waits for the first record: the producer sets the meta text (platform, domain map) before it
        const char *zl = getenv("DEEPEEL_DSY_ZSTD"); w->zlevel = zl && *zl ? atoi(zl) : 3;
        return 1;
    }
    if (fwrite("DSY3", 1, 4, w->f) == 4 && fputc(aligned != 0, w->f) != EOF) {
        uint32_t i = w->interval;
        if (write_le(w->f, i, 4)) return 1;
    }
    dp_dsy_close(w);
    return 0;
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
// DSY3 block: the changed runs against `old` (runs closer than 16 bytes are merged), or the whole block when there is no usable base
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
// One run of differences starting at s: it ends after 16 equal bytes, as the byte loop it replaces did.
static inline uint32_t run_end(const uint8_t *d, const uint8_t *o, uint32_t s, uint32_t len) {
    uint32_t e = s + 1;
    for (;;) { const uint32_t nd = next_diff(d, o, e, len); if (nd >= len || nd - e >= 16) return e; e = nd + 1; }
}
// DEEPEEL_DSY_COMPRESS=0 opts out; the default packs whole/diff payloads with LZ4 (kind 2)
// only when the packed form is strictly smaller, so a capture never grows and the CPU cost
// is the LZ4 block pass (GB/s) — no real trade-off.
static int dsy_compress(void) {
    static int v = -1;
    if (v < 0) { const char *e = getenv("DEEPEEL_DSY_COMPRESS"); v = !(e && *e == '0'); }
    return v;
}
// kind 2 block: name, kind, u32 logical size, u32 clen, u32 inner payload size,
// then LZ4 of [inner kind byte][payload]; return 1 when written (the caller wrote nothing else).
// The inner payload size is stored because a packed runs stream is unrelated to the block size.
static int put_packed(FILE *f, const char *name, uint32_t len, uint8_t inner, const uint8_t *payload, uint32_t plen) {
    if (plen <= 64 || plen > LZ4_MAX_INPUT_SIZE) return 0;
    const int bound = LZ4_compressBound((int)plen + 1);
    uint8_t *src = malloc((size_t)plen + 1), *dst = malloc((size_t)bound);
    if (!src || !dst) { free(src); free(dst); return 0; }
    src[0] = inner;
    memcpy(src + 1, payload, plen);
    const int cl = LZ4_compress_default((const char *)src, (char *)dst, (int)plen + 1, bound);
    free(src);
    int ok = 0;
    if (cl > 0 && (uint32_t)cl < plen + 1)   // packed must win, or the block stays plain
        ok = put_name(f, name) && fputc(2, f) != EOF && write_le(f, len, 4) && write_le(f, (uint32_t)cl, 4) &&
             write_le(f, plen, 4) && fwrite(dst, 1, (size_t)cl, f) == (size_t)cl;
    free(dst);
    return ok;
}
static unsigned write_mem_le(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; i++, v >>= 8) *p++ = (uint8_t)(v & 255);
    return 4;
}
// ---- capture pipeline -------------------------------------------------------------------------------------------------------
// A machine only declares memory (name, pointer, length: DpDomain).  dp_dsy_frame owns everything else, in two steps:
//   encode  (the producer's thread): per block, compare against the previous record, copy only what changed into a pooled job
//           buffer and patch the previous image in place; a full record copies the block once for the job and once for the image.
//           Nothing else is copied, so the emulator's memory is read once and its cost is a memcmp-speed scan.
//   emit    (the writer thread when async, the same thread otherwise): LZ4, framing and fwrite.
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
static uint32_t g_cap_frame;   // the frame being captured, for the machine-declared domain callback
static int domain_wanted_at(const char *name, uint32_t frame) {
    static const char *list; static int init;
    if (!init) { init = 1; list = getenv("DEEPEEL_DSY_DOMAINS"); if (list && !*list) list = NULL; }
    return dp_sel_domain(list, name, frame);   // select.h: NAME, .class, #level, *, -exclusion, @FROM-TO
}
static int domain_wanted(const char *name) { return domain_wanted_at(name, g_cap_frame); }

enum { K_NONE, K_FULL, K_DIFF, K_PAGES, K_SAME };   // NONE: hash only; FULL/DIFF: DSY3 kinds 0/1; PAGES/SAME: DSY4 kinds 1/2
typedef struct { char name[256]; int kind; uint32_t len, runs, plen; uint8_t *buf; size_t cap; uint64_t hash; } DsyOut;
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
        o->len = len[i]; o->runs = 0; o->plen = 0;
        o->hash = w->hf ? dp_dsy_hash(data[i], len[i]) : 0;
        if (hash_only) { o->kind = K_NONE; continue; }
        if (w->v4) {   // DSY4: pages of 256 bytes against the image; the hash of the whole block rides in the stream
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
        if (snap || fresh[i]) {
            o->kind = K_FULL;
            uint8_t *b = out_buf(o, len[i] ? len[i] : 1);
            if (!b) return 0;
            if (len[i]) memcpy(b, data[i], len[i]);
            if (len[i]) memcpy(w->prev->b[i].d, data[i], len[i]);
            o->plen = len[i]; j->bytes += len[i];
            continue;
        }
        // diff: runs of changed bytes against the image (runs closer than 16 bytes are merged); the image is patched as they are taken
        const uint8_t *d = data[i]; uint8_t *img = w->prev->b[i].d;
        uint8_t *b = out_buf(o, (size_t)4 + (size_t)len[i] + ((size_t)len[i] / 17 + 1) * 8);
        if (!b) return 0;
        uint8_t *q = b + 4; uint32_t runs = 0;
        for (uint32_t k = next_diff(d, img, 0, len[i]); k < len[i];) {
            const uint32_t s = k, e = run_end(d, img, s, len[i]);
            q += write_mem_le(q, s); q += write_mem_le(q, e - s);
            memcpy(q, d + s, e - s); memcpy(img + s, d + s, e - s);
            q += e - s; runs++;
            k = next_diff(d, img, e, len[i]);
        }
        write_mem_le(b, runs);
        o->kind = K_DIFF; o->runs = runs; o->plen = (uint32_t)(q - b); j->bytes += o->plen;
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
        if (w->v4 && !v4_header(w)) return 0;
        if (j->snap) {   // the snapshot table: where the full record starts
            if (w->nidx == w->cidx) {
                struct DsyIdx *ni = realloc(w->idx, (w->cidx ? w->cidx * 2 : 256) * sizeof *ni);
                if (ni) { w->idx = ni; w->cidx = w->cidx ? w->cidx * 2 : 256; }
            }
            if (w->nidx < w->cidx) { w->idx[w->nidx].frame = j->frame; w->idx[w->nidx].off = (uint64_t)ftell(f); w->nidx++; }
        }
        ok = write_le(f, j->frame, 4) && write_le(f, j->n, 2);
        if (ok && w->v4) ok = fputc(j->snap ? 1 : 0, f) != EOF && write_le(f, (uint32_t)j->tick, 4) && write_le(f, (uint32_t)(j->tick >> 32), 4);
        for (unsigned i = 0; ok && i < j->n; i++) {
            const DsyOut *o = &j->b[i];
            if (w->v4) { ok = emit4_block(w, o); continue; }
            if (o->kind == K_FULL) {   // whole block: kind 0, or kind 2 when LZ4 wins
                if (dsy_compress() && put_packed(f, o->name, o->len, 0, o->buf, o->len)) continue;
                ok = put_name(f, o->name) && fputc(0, f) != EOF && write_le(f, o->len, 4) && (!o->len || fwrite(o->buf, 1, o->len, f) == o->len);
            } else if (o->kind == K_DIFF) {
                if (dsy_compress() && o->runs > 1 && put_packed(f, o->name, o->len, 1, o->buf, o->plen)) continue;
                ok = put_name(f, o->name) && fputc(1, f) != EOF && write_le(f, o->len, 4) && write_le(f, o->runs, 4) &&
                     fwrite(o->buf + 4, 1, o->plen - 4, f) == o->plen - 4;
            }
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
    for (unsigned i = 0; i < n; i++) if (domain_wanted_at(names[i], frame)) { kn[k] = names[i]; kd[k] = data[i]; kl[k] = len[i]; k++; }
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
    if (w->v4 && !w->hash_only) v4_header(w);   // a capture without a record is still a valid, self-describing file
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

int dp_dsy_capture(DpDsyWriter *w, DpMachine *m, uint32_t frame) {
    if (!m->dmap && !m->dump_dsy && (m->domains || m->events)) m->dmap = dp_dm_adopt(m);   // lists only: deepeel builds the map
    if (m->dmap && w->v4 && !w->hdr_done && !w->meta) {   // DSY4: the header carries the producer and the domain map (names, classes, levels)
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

#define rec_free dsy_rec_free
#define find dsy_find
// Per-block state of the two filters: `mask` hides a byte (--baseline: it differed at the first compared frame;
// --persist: it did not last), `run` counts the consecutive frames a byte has been different.
static struct Track { char name[24]; uint8_t *mask; uint16_t *run; uint32_t len; } g_trk[16];
static int g_ntrk;
static void track_free(void) { for (int i = 0; i < g_ntrk; i++) { free(g_trk[i].mask); free(g_trk[i].run); } g_ntrk = 0; }
static struct Track *track_find(const char *name) {
    for (int k = 0; k < g_ntrk; k++) if (!strcmp(g_trk[k].name, name)) return &g_trk[k];
    return NULL;
}
static struct Track *track_get(const Blk *a, const Blk *b) {
    struct Track *t = track_find(a->name);
    if (t || g_ntrk >= 16) return t;
    t = &g_trk[g_ntrk];
    t->len = a->len < b->len ? a->len : b->len;
    t->mask = calloc(t->len ? t->len : 1, 1);
    t->run = NULL;
    if (!t->mask) return NULL;
    snprintf(t->name, sizeof t->name, "%s", a->name);
    g_ntrk++;
    return t;
}
static void baseline_take(const Blk *a, const Blk *b) {
    struct Track *t = track_get(a, b);
    if (t) for (uint32_t i = 0; i < t->len; i++) t->mask[i] = a->d[i] != b->d[i];
}
static int ignored(const DpDsyOptions *o, const char *blk, uint32_t i) {
    const struct Track *t = track_find(blk);
    if (t && i < t->len && t->mask[i]) return 1;
    for (unsigned k = 0; k < o->nignore; k++) if (!strcmp(o->ignore[k].block, blk) && i >= o->ignore[k].lo && i <= o->ignore[k].hi) return 1;
    return 0;
}
// Count this frame; returns how many bytes of the block have now differed `o->persist` frames in a row.
// Equal 64-byte chunks only reset their counters: most of a megabyte block is equal on most frames.
static uint32_t persist_step(const DpDsyOptions *o, const Blk *a, const Blk *b) {
    struct Track *t = track_get(a, b);
    if (!t || (!t->run && !(t->run = calloc(t->len ? t->len : 1, sizeof *t->run)))) return 0;
    uint32_t held = 0;
    for (uint32_t lo = 0; lo < t->len; lo += 64) {
        const uint32_t n = t->len - lo < 64 ? t->len - lo : 64;
        if (!memcmp(a->d + lo, b->d + lo, n)) { memset(t->run + lo, 0, n * sizeof *t->run); continue; }
        for (uint32_t i = lo; i < lo + n; i++) {
            if (a->d[i] == b->d[i] || ignored(o, a->name, i)) t->run[i] = 0;
            else { if (t->run[i] < UINT16_MAX) ++t->run[i]; held += t->run[i] >= o->persist; }
        }
    }
    return held;
}
// Once a byte persisted, hide every other differing byte so the report lists the persistent ones only.
static void persist_mask(const DpDsyOptions *o) {
    for (int k = 0; k < g_ntrk; k++)
        if (g_trk[k].run) for (uint32_t i = 0; i < g_trk[k].len; i++) if (g_trk[k].run[i] < o->persist) g_trk[k].mask[i] = 1;
}
// --persist N --until F: when did each difference that is still alive at F appear? Oldest first, neighbours of equal age merged.
typedef struct { uint32_t since, at; int trk; } Onset;
static int onset_cmp(const void *pa, const void *pb) {
    const Onset *a = pa, *b = pb;
    if (a->since != b->since) return a->since < b->since ? -1 : 1;
    if (a->trk != b->trk) return a->trk - b->trk;
    return a->at < b->at ? -1 : a->at > b->at;
}
static void persist_onsets(FILE *out, const DpDsyOptions *o, uint32_t frame, uint32_t held, unsigned show) {
    Onset *v = malloc((held ? held : 1) * sizeof *v);
    if (!v) return;
    uint32_t n = 0;
    for (int k = 0; k < g_ntrk; k++)
        for (uint32_t i = 0; g_trk[k].run && i < g_trk[k].len; i++)
            if (n < held && g_trk[k].run[i] >= o->persist) v[n++] = (Onset){ frame - g_trk[k].run[i] + 1, i, k };
    qsort(v, n, sizeof *v, onset_cmp);
    fprintf(out, "persist: %u byte(s) differing at A frame %u for %u frames or more, oldest first\n", n, frame, o->persist);
    for (uint32_t i = 0, shown = 0; i < n && shown < show; shown++) {
        uint32_t j = i + 1;
        while (j < n && v[j].since == v[i].since && v[j].trk == v[i].trk && v[j].at - v[j - 1].at <= 16) j++;
        fprintf(out, "  since f%u  %-10s +%05x..+%05x  %u byte(s)\n", v[i].since, g_trk[v[i].trk].name, v[i].at, v[j - 1].at, j - i);
        i = j;
    }
    free(v);
}
static uint32_t block_diffs(const DpDsyOptions *o, const Blk *a, const Blk *b, uint32_t *first) {
    uint32_t n = 0, m = a->len < b->len ? a->len : b->len;
    if (!memcmp(a->d, b->d, m)) { *first = m; return a->len != b->len; }
    for (uint32_t i = 0; i < m; i++) if (a->d[i] != b->d[i] && !ignored(o, a->name, i)) { if (!n) *first = i; n++; }
    return n + (a->len != b->len);
}
static int skip_to(DsyReader *f, int n, Rec *r) { for (int i = 0; i < n; i++) { if (dsy_next(f, r) != 1) return 0; rec_free(r); } return 1; }
// reopen a stream and skip to the record index `skip` (used after --search adopts a new offset)
static int dsy_reseek(DsyReader *f, const char *path, const DpDsyOptions *o, int skip, Rec *r) {
    dsy_close(f);
    if (!dsy_open(f, path, 0)) return 0;
    f->allow_empty = 1;
    f->want = o->domains;
    f->nwant = o->domain_count;
    f->in_progress = o->live_b;
    return skip_to(f, skip, r);
}

// --search: a B stream whose boot ran longer (a real BIOS against an HLE hand-off) drifts by whole frames. The
// candidates are compared on a sample (every 37th byte, the same offsets of every block) of the records, small
// enough to hold 2N+K of them; the exact comparison keeps running on the full blocks once the offset is adopted.
#define DRIFT_STRIDE 37
#define DRIFT_K 5          // frame pairs scored per candidate offset
#define DRIFT_TRIGGER 4096 // re-search when a compared frame differs by more than this many bytes
typedef struct { char name[24]; uint32_t n; uint8_t *d; } Sample;
static unsigned sample_build(const Rec *r, Sample *out, unsigned max) {
    unsigned k = 0;
    for (unsigned i = 0; i < r->n && k < max; i++) {
        uint32_t cnt = 0;
        for (uint32_t j = DRIFT_STRIDE / 2; j < r->b[i].len; j += DRIFT_STRIDE) cnt++;
        out[k].d = malloc(cnt ? cnt : 1);
        if (!out[k].d) break;
        snprintf(out[k].name, sizeof out[k].name, "%s", r->b[i].name);
        uint32_t t = 0;
        for (uint32_t j = DRIFT_STRIDE / 2; j < r->b[i].len; j += DRIFT_STRIDE) out[k].d[t++] = r->b[i].d[j];
        out[k].n = cnt;
        k++;
    }
    return k;
}
static void samples_free(Sample *s, unsigned n) { for (unsigned i = 0; i < n; i++) free(s[i].d); }
static uint32_t sample_diff(const Sample *a, unsigned na, const Sample *b, unsigned nb) {
    uint32_t tot = 0;
    for (unsigned i = 0; i < na; i++)
        for (unsigned j = 0; j < nb; j++) {
            if (strcmp(a[i].name, b[j].name)) continue;
            const uint32_t m = a[i].n < b[j].n ? a[i].n : b[j].n;
            for (uint32_t k = 0; k < m; k++) if (a[i].d[k] != b[j].d[k]) tot++;
            break;
        }
    return tot;
}
// score every candidate offset dcur-N..dcur+N of B against the K records of A starting at compared index n;
// returns the best absolute B offset (records are read by index: B record index = A record index + offset)
static int drift_search(const char *pa, const char *pb, const DpDsyOptions *o, unsigned n, int dcur, FILE *out, uint32_t *best_cost, uint32_t *cur_cost) {
    const int N = (int)o->search;
    const unsigned W = 2u * N + DRIFT_K, MAXB = 32;
    DsyReader fa = {0}, fb = {0};
    Rec r = {0};
    Sample (*A)[MAXB] = calloc(DRIFT_K, sizeof *A), (*B)[MAXB] = calloc(W, sizeof *B);
    unsigned *an = calloc(DRIFT_K, sizeof *an), *bn = calloc(W, sizeof *bn);
    int found = INT_MIN;
    if (!A || !B || !an || !bn) goto done;
    if (!dsy_open(&fa, pa, 0) || !dsy_open(&fb, pb, 0)) goto done;
    fa.allow_empty = fb.allow_empty = 1;
    fa.want = fb.want = o->domains;
    fa.nwant = fb.nwant = o->domain_count;
    if (!skip_to(&fa, o->offset_a + n, &r)) goto done;
    for (unsigned k = 0; k < DRIFT_K; k++) {
        if (dsy_next(&fa, &r) != 1) goto done;
        an[k] = sample_build(&r, A[k], MAXB);
        rec_free(&r);
    }
    for (unsigned w = 0; w < W; w++) bn[w] = UINT32_MAX;
    if (!skip_to(&fb, o->offset_b + dcur - N + n, &r)) goto done;
    for (unsigned w = 0; w < W; w++) {
        if (dsy_next(&fb, &r) != 1) break;
        bn[w] = sample_build(&r, B[w], MAXB);
        rec_free(&r);
    }
    {   // candidate j pairs A frame k with B frame j + k; j = N is the current offset
        uint32_t best = UINT32_MAX, cur = UINT32_MAX;
        int bestj = N;
        for (int j = 0; j <= 2 * N; j++) {
            uint32_t cost = 0;
            for (unsigned k = 0; k < DRIFT_K; k++) {
                if (bn[j + k] == UINT32_MAX) { cost = UINT32_MAX; break; }
                cost += sample_diff(A[k], an[k], B[j + k], bn[j + k]);
            }
            if (cost == UINT32_MAX) continue;
            if (j == N) cur = cost;
            if (cost < best || (cost == best && abs(j - N) < abs(bestj - N))) { best = cost; bestj = j; }
        }
        if (cur != UINT32_MAX && best < cur) {
            *best_cost = best;
            *cur_cost = cur;
            found = o->offset_b + dcur - N + bestj;
            fprintf(out, "drift: at compared frame %u: B offset %d -> %d (sampled diff %u -> %u over %u frame(s))\n",
                    n, o->offset_b + dcur, found, cur, best, DRIFT_K);
        }
    }
done:
    for (unsigned k = 0; k < DRIFT_K; k++) samples_free(A[k], an[k]);
    for (unsigned w = 0; w < W; w++) samples_free(B[w], bn[w] == UINT32_MAX ? 0 : bn[w]);   // UINT32_MAX marks a B frame not read
    free(A); free(B); free(an); free(bn);
    rec_free(&r);
    dsy_close(&fa); dsy_close(&fb);
    return found;
}
static void ring_dump(const char *dir, char side, const Rec *r) {
    char p[1024];
    mkdir(dir, 0755);
    for (unsigned i = 0; i < r->n; i++) {
        snprintf(p, sizeof p, "%s/%c-f%06u-%s.bin", dir, side, r->frame, r->b[i].name);
        FILE *f = fopen(p, "wb");
        if (f) { fwrite(r->b[i].d, 1, r->b[i].len, f); fclose(f); }
    }
}

// the "events" block is 16-byte entries (clock, kind | arg << 16, pc, value): name the first pair that differs
static void explain_events(FILE *out, const Blk *a, const Blk *b) {
    static const char *kn[] = { "?", "irq", "dma", "bank", "reg" };
    unsigned na = a->len / 16, nb = b->len / 16, n = na < nb ? na : nb, i = 0;
    while (i < n && !memcmp(a->d + i * 16, b->d + i * 16, 16)) i++;
    if (i == n && na == nb) return;
    for (unsigned side = 0; side < 2; side++) {
        const Blk *x = side ? b : a; unsigned cnt = side ? nb : na;
        if (i >= cnt) { fprintf(out, "    event #%u: %c has none (%u event(s))\n", i, side ? 'B' : 'A', cnt); continue; }
        const uint8_t *q = x->d + i * 16; uint32_t v[4];
        for (unsigned k = 0; k < 4; k++) v[k] = q[k * 4] | q[k * 4 + 1] << 8 | q[k * 4 + 2] << 16 | (uint32_t)q[k * 4 + 3] << 24;
        unsigned kind = v[1] & 0xFFFF; 
        fprintf(out, "    event #%u %c: %s arg=%u clock=%u pc=%08x value=%08x\n", i, side ? 'B' : 'A', kind < 5 ? kn[kind] : "?", v[1] >> 16, v[0], v[2], v[3]);
    }
}

static void explain_vdp2(FILE *out, const DpDsyOptions *o, const Blk *a, const Blk *b)
{
    static const struct { uint16_t at; const char *name; } regs[] = {
        { 0x000, "TVMD" }, { 0x004, "TVSTAT" }, { 0x008, "HCNT" }, { 0x00a, "VCNT" },
        { 0x00e, "RAMCTL" },
        { 0x020, "BGON" }, { 0x028, "CHCTLA" }, { 0x02a, "CHCTLB" },
        { 0x0e0, "SPCTL" }, { 0x0e4, "CRAOFA" }, { 0x0e6, "CRAOFB" }, { 0x0ec, "CCCTL" },
        { 0x110, "CLOFEN" }, { 0x112, "CLOFSL" },
        { 0x114, "COAR" }, { 0x116, "COAG" }, { 0x118, "COAB" },
        { 0x11a, "COBR" }, { 0x11c, "COBG" }, { 0x11e, "COBB" },
    };
    for (size_t i = 0; i < sizeof regs / sizeof regs[0]; ++i) {
        const unsigned at = regs[i].at;
        if (at + 1 >= a->len || at + 1 >= b->len) continue;
        if ((a->d[at] == b->d[at] || ignored(o, a->name, at)) &&
            (a->d[at + 1] == b->d[at + 1] || ignored(o, a->name, at + 1))) continue;
        const unsigned x = a->d[at] << 8 | a->d[at + 1];
        const unsigned y = b->d[at] << 8 | b->d[at + 1];
        fprintf(out, "    VDP2 %-6s A=%04x B=%04x\n", regs[i].name, x, y);
    }
}

static void explain_satclock(FILE *out, const DpDsyOptions *o, const Blk *a, const Blk *b)
{
    static const char *const fields[] = {
        "master cycles", "frame", "slave cycles", "video phase",
        "pending IRQ mask", "SMPC completion", "RTC next tick", "VDP1 draw end",
        "queued IRQ observations", "dropped IRQ observations",
    };
    if (a->len != sizeof fields / sizeof *fields * 8 || a->len != b->len) return;
    for (unsigned i = 0; i < sizeof fields / sizeof *fields; ++i) {
        uint64_t x = 0, y = 0;
        int differs = 0;
        for (unsigned j = 0; j < 8; ++j) {
            const unsigned k = i * 8 + j;
            x |= (uint64_t)a->d[k] << (8 * j);
            y |= (uint64_t)b->d[k] << (8 * j);
            if (a->d[k] != b->d[k] && !ignored(o, a->name, k)) differs = 1;
        }
        if (differs)
            fprintf(out, "    %s: A=%llu B=%llu\n", fields[i], (unsigned long long)x, (unsigned long long)y);
    }
}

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

static uint32_t sh2_word(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

// Recognize MOV.L @(disp,Rn),R0 / AND #3,R0 / CMP/EQ #1,R0 / BT back.
// The frame sample can land anywhere in the four-instruction loop.
static void sh2_diagnose(FILE *out, const Rec *r, char side)
{
    const Blk *cpu = find(r, "sh2"), *ram = find(r, "wram");
    if (!cpu || cpu->len != 96 || !ram || ram->len != 0x100000) return;
    const uint32_t pc = sh2_word(cpu->d + 64);
    // A failed fetch can leave PC at the target or one word beyond it.
    const uint32_t pr = sh2_word(cpu->d + 68);
    const uint32_t call = pr - 4u - 0x06000000u;
    if ((pc == 0 || pc == 2) && !(pr & 1) && call <= ram->len - 4) {
        const uint8_t *op = ram->d + call;
        unsigned reg = op[0] & 15;
        if ((op[0] >> 4) == 4 && op[1] == 0x0b && !sh2_word(cpu->d + reg * 4)) {
            fprintf(out, "  %c frame %u SH-2 possible null call pc=%08x pr=%08x JSR @R%u at %08x R%u=00000000 delay=%02x%02x\n",
                    side, r->frame, pc, pr, reg, pr - 4u, reg, op[2], op[3]);
            // MOV #disp,R0 / MOV.L @(R0,Rm),Rn pairs ending in a delay-slot load.
            unsigned base = op[3] >> 4;
            if (reg && base && base != reg && op[2] < 16 && op[2] != base &&
                (op[3] & 15) == 14 && call >= 6 && op[-2] == 0xe0) {
                for (unsigned back = 6; back <= 18 && back <= call; back += 4) {
                    const uint8_t *load = op - back;
                    if (load[0] != 0xe0 || load[2] >= 16 || load[2] == base || load[3] != op[3]) break;
                    if (load[2] != reg) continue;
                    uint32_t addr = sh2_word(cpu->d + base * 4) + (uint32_t)(int8_t)load[1];
                    uint32_t off = addr - 0x06000000u;
                    if (!(off & 3) && off >= 4 && off <= ram->len - 4)
                        fprintf(out, "    possible R%u source at %08x via R%u slot=%08x value=%08x preceding=%08x\n",
                                reg, pr - back - 2, base, addr, sh2_word(ram->d + off), sh2_word(ram->d + off - 4));
                    break;
                }
            }
        }
    }
    // A stopped HLE Write leaves its BupDir on the caller's stack in high RAM.
    if (pc == 0x0007d708u) {
        const uint32_t dir = sh2_word(cpu->d + 20) - 0x06000000u;
        if (dir <= ram->len - 32) {
            const uint8_t *d = ram->d + dir;
            char name[12];
            for (unsigned i = 0; i < 11; ++i)
                name[i] = d[i] >= 32 && d[i] < 127 ? (char)d[i] : d[i] ? '?' : 0;
            name[11] = 0;
            fprintf(out, "  %c frame %u possible HLE BUP[4] Write name=%s bytes=%u data=%08x mode=%u pr=%08x\n",
                    side, r->frame, name, sh2_word(d + 28), sh2_word(cpu->d + 24),
                    sh2_word(cpu->d + 28), sh2_word(cpu->d + 68));
        }
        return;
    }
    for (unsigned back = 0; back <= 6; back += 2) {
        uint32_t at = pc - 0x06000000u - back;
        if (at > ram->len - 8) continue;
        const uint8_t *op = ram->d + at;
        if (*op != 0x50 || memcmp(op + 2, "\xc9\x03\x88\x01\x89\xfb", 6)) continue;
        uint32_t addr = sh2_word(cpu->d + 4 * (op[1] >> 4)) + 4 * (op[1] & 15);
        if (addr != 0xffffff8cu && addr != 0xffffff9cu) continue;
        fprintf(out, "  %c frame %u SH-2 pc=%08x polling CHCR%u (%08x) while DE=1 TE=0; check DMAOR.DME and channel enable order\n",
                side, r->frame, pc, (addr >> 4) & 1, addr);
        return;
    }
}

static void explain_sh2(FILE *out, const DpDsyOptions *o, const Blk *a, const Blk *b)
{
    static const char *const regs[] = {
        "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11",
        "r12", "r13", "r14", "r15", "pc", "pr", "sr", "gbr", "vbr", "mach", "macl",
    };
    if (a->len != 0x60 || b->len != 0x60) return;
    for (unsigned i = 0; i < sizeof regs / sizeof *regs; ++i) {
        uint32_t x = 0, y = 0;
        int differs = 0;
        for (unsigned j = 0; j < 4; ++j) {
            const unsigned k = i * 4 + j;
            x = x << 8 | a->d[k];
            y = y << 8 | b->d[k];
            if (a->d[k] != b->d[k] && !ignored(o, a->name, k)) differs = 1;
        }
        if (differs) fprintf(out, "    %s: A=%08x B=%08x\n", regs[i], x, y);
    }
}

// "  (m68k_regs.pc+1)": the declared field holding a differing byte, from the capture's .map sidecar (domain_map.h)
static const char *field_label(const DpDmNames *nm, const char *block, uint32_t off, const uint8_t *a, const uint8_t *b, uint32_t len, char *buf, size_t cap) {
    uint32_t fo = 0;
    char t[80];
    if (dp_types_label(dp_dm_names_types(nm), block, off, a, b, len, t, sizeof t)) { snprintf(buf, cap, "  (%s)", t); return buf; }   // typed contents: "TVMD.DISP 0->1"
    const char *f = dp_dm_names_at(nm, block, off, &fo);
    if (!f) return "";
    if (off > fo) snprintf(buf, cap, "  (%s+%u)", f, off - fo); else snprintf(buf, cap, "  (%s)", f);
    return buf;
}

int dp_dsy_compare(const char *pa, const char *pb, DpDsyOptions *o, FILE *out, uint32_t *compared) {
    if (dp_dsy_is_hash(pa) || dp_dsy_is_hash(pb)) return dp_dsh_compare(pa, pb, o, out, compared);
    DsyReader fa = {0}, fb = {0};
    if (!dsy_open(&fa, pa, 0) || !dsy_open(&fb, pb, 0)) {
        dsy_close(&fa); dsy_close(&fb);
        fprintf(out, "desync: cannot open %s / %s as DSY captures\n", pa, pb);
        return -1;
    }
    fa.allow_empty = fb.allow_empty = 1;
    fa.want = fb.want = o->domains;
    fa.nwant = fb.nwant = o->domain_count;
    fb.in_progress = o->live_b;
    char mp[1100], lbl[96]; snprintf(mp, sizeof mp, "%s.map", pa);
    DpDmNames *names = dp_dm_names_load(mp);
    if (!names && fa.meta) names = dp_dm_names_parse(fa.meta);   // a DSY4 capture describes itself
    unsigned W = o->window ? o->window : 32, show = o->show ? o->show : 32;
    Rec tmp = {0};
    if (o->from && (!dsy_goto(&fa, o->from) || !dsy_goto(&fb, o->from))) {
        fprintf(out, "desync: capture ended before frame %u\n", o->from);
        dsy_close(&fa); dsy_close(&fb);
        return -1;
    }
    if (!skip_to(&fa, o->offset_a, &tmp) || !skip_to(&fb, o->offset_b, &tmp)) {
        fprintf(out, "desync: capture ended before the requested offset\n");
        dsy_close(&fa); dsy_close(&fb);
        return -1;
    }
    Rec *ra = calloc(W, sizeof *ra), *rb = calloc(W, sizeof *rb);
    uint32_t n = 0, tolerated = 0, t_max = 0, t_first = 0; int rc = 0;
    if (o->search) {   // the boot lengths differ (HLE vs real BIOS): find the offset before the first comparison
        uint32_t bc = 0, cc = 0;
        const int found = drift_search(pa, pb, o, 0, 0, out, &bc, &cc);
        if (found != INT_MIN) {
            o->offset_b = found;
            if (!dsy_reseek(&fb, pb, o, o->offset_b, &tmp)) {
                fprintf(out, "desync: capture ended at the searched offset %d\n", found);
                dsy_close(&fa); dsy_close(&fb); free(ra); free(rb);
                return -1;
            }
        }
    }
    unsigned identical_run = 0;
    for (;; n++) {
        Rec *a = &ra[n % W], *b = &rb[n % W];
        rec_free(a); rec_free(b);
        int sa = dsy_next(&fa, a);
        int sb = sa == 1 ? dsy_next(&fb, b) : 0;
        if (sa < 0 || sb < 0) { rc = -1; break; }
        if (!sa || !sb) break;
        for (int i = 0; i < o->domain_count; i++) {
            if ((find(a, o->domains[i]) && find(b, o->domains[i])) || o->soft_domains) continue;
            fprintf(out, "desync: domain %s missing from A frame %u or B frame %u\n",
                    o->domains[i], a->frame, b->frame);
            rc = -1;
            break;
        }
        if (rc < 0) break;
        if (!n && !o->domain_count) {
            unsigned shared = 0;
            for (unsigned i = 0; i < a->n; ++i) {
                if (find(b, a->b[i].name)) ++shared;
                else fprintf(out, "  block %-10s only in A\n", a->b[i].name);
            }
            for (unsigned i = 0; i < b->n; ++i)
                if (!find(a, b->b[i].name)) fprintf(out, "  block %-10s only in B\n", b->b[i].name);
            if (!shared && (a->n || b->n)) {
                fprintf(out, "desync: no common domains in A frame %u and B frame %u\n", a->frame, b->frame);
                rc = -1;
                break;
            }
        }
        uint32_t bad = 0, total = 0;
        if (o->baseline && !n) {
            for (unsigned i = 0; i < a->n; i++) { const Blk *y = find(b, a->b[i].name); if (y) baseline_take(&a->b[i], y); }
            fprintf(out, "baseline: the bytes that differ at the first compared frame (A f%u / B f%u) are ignored\n", a->frame, b->frame);
        }
        for (unsigned i = 0; i < a->n; i++) {
            const Blk *y = find(b, a->b[i].name);
            uint32_t first = 0;
            if (!y) continue;
            const uint32_t d = block_diffs(o, &a->b[i], y, &first);
            total += d;
            if (d) bad++;
        }
        if (o->search && total > DRIFT_TRIGGER && n) {   // the streams slipped: find the offset again and re-do this frame
            uint32_t bc = 0, cc = 0;
            const int found = drift_search(pa, pb, o, n, 0, out, &bc, &cc);
            if (found != INT_MIN) {
                o->offset_b = found;
                if (!dsy_reseek(&fb, pb, o, o->offset_b + n + 1, &tmp)) {
                    fprintf(out, "desync: capture ended at the searched offset %d\n", found);
                    rc = -1;
                    break;
                }
                rec_free(a); rec_free(b);
                n--;
                continue;
            }
        }
        for (unsigned i = 0; i < a->n; i++) {
            const Blk *y = find(b, a->b[i].name);
            uint32_t first = 0;
            if (y && block_diffs(o, &a->b[i], y, &first)) bad++;
        }
        if (o->persist) {
            uint32_t held = 0;
            for (unsigned i = 0; i < a->n; i++) { const Blk *y = find(b, a->b[i].name); if (y) held += persist_step(o, &a->b[i], y); }
            if (o->until) {
                if (a->frame < o->until) continue;
                persist_onsets(out, o, a->frame, held, show);
                total = held; rc = held != 0;
                break;
            }
            if (!held) continue;
            persist_mask(o);
            fprintf(out, "persist: %u byte(s) have differed for %u frames, since A frame %u\n", held, o->persist, a->frame - o->persist + 1);
            total = held;
        }
        if (!bad) {
            if (++identical_run == 8) {
                sh2_diagnose(out, a, 'A');
                sh2_diagnose(out, b, 'B');
            }
            continue;
        }
        identical_run = 0;
        if (o->tolerance && total <= o->tolerance) {   // transient: walked past, summarised at the end
            if (!tolerated++) t_first = n;
            if (total > t_max) t_max = total;
            continue;
        }
        sh2_diagnose(out, a, 'A');
        sh2_diagnose(out, b, 'B');
        rc = 1;
        fprintf(out, "DESYNC at compared frame %u (A frame %u, B frame %u)\n", n, a->frame, b->frame);
        for (unsigned i = 0; i < a->n; i++) {
            const Blk *y = find(b, a->b[i].name);
            if (!y) {
                if (n) fprintf(out, "  block %-10s only in A\n", a->b[i].name);
                continue;
            }
            uint32_t first = 0, d = block_diffs(o, &a->b[i], y, &first);
            if (!d) continue;
            fprintf(out, "  block %-10s %u byte(s) differ (len A %u, B %u), first at +%04x%s\n", a->b[i].name, d, a->b[i].len, y->len, first, field_label(names, a->b[i].name, first, a->b[i].d, y->d, a->b[i].len < y->len ? a->b[i].len : y->len, lbl, sizeof lbl));
            unsigned shown = 0;
            if (o->ranges && !strcmp(a->b[i].name, "image")) {   // the picture: differing pixels per scanline (320 px of 3 bytes)
                const uint32_t m = a->b[i].len < y->len ? a->b[i].len : y->len;
                for (uint32_t row = 0; row * 960 < m && shown < show; row++) {
                    uint32_t cnt = 0, fx = 0;
                    for (uint32_t x = 0; x < 320 && row * 960 + x * 3 + 2 < m; x++) {
                        const uint8_t *pa = a->b[i].d + row * 960 + x * 3, *pb = y->d + row * 960 + x * 3;
                        if (pa[0] != pb[0] || pa[1] != pb[1] || pa[2] != pb[2]) { if (!cnt) fx = x; cnt++; }
                    }
                    if (cnt) { fprintf(out, "    line %3u  %u px differ, first at x=%u\n", row, cnt, fx); shown++; }
                }
            } else
            if (o->ranges) {   // merged runs: [lo-hi] n bytes, first A/B values
                const uint32_t m = a->b[i].len < y->len ? a->b[i].len : y->len;
                for (uint32_t k = 0; k < m && shown < show;) {
                    if (a->b[i].d[k] == y->d[k] || ignored(o, a->b[i].name, k)) { k++; continue; }
                    uint32_t lo = k, hi = k, cnt = 0;
                    for (uint32_t j = k; j < m && j <= hi + 16; j++) if (a->b[i].d[j] != y->d[j] && !ignored(o, a->b[i].name, j)) { hi = j; cnt++; }
                    fprintf(out, "    +%05x..+%05x  %u byte(s)  first A=%02x B=%02x%s\n", lo, hi, cnt, a->b[i].d[lo], y->d[lo], field_label(names, a->b[i].name, lo, a->b[i].d, y->d, m, lbl, sizeof lbl));
                    shown++; k = hi + 1;
                }
            } else
            for (uint32_t k = 0; k < a->b[i].len && k < y->len && shown < show; k++)
                if (a->b[i].d[k] != y->d[k] && !ignored(o, a->b[i].name, k)) { fprintf(out, "    +%04x  A=%02x  B=%02x%s\n", k, a->b[i].d[k], y->d[k], field_label(names, a->b[i].name, k, a->b[i].d, y->d, a->b[i].len < y->len ? a->b[i].len : y->len, lbl, sizeof lbl)); shown++; }
            if (!strcmp(a->b[i].name, "events")) explain_events(out, &a->b[i], y);
            if (!strcmp(a->b[i].name, "satclock")) explain_satclock(out, o, &a->b[i], y);
            if (!strcmp(a->b[i].name, "vdp2reg")) explain_vdp2(out, o, &a->b[i], y);
            if (!strcmp(a->b[i].name, "sh2") || !strcmp(a->b[i].name, "sh2s"))
                explain_sh2(out, o, &a->b[i], y);
        }
        if (n) for (unsigned i = 0; i < b->n; i++)
            if (!find(a, b->b[i].name)) fprintf(out, "  block %-10s only in B\n", b->b[i].name);
        // history: the window's earlier frames, oldest first, with the per-block difference count (all ignored bytes excluded)
        unsigned have = n + 1 < W ? n + 1 : W;
        fprintf(out, "  window (%u frames kept%s):\n", have, o->ring_dir ? ", dumped" : "");
        for (unsigned k = have; k-- > 0;) {
            Rec *wa = &ra[(n - k) % W], *wb = &rb[(n - k) % W];
            fprintf(out, "    A f%u / B f%u:", wa->frame, wb->frame);
            for (unsigned i = 0; i < wa->n; i++) {
                const Blk *y = find(wb, wa->b[i].name); uint32_t first = 0;
                fprintf(out, " %s=%u", wa->b[i].name, y ? block_diffs(o, &wa->b[i], y, &first) : 0);
            }
            fputc('\n', out);
            if (o->ring_dir) { ring_dump(o->ring_dir, 'A', wa); ring_dump(o->ring_dir, 'B', wb); }
        }
        break;
    }
    if (!rc && tolerated) fprintf(out, "tolerated %u frame(s) within %u byte(s), first at compared frame %u\n", tolerated, t_max, t_first);
    if (!rc) fprintf(out, "identical over %u frame(s)\n", n);
    track_free();
    if (compared) *compared = n;
    for (unsigned i = 0; i < W; i++) { rec_free(&ra[i]); rec_free(&rb[i]); }
    free(ra); free(rb); dsy_close(&fa); dsy_close(&fb); dp_dm_names_free(names);
    return rc;
}

typedef struct {
    const char *status;
    char domain[24];
    uint32_t matched, frame_a, frame_b, offset;
    uint8_t value_a, value_b;
    int code;
    uint32_t diff_bytes;                 // differing bytes of the first diverging frame (selected domains, ignored ranges excluded)
    char domains[8][24]; int ndomains;   // the domains that differ in that frame
    const char *persistence;             // with sustain: "sustained" | "transient" | "unresolved"
    uint32_t healed_frame;               // transient: the first frame that matches again
    uint32_t sus_frame, sus_offset;      // transient first difference: where the first sustained one starts (0: none found)
    char sus_domain[24]; uint8_t sus_a, sus_b;
    char note[256];                      // platform landmark decoding of the diverging frame ("" when none)
} DsyResult;

static int selected_domain(const char *name, int count, char **domains) {
    if (!count) return 1;
    for (int i = 0; i < count; i++)
        if (!strcmp(name, domains[i])) return 1;
    return 0;
}

// Neo Geo MVS BIOS (sp-s2) WRAM landmarks: the boot / start-press handshake fields, at bus $10FD80-$10FDFF
// (offsets in the 64 KiB wram domain, which starts at $100000).  When a divergence lands in this page the
// inspect report names the fields on both sides instead of one raw byte offset.
static const struct { uint16_t off; const char *name; int bytes; } ng_marks[] = {
    {0xfd81, "user_request", 1},   // 2: title/attract, 3: start-game request (consumed -> mission start)
    {0xfd98, "in_mirror", 8},      // BIOS mirror of P1/P2/start/coin ports (a press updates here first)
    {0xfdaf, "decision", 6},       // game<->BIOS decision area ($10FDAF, $10FDB0, $10FDB4)
    {0xfdda, "countdown", 2},      // BIOS countdown ($10FDDA-B)
};

// both sides' landmark values as " name=A... B..."; assumes x/y are the 64 KiB wram blocks of the diverging frame
static void ng_wram_note(const Blk *x, const Blk *y, char *out, size_t cap) {
    out[0] = 0;
    size_t n = (size_t)snprintf(out, cap, "neogeo bios:");
    for (size_t i = 0; i < sizeof ng_marks / sizeof *ng_marks && n < cap; i++) {
        n += (size_t)snprintf(out + n, cap - n, " %s A=", ng_marks[i].name);
        for (int k = 0; k < ng_marks[i].bytes && n < cap; k++)
            n += (size_t)snprintf(out + n, cap - n, "%02x", x->d[ng_marks[i].off + k]);
        n += (size_t)snprintf(out + n, cap - n, " B=");
        for (int k = 0; k < ng_marks[i].bytes && n < cap; k++)
            n += (size_t)snprintf(out + n, cap - n, "%02x", y->d[ng_marks[i].off + k]);
    }
    if (x->d[ng_marks[0].off] != y->d[ng_marks[0].off]) {
        const uint8_t a = x->d[ng_marks[0].off], b = y->d[ng_marks[0].off];
        if (!memcmp(x->d + ng_marks[1].off, y->d + ng_marks[1].off, ng_marks[1].bytes))
            snprintf(out + n, cap - n, "; the press is mirrored identically on both sides but only one consumed it (3 = start-game request)");
        else
            snprintf(out + n, cap - n, "; the BIOS start handshake diverged (3 = start-game request, seen %02x / %02x)", a, b);
    }
}

// Linear scan for the first run of `sustain` consecutive differing frames (a transient first difference hides it).
static void find_sustained(const char *pa, const char *pb, int domain_count, char **domains, const DpDsyOptions *options, int sustain, DsyResult *r) {
    DsyReader fa = {0}, fb = {0}; Rec a = {0}, b = {0};
    if (!dsy_open(&fa, pa, '2') || !dsy_open(&fb, pb, '2')) goto out;
    fa.strict = fb.strict = fa.quiet = fb.quiet = 1;
    int run = 0; uint32_t start = 0, off = 0; char dom[24] = ""; uint8_t va = 0, vb = 0;
    while (dsy_next(&fa, &a) == 1 && dsy_next(&fb, &b) == 1) {
        int any = 0; uint32_t foff = 0; const char *fdom = NULL; uint8_t fva = 0, fvb = 0;
        for (unsigned i = 0; i < a.n; i++) {
            const Blk *x = &a.b[i], *y = find(&b, x->name); uint32_t first = 0;
            if (!y || x->len != y->len || !selected_domain(x->name, domain_count, domains) || !block_diffs(options, x, y, &first)) continue;
            if (!any) { any = 1; foff = first; fdom = x->name; fva = x->d[first]; fvb = y->d[first]; }
        }
        if (any) {
            if (!run++) { start = a.frame; off = foff; snprintf(dom, sizeof dom, "%s", fdom); va = fva; vb = fvb; }
            if (run >= sustain) { r->sus_frame = start; r->sus_offset = off; strcpy(r->sus_domain, dom); r->sus_a = va; r->sus_b = vb; break; }
        } else run = 0;
        rec_free(&a); rec_free(&b);
    }
out:
    rec_free(&a); rec_free(&b); dsy_close(&fa); dsy_close(&fb);
}

static DsyResult inspect_pair(const char *pa, const char *pb, int domain_count, char **domains, int sampled, const DpDsyOptions *options, int sustain, const char *platform) {
    DsyReader fa = {0}, fb = {0};
    DsyResult r = {.status = "invalid_stream", .code = 2};
    Rec a = {0}, b = {0};
    uint32_t last = 0;
    if (!dsy_open(&fa, pa, '2') || !dsy_open(&fb, pb, '2')) goto done;
    fa.strict = fb.strict = fa.quiet = fb.quiet = 1;

    for (;;) {
        int sa = dsy_next(&fa, &a), sb = dsy_next(&fb, &b);
        r.frame_a = sa == 1 ? a.frame : 0;
        r.frame_b = sb == 1 ? b.frame : 0;
        if (sa < 0 || sb < 0) break;
        if (!sa && !sb) {
            r.status = r.matched ? "match" : "empty_stream";
            r.code = r.matched ? 0 : 2;
            break;
        }
        if ((sa && a.frame <= last) || (sb && b.frame <= last)) break;
        if (!sa || !sb || a.frame != b.frame || (last && !sampled && a.frame != last + 1)) {
            r.status = "unaligned";
            r.code = 2;
            break;
        }
        if (!a.n || !b.n) {
            r.status = "no_domains";
            break;
        }
        for (int i = 0; i < domain_count; i++) {
            if (!find(&a, domains[i]) || !find(&b, domains[i])) {
                r.status = find(&a, domains[i]) ? "domain_missing_in_b" : "domain_missing_in_a";
                snprintf(r.domain, sizeof r.domain, "%s", domains[i]);
                goto done;
            }
        }
        for (unsigned i = 0; i < a.n; i++) {
            const Blk *x = &a.b[i], *y = find(&b, x->name);
            if (!selected_domain(x->name, domain_count, domains)) continue;
            if (!y || x->len != y->len) {
                r.status = y ? "domain_size_mismatch" : "domain_missing_in_b";
                strcpy(r.domain, x->name);
                goto done;
            }
        }
        for (unsigned i = 0; i < b.n; i++) {
            if (!domain_count && !find(&a, b.b[i].name)) {
                r.status = "domain_missing_in_a";
                strcpy(r.domain, b.b[i].name);
                goto done;
            }
        }
        for (unsigned i = 0; i < a.n; i++) {
            const Blk *x = &a.b[i], *y = find(&b, x->name);
            uint32_t first = 0, d;
            if (!selected_domain(x->name, domain_count, domains) || !(d = block_diffs(options, x, y, &first))) continue;
            if (r.code != 1) {
                r.offset = first; r.value_a = x->d[first]; r.value_b = y->d[first];
                r.status = "diverged"; r.code = 1; strcpy(r.domain, x->name);
                const Blk *wx = find(&a, "wram"), *wy = find(&b, "wram");
                if (platform && !strcmp(platform, "neogeo") && wx && wy && wx->len == 0x10000 && wy->len == 0x10000)
                    ng_wram_note(wx, wy, r.note, sizeof r.note);
            }
            r.diff_bytes += d;
            if (r.ndomains < 8) snprintf(r.domains[r.ndomains++], sizeof r.domains[0], "%s", x->name);
        }
        if (r.code == 1) {
            if (sustain > 0) {   // does the difference persist? `sustain` consecutive differing frames make it sustained
                int run = 1; r.persistence = "unresolved";
                while (run < sustain) {
                    rec_free(&a); rec_free(&b);
                    if (dsy_next(&fa, &a) != 1 || dsy_next(&fb, &b) != 1) break;
                    int any = 0;
                    for (unsigned i = 0; i < a.n && !any; i++) {
                        const Blk *x = &a.b[i], *y = find(&b, x->name); uint32_t first;
                        any = y && x->len == y->len && selected_domain(x->name, domain_count, domains) && block_diffs(options, x, y, &first);
                    }
                    if (!any) { r.persistence = "transient"; r.healed_frame = a.frame; break; }
                    run++;
                }
                if (run >= sustain) r.persistence = "sustained";
                else if (r.healed_frame) find_sustained(pa, pb, domain_count, domains, options, sustain, &r);
            }
            break;
        }
        last = a.frame;
        r.matched++;
        rec_free(&a);
        rec_free(&b);
    }
done:
    rec_free(&a);
    rec_free(&b);
    dsy_close(&fa); dsy_close(&fb);
    return r;
}

int dp_dsy_inspect(int count, char **paths, FILE *out, int json,
                   int domain_count, char **domains, int sampled, const char *platform) {
    return dp_dsy_inspect_ex(count, paths, out, json, domain_count, domains, sampled, NULL, 0, 0, platform);
}
int dp_dsy_inspect_ex(int count, char **paths, FILE *out, int json, int domain_count, char **domains, int sampled,
                      const DpDsyIgnore *ignore, unsigned nignore, int sustain, const char *platform) {
    DpDsyOptions options = {0}; options.ignore = ignore; options.nignore = nignore;
    int code = 0;
    if (json) fputs("[\n", out);
    for (int i = 1; i < count; i++) {
        DsyResult r = inspect_pair(paths[0], paths[i], domain_count, domains, sampled, &options, sustain, platform);
        if (r.code > code) code = r.code;
        if (json) {
            fprintf(out, "%s  {\"reference\":0,\"candidate\":%d,\"status\":\"%s\","
                    "\"matched\":%u,\"frame_a\":%u,\"frame_b\":%u,\"domain\":\"%s\",\"offset\":%u,\"value_a\":%u,\"value_b\":%u",
                    i > 1 ? ",\n" : "", i, r.status, r.matched, r.frame_a, r.frame_b, r.domain, r.offset, r.value_a, r.value_b);
            if (r.code == 1) {
                fprintf(out, ",\"diff_bytes\":%u,\"domains\":[", r.diff_bytes);
                for (int k = 0; k < r.ndomains; k++) fprintf(out, "%s\"%s\"", k ? "," : "", r.domains[k]);
                fputc(']', out);
                if (r.persistence) { fprintf(out, ",\"persistence\":\"%s\"", r.persistence); if (r.healed_frame) fprintf(out, ",\"healed_frame\":%u", r.healed_frame); }
                if (r.sus_frame) fprintf(out, ",\"sustained_frame\":%u,\"sustained_domain\":\"%s\",\"sustained_offset\":%u,\"sustained_value_a\":%u,\"sustained_value_b\":%u", r.sus_frame, r.sus_domain, r.sus_offset, r.sus_a, r.sus_b);
                if (*r.note) fprintf(out, ",\"note\":\"%s\"", r.note);
            }
            fputc('}', out);
        } else {
            fprintf(out, "%s / %s: %s after %u matching frame(s) (A=%u B=%u)",
                    paths[0], paths[i], r.status, r.matched, r.frame_a, r.frame_b);
            if (*r.domain) fprintf(out, " block %s", r.domain);
            if (r.code == 1) {
                fprintf(out, " +%04x A=%02x B=%02x, %u byte(s) in", r.offset, r.value_a, r.value_b, r.diff_bytes);
                for (int k = 0; k < r.ndomains; k++) fprintf(out, " %s", r.domains[k]);
                if (r.persistence) fprintf(out, " [%s%s]", r.persistence, r.healed_frame ? ", matches again later" : "");
                if (r.sus_frame) fprintf(out, "; first sustained difference: frame %u %s +%04x A=%02x B=%02x", r.sus_frame, r.sus_domain, r.sus_offset, r.sus_a, r.sus_b);
                if (*r.note) fprintf(out, "\n  %s", r.note);
            }
            fputc('\n', out);
        }
    }
    if (json) fputs("\n]\n", out);
    return code;
}

// Rolling hash over every byte alignment. Confirm matches against the full payload.
static uint32_t sector_hash(const uint8_t *p) {
    uint32_t h = 0;
    for (unsigned i = 0; i < 2048; i++) h = h * 16777619u + p[i];
    return h;
}

int dp_dsy_sectors(const char *capture, const char *path, uint32_t first, uint32_t last, const char *domain, FILE *out) {
    enum { buckets = 65536, raw = 2352 };
    FILE *track = fopen(path, "rb");
    if (!track) { perror(path); return 2; }
    long size = fseek(track, 0, SEEK_END) ? -1 : ftell(track);
    rewind(track);
    if (size <= 0 || size % raw || size > 1024L * 1024 * 1024) {
        fprintf(stderr, "expected a raw MODE1 or MODE2/2352 track up to 1 GiB\n");
        fclose(track); return 2;
    }
    unsigned count = size / raw;
    typedef struct { uint32_t hash, next; uint8_t xa, file, channel, data[2048]; } Sector;
    Sector *s = calloc(count + 1, sizeof *s);
    unsigned *head = calloc(buckets, sizeof *head);
    int rc = 2;
    if (!s || !head) goto done;
    for (unsigned i = 1; i <= count; i++) {
        uint8_t buf[raw];
        if (fread(buf, 1, raw, track) != raw || (buf[15] != 1 && buf[15] != 2)) {
            fprintf(stderr, "invalid raw sector at index %u\n", i - 1); goto done;
        }
        if (buf[15] == 2) {
            if ((buf[18] & 32) || memcmp(buf + 16, buf + 20, 4)) continue;
            s[i].xa = 1;
            s[i].file = buf[16];
            s[i].channel = buf[17];
        }
        memcpy(s[i].data, buf + (s[i].xa ? 24 : 16), 2048);
        if (!memcmp(s[i].data, s[0].data, 2048)) continue;
        s[i].hash = sector_hash(s[i].data);
        unsigned b = s[i].hash % buckets;
        s[i].next = head[b]; head[b] = i;
    }
    DsyReader reader;
    if (!dsy_open(&reader, capture, 0)) goto done;
    reader.want = &domain; reader.nwant = 1; reader.allow_empty = 1;
    uint32_t power = 1;
    for (unsigned i = 0; i < 2048; i++) power *= 16777619u;
    Rec prev = {0}, cur = {0};
    while (dsy_next(&reader, &cur) == 1) {
        const Blk *m = dsy_find(&cur, domain), *old = dsy_find(&prev, domain);
        if (cur.frame >= first && cur.frame <= last) {
            if (!m || m->len < 2048) { fprintf(stderr, "missing or short %s\n", domain); break; }
            uint32_t h = sector_hash(m->d);
            for (uint32_t j = 0; j <= m->len - 2048; j++) {
                const uint8_t *p = m->d + j;
                if (j) h = h * 16777619u + p[2047] - power * p[-1];
                for (unsigned k = head[h % buckets]; k; k = s[k].next) {
                    if (s[k].hash != h || memcmp(p, s[k].data, 2048)) continue;
                    if (old && old->len == m->len && !memcmp(old->d + j, p, 2048)) break;
                    if (s[k].xa)
                        fprintf(out, "f%u %s+%05x BIN=%u XA file=%u channel=%u\n",
                                cur.frame, domain, j, k - 1, s[k].file, s[k].channel);
                    else fprintf(out, "f%u %s+%05x LBA=%u FAD=%u\n", cur.frame, domain, j, k - 1, k + 149);
                }
            }
        }
        if (cur.frame >= last) { if (cur.frame == last) rc = 0; break; }
        rec_free(&prev); prev = cur; cur = (Rec){0};
    }
    if (rc) fprintf(stderr, "cannot complete sector scan through frame %u\n", last);
    rec_free(&prev); rec_free(&cur); dsy_close(&reader);
done:
    free(head); free(s); fclose(track);
    return rc;
}
