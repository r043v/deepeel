#define _POSIX_C_SOURCE 200809L
#include "flightrec.h"
#include "../core/desync.h"
#include "../explore/md_ref_feed.h"
#include <errno.h>
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

// Weak links to fbwatch & desync so standalone kernel tests link cleanly.
extern int dp_fb_ref_active(int i) __attribute__((weak));
extern const char *dp_fb_ref_name(int i) __attribute__((weak));
extern int dp_fb_ref_read(int i, uint32_t *out, int *w, int *h, uint32_t *vframe, uint32_t *total, int *done) __attribute__((weak));
extern void dp_fb_set_diff(int i, uint32_t vframe, double diff_pct, int diverged) __attribute__((weak));
extern int dp_dsy_capture(DpDsyWriter *w, DpMachine *m, uint32_t frame) __attribute__((weak));

static atomic_int g_dump_req;
static char g_dump_why[96] = "manual-hotkey";
void dp_flight_global_request_dump(void) { atomic_store(&g_dump_req, 1); }
void dp_flight_global_request_dump_why(const char *why) { snprintf(g_dump_why, sizeof g_dump_why, "%s", why && *why ? why : "manual-hotkey"); atomic_store(&g_dump_req, 1); }
int dp_flight_global_take_dump(void) { return atomic_exchange(&g_dump_req, 0); }

enum {
    FR_SCREEN_RING = 16,
    FR_DSY_RING    = 16,
    FR_DSY_SNAP    = 8,
    FR_STAT_RING   = 256,
    FR_NREF        = 3
};

typedef struct {
    uint64_t frame;
    uint64_t steps_total;
    uint64_t state_hash;
    uint32_t pc;
    uint32_t input_mask;
    uint8_t *data;
} RamSnap;

typedef struct {
    uint64_t frame;
    int      w, h;
    uint32_t *px;
} ScreenSlot;

typedef struct {
    uint64_t frame;
    uint8_t *buf;
    size_t   len;
    int      snap;   // a full record (every block whole); the others are runs against the previous record
} DsySlot;

typedef struct {
    uint64_t frame;
    uint32_t pc_start, pc_end;
    uint32_t steps;
    uint32_t io_reads, io_writes;
    uint32_t dma_ops;
    uint64_t dma_bytes;
    uint64_t rom_cov;
    uint64_t state_hash;
    uint32_t input_mask;
    uint32_t ref_vframe;
    uint32_t diff_px, tot_px;
    double   diff_pct;
    double   mae;
} FrameStat;

struct DpFlightRec {
    DpFlightConfig cfg;
    char dir_buf[512];
    int  dir_ready;
    int  jump_header_written;
    char last_jump_path[640];
    uint64_t last_jump_frame;

    uint32_t state_bytes;
    uint32_t prev_input;   // pad of the previous frame, for the --dump-on-input edge
    uint32_t cur_frame;
    uint32_t cur_seq;
    uint32_t cur_pc_start;
    uint32_t cur_io_reads, cur_io_writes;
    uint32_t cur_dma_ops;
    uint64_t cur_dma_bytes;
    uint64_t total_steps;

    // Power-of-two opcode + hardware event ring
    DpFlightEvent *events;
    uint32_t ev_cap, ev_mask;
    uint64_t ev_head;

    // Rolling RAM snapshot ring
    RamSnap *snaps;
    uint32_t snap_cap;
    uint32_t snap_head;
    uint32_t snap_count;
    uint8_t *snap_pool;

    // Rolling in-RAM DSY4 hardware-domain ring
    DsySlot  dsy[FR_DSY_RING];
    uint32_t dsy_cap;
    uint32_t dsy_head;
    uint32_t dsy_count;
    DpDsyWriter dsy_w;   // one incremental writer (DSY4) whose output goes to a memstream per slot
    uint8_t *dsy_hdr; size_t dsy_hlen;   // the capture header (magic, meta, domain map) the writer emitted with the first record: kept apart, a dump starts with it

    // Rolling candidate screen ring (for exact frame-matched ref comparison)
    ScreenSlot screens[FR_SCREEN_RING];
    uint32_t   scr_head;
    uint32_t   scr_count;

    // Per-frame telemetry ring
    FrameStat stats[FR_STAT_RING];
    uint32_t  stat_head;
    uint32_t  stat_count;

    // Reference comparison tracking per feed
    uint32_t *ref_buf;
    uint32_t  ref_last_vframe[FR_NREF];
    uint32_t  ref_consec_div[FR_NREF];
    int       ref_off[FR_NREF];        // candidate-frame offset (-1/0/+1) that best matches the reference screen
    int       ref_off_shown[FR_NREF];
    uint32_t  ref_consec_ok[FR_NREF];
    int       ref_latched[FR_NREF];

    // Summary counters
    uint32_t disk_snaps;
    uint32_t diverges;
    uint32_t last_diverge_frame;
    double   last_diff_pct;
    double   max_diff_pct;
    char     last_dump_dir[512];
    int      manual_dump;
    char     manual_reason[64];
};

static int mkdir_p(const char *path) {
    char tmp[640];
    size_t n = strlen(path);
    if (!n || n >= sizeof tmp) return 0;
    memcpy(tmp, path, n + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, 0777) != 0 && errno != EEXIST) return 0;
            *p = '/';
        }
    }
    return mkdir(tmp, 0777) == 0 || errno == EEXIST;
}

static uint32_t prev_pow2(uint32_t v) {
    if (v == 0) return 0;
    uint32_t p = 1;
    while ((p << 1) && (p << 1) <= v) p <<= 1;
    return p;
}

static void ensure_dir(DpFlightRec *fr) {
    if (fr->dir_ready) return;
    if (fr->cfg.dir && fr->cfg.dir[0]) {
        snprintf(fr->dir_buf, sizeof fr->dir_buf, "%s", fr->cfg.dir);
    } else {
        const char *plat = fr->cfg.platform && fr->cfg.platform[0] ? fr->cfg.platform : "core";
        time_t now = time(NULL);
        struct tm tm;
        localtime_r(&now, &tm);
        snprintf(fr->dir_buf, sizeof fr->dir_buf,
                 "output/flight/%s-%04d%02d%02d-%02d%02d%02d-%d",
                 plat, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                 tm.tm_hour, tm.tm_min, tm.tm_sec, (int)getpid());
    }
    mkdir_p(fr->dir_buf);
    fr->dir_ready = 1;
}

static inline void push_ev(DpFlightRec *fr, DpFlightEvent ev) {
    if (!fr || !fr->events) return;
    fr->events[fr->ev_head & fr->ev_mask] = ev;
    fr->ev_head++;
}

DpFlightRec *dp_flight_create(const DpFlightConfig *cfg, DpMachine *m) {
    if (!cfg || !cfg->ram_mb) return NULL;
    DpFlightRec *fr = calloc(1, sizeof *fr);
    if (!fr) return NULL;
    fr->cfg = *cfg;
    if (!fr->cfg.ram_snap_every) fr->cfg.ram_snap_every = 1;
    if (!fr->cfg.diverge_frames) fr->cfg.diverge_frames = 1;
    if (!fr->cfg.diverge_tol) fr->cfg.diverge_tol = 16;

    const uint64_t total_bytes = (uint64_t)fr->cfg.ram_mb * 1024ull * 1024ull;
    fr->state_bytes = (m && m->state_bytes) ? m->state_bytes(m) : 0;

    // Budget partition:
    // - ~50% opcode + hardware event ring (power-of-two entries)
    // - ~40% rolling full machine-state snapshots in RAM
    // - ~10% DSY4 + screen rings (fixed small cap bounded by remaining budget)
    uint64_t ev_budget = total_bytes / 2u;
    if (ev_budget < 256u * 1024u) ev_budget = 256u * 1024u;
    uint32_t ev_want = (uint32_t)(ev_budget / sizeof(DpFlightEvent));
    if (ev_want > (1u << 24)) ev_want = 1u << 24;
    fr->ev_cap = prev_pow2(ev_want);
    if (fr->ev_cap < 1024u) fr->ev_cap = 1024u;
    fr->ev_mask = fr->ev_cap - 1u;
    fr->events = malloc((size_t)fr->ev_cap * sizeof(DpFlightEvent));
    if (!fr->events) { free(fr); return NULL; }

    uint64_t used = (uint64_t)fr->ev_cap * sizeof(DpFlightEvent);
    uint64_t rem = total_bytes > used ? total_bytes - used : 0;

    // Reserve up to ~8 MiB for DSY4 + screen rings if budget allows.
    uint64_t aux_reserve = rem > 16ull * 1024 * 1024 ? 8ull * 1024 * 1024 : rem / 4u;
    uint64_t snap_budget = rem > aux_reserve ? rem - aux_reserve : 0;

    if (fr->state_bytes && m && m->save && snap_budget >= fr->state_bytes) {
        uint32_t cap = (uint32_t)(snap_budget / fr->state_bytes);
        if (cap > 512u) cap = 512u;
        if (cap < 2u && snap_budget >= fr->state_bytes) cap = 1u;
        fr->snaps = calloc(cap, sizeof(RamSnap));
        fr->snap_pool = malloc((size_t)cap * fr->state_bytes);
        if (fr->snaps && fr->snap_pool) {
            fr->snap_cap = cap;
            for (uint32_t i = 0; i < cap; i++)
                fr->snaps[i].data = fr->snap_pool + (size_t)i * fr->state_bytes;
        } else {
            free(fr->snaps); fr->snaps = NULL;
            free(fr->snap_pool); fr->snap_pool = NULL;
        }
    }

    fr->dsy_cap = aux_reserve >= 1024u * 1024u ? FR_DSY_RING : 4u;
    fr->ref_buf = malloc((size_t)DP_MDRF_MAX_W * DP_MDRF_MAX_H * sizeof(uint32_t));
    if (!fr->ref_buf) { dp_flight_destroy(fr); return NULL; }

    if (fr->cfg.dir && fr->cfg.dir[0]) ensure_dir(fr);

    fprintf(stderr,
            "deepeel: flight recorder active (%u MiB quota: %u events [%.1f MiB], "
            "%u RAM snapshots [%.1f MiB, every %u f], %u DSY4 frames, disk jump every %u f, diverge >= %.1f%%)\n",
            fr->cfg.ram_mb,
            fr->ev_cap, (double)((uint64_t)fr->ev_cap * sizeof(DpFlightEvent)) / (1024.0 * 1024.0),
            fr->snap_cap, (double)((uint64_t)fr->snap_cap * fr->state_bytes) / (1024.0 * 1024.0),
            fr->cfg.ram_snap_every,
            fr->dsy_cap,
            fr->cfg.disk_auto ? fr->cfg.disk_snap_every : 0u,
            fr->cfg.diverge_pct);
    return fr;
}

void dp_flight_destroy(DpFlightRec *fr) {
    if (!fr) return;
    free(fr->events);
    free(fr->snaps);
    free(fr->snap_pool);
    for (unsigned i = 0; i < FR_DSY_RING; i++) free(fr->dsy[i].buf);
    free(fr->dsy_hdr);
    if (fr->dsy_w.prev) { dp_dsy_close(&fr->dsy_w); }
    for (unsigned i = 0; i < FR_SCREEN_RING; i++) free(fr->screens[i].px);
    free(fr->ref_buf);
    free(fr);
}

void dp_flight_step(DpFlightRec *fr, uint32_t pc, const uint8_t *bytes, unsigned len) {
    if (!fr) return;
    if (fr->cur_seq == 0) fr->cur_pc_start = pc;
    uint32_t aux = 0;
    if (bytes) {
        aux = (uint32_t)bytes[0]
            | ((uint32_t)bytes[1] << 8)
            | ((uint32_t)bytes[2] << 16)
            | ((uint32_t)bytes[3] << 24);
    }
    DpFlightEvent ev = {
        .frame = fr->cur_frame,
        .seq   = fr->cur_seq++,
        .addr  = pc,
        .aux   = aux,
        .meta  = (uint16_t)(len & 0xFFFFu),
        .kind  = DP_FE_STEP,
        .val   = bytes ? bytes[0] : 0
    };
    push_ev(fr, ev);
    fr->total_steps++;
}

void dp_flight_io(DpFlightRec *fr, uint32_t addr, uint8_t val, int write, unsigned reg_slot) {
    if (!fr) return;
    if (write) fr->cur_io_writes++;
    else fr->cur_io_reads++;
    DpFlightEvent ev = {
        .frame = fr->cur_frame,
        .seq   = fr->cur_seq,
        .addr  = addr,
        .aux   = 0,
        .meta  = (uint16_t)((write ? 1u : 0u) | ((reg_slot & 0x7FFFu) << 1)),
        .kind  = DP_FE_IO,
        .val   = val
    };
    push_ev(fr, ev);
}

void dp_flight_dma(DpFlightRec *fr, uint32_t src, uint32_t len, unsigned channel_meta) {
    if (!fr) return;
    fr->cur_dma_ops++;
    fr->cur_dma_bytes += len;
    DpFlightEvent ev = {
        .frame = fr->cur_frame,
        .seq   = fr->cur_seq,
        .addr  = src,
        .aux   = len,
        .meta  = (uint16_t)(channel_meta & 0xFFFFu),
        .kind  = DP_FE_DMA,
        .val   = (uint8_t)((channel_meta >> 16) & 0xFFu)
    };
    push_ev(fr, ev);
}

void dp_flight_request_dump(DpFlightRec *fr, const char *reason) {
    if (!fr) return;
    fr->manual_dump = 1;
    snprintf(fr->manual_reason, sizeof fr->manual_reason, "%s", reason && *reason ? reason : "manual");
}

double dp_flight_compare_screens(const uint32_t *a, int aw, int ah,
                                 const uint32_t *b, int bw, int bh,
                                 uint8_t tol, uint32_t *diff_px_out,
                                 uint32_t *tot_px_out, double *mae_out) {
    if (!a || !b || aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0) {
        if (diff_px_out) *diff_px_out = 0;
        if (tot_px_out) *tot_px_out = 0;
        if (mae_out) *mae_out = 0.0;
        return 0.0;
    }
    const int cw = aw < bw ? aw : bw;
    const int ch = ah < bh ? ah : bh;
    const uint32_t tot = (uint32_t)cw * (uint32_t)ch;
    uint32_t diff = 0;
    uint64_t abs_sum = 0;
    // Sizes that differ by a border (an oracle that pads the visible area, e.g. 352x240 around a 352x224 picture) are
    // compared on their centred common region; only genuinely different geometries (2x hi-res) are resampled.
    const int crop_ok = aw * 5 <= bw * 6 && bw * 5 <= aw * 6 && ah * 5 <= bh * 6 && bh * 5 <= ah * 6;
    if (crop_ok && !(aw == bw && ah == bh)) {
        const int ax0 = (aw - cw) / 2, ay0 = (ah - ch) / 2, bx0 = (bw - cw) / 2, by0 = (bh - ch) / 2;
        for (int y = 0; y < ch; y++) {
            const uint32_t *ra = a + (size_t)(ay0 + y) * aw + ax0;
            const uint32_t *rb = b + (size_t)(by0 + y) * bw + bx0;
            for (int x = 0; x < cw; x++) {
                uint32_t pa = ra[x], pb = rb[x];
                if (pa == pb) continue;
                int dr = (int)((pa >> 16) & 0xFFu) - (int)((pb >> 16) & 0xFFu); if (dr < 0) dr = -dr;
                int dg = (int)((pa >>  8) & 0xFFu) - (int)((pb >>  8) & 0xFFu); if (dg < 0) dg = -dg;
                int db = (int)( pa        & 0xFFu) - (int)( pb        & 0xFFu); if (db < 0) db = -db;
                abs_sum += (uint64_t)(dr + dg + db);
                int mx = dr > dg ? dr : dg;
                if (db > mx) mx = db;
                if (mx > (int)tol) diff++;
            }
        }
    } else if (aw == bw && ah == bh) {
        for (uint32_t i = 0; i < tot; i++) {
            uint32_t pa = a[i], pb = b[i];
            if (pa == pb) continue;
            int dr = (int)((pa >> 16) & 0xFFu) - (int)((pb >> 16) & 0xFFu); if (dr < 0) dr = -dr;
            int dg = (int)((pa >>  8) & 0xFFu) - (int)((pb >>  8) & 0xFFu); if (dg < 0) dg = -dg;
            int db = (int)( pa        & 0xFFu) - (int)( pb        & 0xFFu); if (db < 0) db = -db;
            abs_sum += (uint64_t)(dr + dg + db);
            int mx = dr > dg ? dr : dg;
            if (db > mx) mx = db;
            if (mx > (int)tol) diff++;
        }
    } else {
        for (int y = 0; y < ch; y++) {
            int ya = (int)((int64_t)y * ah / ch);
            int yb = (int)((int64_t)y * bh / ch);
            const uint32_t *ra = a + (size_t)ya * aw;
            const uint32_t *rb = b + (size_t)yb * bw;
            for (int x = 0; x < cw; x++) {
                uint32_t pa = ra[(int)((int64_t)x * aw / cw)];
                uint32_t pb = rb[(int)((int64_t)x * bw / cw)];
                if (pa == pb) continue;
                int dr = (int)((pa >> 16) & 0xFFu) - (int)((pb >> 16) & 0xFFu); if (dr < 0) dr = -dr;
                int dg = (int)((pa >>  8) & 0xFFu) - (int)((pb >>  8) & 0xFFu); if (dg < 0) dg = -dg;
                int db = (int)( pa        & 0xFFu) - (int)( pb        & 0xFFu); if (db < 0) db = -db;
                abs_sum += (uint64_t)(dr + dg + db);
                int mx = dr > dg ? dr : dg;
                if (db > mx) mx = db;
                if (mx > (int)tol) diff++;
            }
        }
    }
    if (diff_px_out) *diff_px_out = diff;
    if (tot_px_out) *tot_px_out = tot;
    if (mae_out) *mae_out = tot ? (double)abs_sum / (3.0 * (double)tot) : 0.0;
    return tot ? 100.0 * (double)diff / (double)tot : 0.0;
}

static void write_ppm(const char *path, const uint32_t *px, int w, int h) {
    if (!px || w <= 0 || h <= 0) return;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    uint8_t *row = malloc((size_t)w * 3u);
    if (row) {
        for (int y = 0; y < h; y++) {
            const uint32_t *src = px + (size_t)y * w;
            for (int x = 0; x < w; x++) {
                row[x * 3 + 0] = (uint8_t)(src[x] >> 16);
                row[x * 3 + 1] = (uint8_t)(src[x] >>  8);
                row[x * 3 + 2] = (uint8_t)(src[x]);
            }
            fwrite(row, 1, (size_t)w * 3u, f);
        }
        free(row);
    }
    fclose(f);
}

static void write_side_by_side_diff_ppm(const char *path,
                                        const uint32_t *a, int aw, int ah,
                                        const uint32_t *b, int bw, int bh,
                                        uint8_t tol) {
    if (!a || !b || aw <= 0 || ah <= 0 || bw <= 0 || bh <= 0) return;
    const int cw = aw < bw ? aw : bw;
    const int ch = ah < bh ? ah : bh;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", cw * 3, ch);
    uint8_t *row = malloc((size_t)cw * 9u);
    if (row) {
        for (int y = 0; y < ch; y++) {
            int ya = (int)((int64_t)y * ah / ch);
            int yb = (int)((int64_t)y * bh / ch);
            const uint32_t *ra = a + (size_t)ya * aw;
            const uint32_t *rb = b + (size_t)yb * bw;
            for (int x = 0; x < cw; x++) {
                uint32_t pa = ra[(int)((int64_t)x * aw / cw)];
                uint32_t pb = rb[(int)((int64_t)x * bw / cw)];
                uint8_t ar = (uint8_t)(pa >> 16), ag = (uint8_t)(pa >> 8), ab = (uint8_t)pa;
                uint8_t br = (uint8_t)(pb >> 16), bg = (uint8_t)(pb >> 8), bb = (uint8_t)pb;
                int dr = (int)ar - (int)br; if (dr < 0) dr = -dr;
                int dg = (int)ag - (int)bg; if (dg < 0) dg = -dg;
                int db = (int)ab - (int)bb; if (db < 0) db = -db;
                int mx = dr > dg ? dr : dg; if (db > mx) mx = db;
                // Panel 0: candidate (ours)
                row[x * 3 + 0] = ar; row[x * 3 + 1] = ag; row[x * 3 + 2] = ab;
                // Panel 1: reference
                row[(cw + x) * 3 + 0] = br; row[(cw + x) * 3 + 1] = bg; row[(cw + x) * 3 + 2] = bb;
                // Panel 2: visual diff (dim gray when matching, bright magenta/red when differing)
                if (mx > (int)tol) {
                    row[(2 * cw + x) * 3 + 0] = 255;
                    row[(2 * cw + x) * 3 + 1] = (uint8_t)(mx > 64 ? 0 : 80);
                    row[(2 * cw + x) * 3 + 2] = 220;
                } else {
                    row[(2 * cw + x) * 3 + 0] = (uint8_t)(ar / 3);
                    row[(2 * cw + x) * 3 + 1] = (uint8_t)(ag / 3);
                    row[(2 * cw + x) * 3 + 2] = (uint8_t)(ab / 3);
                }
            }
            fwrite(row, 1, (size_t)cw * 9u, f);
        }
        free(row);
    }
    fclose(f);
}

static int write_state_atomic(const char *path, const uint8_t *data, uint32_t len) {
    char tmp[720];
    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return 0;
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(data, 1, len, f) == len;
    if (fclose(f) != 0 || !ok || rename(tmp, path) != 0) {
        unlink(tmp);
        return 0;
    }
    return 1;
}

// The in-RAM hardware history is incremental (DSY4): a full record every FR_DSY_SNAP frames, page deltas between them,
// so the per-frame cost is a diff, not a full dump.  A dump starts at the oldest full record the ring still holds.
static void capture_dsy_ram(DpFlightRec *fr, DpMachine *m, uint64_t frame) {
    if (!fr->dsy_cap || !dp_dsy_capture || !m || frame > UINT32_MAX) return;
    char *mbuf = NULL;
    size_t mlen = 0;
    FILE *mf = open_memstream(&mbuf, &mlen);
    if (!mf) return;
    DpDsyWriter *w = &fr->dsy_w;
    w->f = mf; w->aligned = 1; w->interval = FR_DSY_SNAP;
    const int snap = w->since % w->interval == 0;
    int ok = dp_dsy_capture(w, m, (uint32_t)frame);
    fclose(mf); w->f = NULL;
    if (ok && !fr->dsy_hdr && w->hdr_done && mbuf && mlen >= 13 + (size_t)w->metalen) {   // the first record carries the header: peel it off the slot
        const size_t hl = 13 + (size_t)w->metalen;
        fr->dsy_hdr = malloc(hl);
        if (fr->dsy_hdr) { memcpy(fr->dsy_hdr, mbuf, hl); fr->dsy_hlen = hl; memmove(mbuf, mbuf + hl, mlen - hl); mlen -= hl; }
    }
    if (!ok || !mbuf || !mlen) { free(mbuf); w->since = 0; return; }   // a failed record: restart from a full one
    DsySlot *sl = &fr->dsy[fr->dsy_head % fr->dsy_cap];
    free(sl->buf);
    sl->frame = frame;
    sl->buf = (uint8_t *)mbuf;
    sl->len = mlen;
    sl->snap = snap;
    fr->dsy_head++;
    if (fr->dsy_count < fr->dsy_cap) fr->dsy_count++;
}

static const ScreenSlot *find_screen(const DpFlightRec *fr, uint64_t frame) {
    uint32_t n = fr->scr_count;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t idx = (fr->scr_head - 1u - i) % FR_SCREEN_RING;
        if (fr->screens[idx].frame == frame && fr->screens[idx].px)
            return &fr->screens[idx];
    }
    return NULL;
}

static const char *reg_name_of(const DpMachine *m, unsigned reg_slot) {
    if (!m || !m->plat || !m->plat->io_regs || !reg_slot) return "-";
    if (reg_slot - 1u >= (unsigned)m->plat->io_reg_count) return "-";
    return m->plat->io_regs[reg_slot - 1u].name;
}

static void dump_bundle(DpFlightRec *fr, DpMachine *m, uint64_t frame,
                        const char *reason, int ref_idx, const char *ref_name,
                        uint32_t ref_vframe, double diff_pct,
                        uint32_t diff_px, uint32_t tot_px, double mae,
                        const ScreenSlot *cand_scr,
                        const uint32_t *ref_px, int rw, int rh) {
    ensure_dir(fr);
    char bdir[600], sub[680], fn[740];
    snprintf(bdir, sizeof bdir, "%s/diverge-f%llu", fr->dir_buf, (unsigned long long)frame);
    if (!mkdir_p(bdir)) return;
    snprintf(fr->last_dump_dir, sizeof fr->last_dump_dir, "%s", bdir);

    // 1. Save all in-RAM snapshots directly loadable with --from-state
    snprintf(sub, sizeof sub, "%s/snapshots", bdir);
    mkdir_p(sub);
    char earliest_snap[740] = "";
    uint64_t earliest_snap_frame = 0;
    uint32_t sn = fr->snap_count;
    if (sn && fr->snaps && fr->state_bytes) {
        uint32_t start = fr->snap_head >= sn ? fr->snap_head - sn : 0;
        for (uint32_t i = 0; i < sn; i++) {
            const RamSnap *s = &fr->snaps[(start + i) % fr->snap_cap];
            snprintf(fn, sizeof fn, "%s/f%llu.state", sub, (unsigned long long)s->frame);
            if (write_state_atomic(fn, s->data, fr->state_bytes) && !earliest_snap[0]) {
                snprintf(earliest_snap, sizeof earliest_snap, "%s", fn);
                earliest_snap_frame = s->frame;
            }
        }
    }

    // 1b. The machine's always-on hardware history (instructions with registers, register accesses, DMA)
    if (m && m->history_dump) {
        snprintf(fn, sizeof fn, "%s/hardware-history.tsv", bdir);
        m->history_dump(m, fn);
    }

    // 2. Save DSY4 hardware-domain history stream (header, then the ring's records)
    if (fr->dsy_count) {
        snprintf(fn, sizeof fn, "%s/state.dsy", bdir);
        FILE *df = fopen(fn, "wb");
        if (df) {
            if (fr->dsy_hdr) fwrite(fr->dsy_hdr, 1, fr->dsy_hlen, df);   // a DSY4 capture: no footer, the reader rebuilds the snapshot index by a scan
            uint32_t start = fr->dsy_head >= fr->dsy_count ? fr->dsy_head - fr->dsy_count : 0, i = 0;
            while (i < fr->dsy_count && !fr->dsy[(start + i) % fr->dsy_cap].snap) i++;   // diffs before the first full record have no base
            for (; i < fr->dsy_count; i++) {
                const DsySlot *sl = &fr->dsy[(start + i) % fr->dsy_cap];
                if (sl->buf && sl->len) fwrite(sl->buf, 1, sl->len, df);
            }
            fclose(df);
        }
    }

    // 3. Save screens (candidate, reference, and 3-panel visual diff)
    snprintf(sub, sizeof sub, "%s/screens", bdir);
    mkdir_p(sub);
    if (cand_scr && cand_scr->px) {
        snprintf(fn, sizeof fn, "%s/ours-f%llu.ppm", sub, (unsigned long long)cand_scr->frame);
        write_ppm(fn, cand_scr->px, cand_scr->w, cand_scr->h);
    }
    if (ref_px && rw > 0 && rh > 0) {
        snprintf(fn, sizeof fn, "%s/ref-f%u.ppm", sub, ref_vframe);
        write_ppm(fn, ref_px, rw, rh);
        if (cand_scr && cand_scr->px) {
            snprintf(fn, sizeof fn, "%s/diff-f%u.ppm", sub, ref_vframe);
            write_side_by_side_diff_ppm(fn, cand_scr->px, cand_scr->w, cand_scr->h,
                                        ref_px, rw, rh, fr->cfg.diverge_tol);
        }
    }

    // 4. Save complete opcode + hardware event ring (binary + readable tail + full HW log)
    uint64_t ev_total = fr->ev_head;
    uint64_t ev_count = ev_total < fr->ev_cap ? ev_total : fr->ev_cap;
    uint64_t ev_start = ev_total - ev_count;
    uint32_t ev_first_frame = 0, ev_last_frame = 0;
    if (ev_count) {
        ev_first_frame = fr->events[ev_start & fr->ev_mask].frame;
        ev_last_frame  = fr->events[(ev_total - 1u) & fr->ev_mask].frame;
    }

    snprintf(fn, sizeof fn, "%s/events.bin", bdir);
    FILE *bf = fopen(fn, "wb");
    if (bf) {
        const uint32_t hdr[4] = { 0x52465044u /* 'DPFR' */, 1u, (uint32_t)sizeof(DpFlightEvent), (uint32_t)ev_count };
        fwrite(hdr, 4, 4, bf);
        // Write contiguous chunks from circular ring
        uint32_t idx = (uint32_t)(ev_start & fr->ev_mask);
        uint32_t first_chunk = fr->ev_cap - idx;
        if (first_chunk > (uint32_t)ev_count) first_chunk = (uint32_t)ev_count;
        fwrite(fr->events + idx, sizeof(DpFlightEvent), first_chunk, bf);
        if (ev_count > first_chunk)
            fwrite(fr->events, sizeof(DpFlightEvent), (size_t)(ev_count - first_chunk), bf);
        fclose(bf);
    }

    // Readable opcode/event tail (last 200,000 events)
    snprintf(fn, sizeof fn, "%s/events.tsv", bdir);
    FILE *ef = fopen(fn, "w");
    if (ef) {
        fprintf(ef, "frame\tseq\tkind\taddr\tval\taux\tmeta\treg\n");
        uint64_t tail_n = ev_count > 200000u ? 200000u : ev_count;
        uint64_t tstart = ev_total - tail_n;
        for (uint64_t i = tstart; i < ev_total; i++) {
            const DpFlightEvent *e = &fr->events[i & fr->ev_mask];
            const char *ks = e->kind == DP_FE_STEP ? "STEP" :
                             e->kind == DP_FE_IO ? (e->meta & 1u ? "IOW" : "IOR") :
                             e->kind == DP_FE_DMA ? "DMA" :
                             e->kind == DP_FE_FRAME ? "FRAME" : "DIVERGE";
            const char *rn = e->kind == DP_FE_IO ? reg_name_of(m, e->meta >> 1) : "-";
            fprintf(ef, "%u\t%u\t%s\t%06x\t%02x\t%08x\t%04x\t%s\n",
                    e->frame, e->seq, ks, e->addr, e->val, e->aux, e->meta, rn);
        }
        fclose(ef);
    }

    // Complete hardware log (ALL IO, DMA, FRAME, DIVERGE events from the entire ring)
    snprintf(fn, sizeof fn, "%s/hw_log.tsv", bdir);
    FILE *hf = fopen(fn, "w");
    if (hf) {
        fprintf(hf, "frame\tseq\tkind\taddr\tval\taux\tmeta\treg\n");
        for (uint64_t i = ev_start; i < ev_total; i++) {
            const DpFlightEvent *e = &fr->events[i & fr->ev_mask];
            if (e->kind == DP_FE_STEP) continue;
            const char *ks = e->kind == DP_FE_IO ? (e->meta & 1u ? "IOW" : "IOR") :
                             e->kind == DP_FE_DMA ? "DMA" :
                             e->kind == DP_FE_FRAME ? "FRAME" : "DIVERGE";
            const char *rn = e->kind == DP_FE_IO ? reg_name_of(m, e->meta >> 1) : "-";
            fprintf(hf, "%u\t%u\t%s\t%06x\t%02x\t%08x\t%04x\t%s\n",
                    e->frame, e->seq, ks, e->addr, e->val, e->aux, e->meta, rn);
        }
        fclose(hf);
    }

    // 5. Per-frame hardware + screen timeline
    snprintf(fn, sizeof fn, "%s/timeline.tsv", bdir);
    FILE *tf = fopen(fn, "w");
    if (tf) {
        fprintf(tf, "frame\tpc_start\tpc_end\tsteps\tio_reads\tio_writes\tdma_ops\tdma_bytes\trom_cov\tinput\tstate_hash\tref_vframe\tdiff_pct\tmae\n");
        uint32_t stn = fr->stat_count;
        uint32_t st0 = fr->stat_head >= stn ? fr->stat_head - stn : 0;
        for (uint32_t i = 0; i < stn; i++) {
            const FrameStat *s = &fr->stats[(st0 + i) % FR_STAT_RING];
            fprintf(tf, "%llu\t%06x\t%06x\t%u\t%u\t%u\t%u\t%llu\t%llu\t%08x\t%016llx\t%u\t%.3f\t%.2f\n",
                    (unsigned long long)s->frame, s->pc_start, s->pc_end,
                    s->steps, s->io_reads, s->io_writes, s->dma_ops,
                    (unsigned long long)s->dma_bytes, (unsigned long long)s->rom_cov,
                    s->input_mask, (unsigned long long)s->state_hash,
                    s->ref_vframe, s->diff_pct, s->mae);
        }
        fclose(tf);
    }

    // 6. Summary JSON & human-readable TXT with ready-to-run --from-state replay command
    const char *plat = fr->cfg.platform ? fr->cfg.platform : (m && m->name ? m->name : "core");
    const char *rom  = fr->cfg.rom_path ? fr->cfg.rom_path : "<ROM>";
    const char *mov  = fr->cfg.movie_path ? fr->cfg.movie_path : "<MOVIE>";
    const char *jump_state = earliest_snap[0] ? earliest_snap : fr->last_jump_path;

    snprintf(fn, sizeof fn, "%s/summary.txt", bdir);
    FILE *sf = fopen(fn, "w");
    if (sf) {
        fprintf(sf, "deepeel flight recorder dump\n");
        fprintf(sf, "reason: %s\n", reason);
        fprintf(sf, "platform: %s\n", plat);
        fprintf(sf, "rom: %s\n", rom);
        fprintf(sf, "movie: %s\n", mov);
        fprintf(sf, "frame: %llu (ref[%d] %s frame %u)\n",
                (unsigned long long)frame, ref_idx, ref_name ? ref_name : "-", ref_vframe);
        fprintf(sf, "screen_diff: %.3f%% (%u / %u px, tol=%u, mae=%.2f)\n",
                diff_pct, diff_px, tot_px, fr->cfg.diverge_tol, mae);
        fprintf(sf, "events_saved: %llu (frames %u..%u, cap %u)\n",
                (unsigned long long)ev_count, ev_first_frame, ev_last_frame, fr->ev_cap);
        fprintf(sf, "ram_snapshots_saved: %u (earliest f%llu)\n",
                sn, (unsigned long long)earliest_snap_frame);
        fprintf(sf, "dsy_frames_saved: %u\n", fr->dsy_count);
        fprintf(sf, "last_disk_jump: %s (f%llu)\n",
                fr->last_jump_path[0] ? fr->last_jump_path : "-", (unsigned long long)fr->last_jump_frame);
        if (jump_state && jump_state[0]) {
            fprintf(sf, "\nDirect replay from pre-divergence state:\n");
            fprintf(sf, "  deepeel %s explore \"%s\" --tas \"%s\" --from-state \"%s\" --replay-only --jobs 1 --no-event-probes --no-closure\n",
                    plat, rom, mov, jump_state);
        }
        fclose(sf);
    }

    snprintf(fn, sizeof fn, "%s/summary.json", bdir);
    FILE *jf = fopen(fn, "w");
    if (jf) {
        fprintf(jf,
                "{\n"
                "  \"reason\": \"%s\",\n"
                "  \"platform\": \"%s\",\n"
                "  \"frame\": %llu,\n"
                "  \"ref_index\": %d,\n"
                "  \"ref_name\": \"%s\",\n"
                "  \"ref_vframe\": %u,\n"
                "  \"screen_diff_pct\": %.4f,\n"
                "  \"diff_pixels\": %u,\n"
                "  \"total_pixels\": %u,\n"
                "  \"tolerance\": %u,\n"
                "  \"mae\": %.4f,\n"
                "  \"events_saved\": %llu,\n"
                "  \"events_first_frame\": %u,\n"
                "  \"events_last_frame\": %u,\n"
                "  \"ram_snapshots_saved\": %u,\n"
                "  \"earliest_ram_snapshot_frame\": %llu,\n"
                "  \"dsy_frames_saved\": %u,\n"
                "  \"last_disk_jump_frame\": %llu,\n"
                "  \"bundle_dir\": \"%s\"\n"
                "}\n",
                reason, plat, (unsigned long long)frame,
                ref_idx, ref_name ? ref_name : "", ref_vframe,
                diff_pct, diff_px, tot_px, fr->cfg.diverge_tol, mae,
                (unsigned long long)ev_count, ev_first_frame, ev_last_frame,
                sn, (unsigned long long)earliest_snap_frame,
                fr->dsy_count, (unsigned long long)fr->last_jump_frame, bdir);
        fclose(jf);
    }

    fprintf(stderr,
            "deepeel: FLIGHT-DUMP [%s] frame=%llu ref=%s@%u diff=%.2f%% (%u/%u px, MAE %.2f) -> %s "
            "(%llu events f%u..%u, %u states, %u DSY4)\n",
            reason, (unsigned long long)frame, ref_name ? ref_name : "-", ref_vframe,
            diff_pct, diff_px, tot_px, mae, bdir,
            (unsigned long long)ev_count, ev_first_frame, ev_last_frame, sn, fr->dsy_count);
}

int dp_flight_on_frame(DpFlightRec *fr, DpMachine *m, uint64_t frame, uint32_t input_mask,
                       const uint32_t *px, int w, int h, uint64_t rom_cov_bytes) {
    if (!fr || !m) return 0;

    const uint32_t pc_end = m->pc ? m->pc(m) : 0;
    const int snap_due = fr->snap_cap && m->save && (frame % fr->cfg.ram_snap_every == 0);
    const int jump_due = fr->cfg.disk_auto && fr->cfg.disk_snap_every && frame > 0 && (frame % fr->cfg.disk_snap_every == 0);
    const uint64_t shash = (snap_due || jump_due) && m->state_hash ? m->state_hash(m) : 0;   // only the periodic full saves record it

    // 1. Store candidate screen in ring for exact frame-aligned ref comparison
    if (px && w > 0 && h > 0) {
        ScreenSlot *ss = &fr->screens[fr->scr_head % FR_SCREEN_RING];
        size_t bytes = (size_t)w * (size_t)h * sizeof(uint32_t);
        if (!ss->px || ss->w != w || ss->h != h) {
            uint32_t *np = realloc(ss->px, bytes);
            if (np) { ss->px = np; ss->w = w; ss->h = h; }
        }
        if (ss->px) {
            memcpy(ss->px, px, bytes);
            ss->frame = frame;
            fr->scr_head++;
            if (fr->scr_count < FR_SCREEN_RING) fr->scr_count++;
        }
    }

    // 2. Capture in-RAM full machine snapshot every ram_snap_every frames
    if (fr->snap_cap && m->save && (frame % fr->cfg.ram_snap_every == 0)) {
        RamSnap *rs = &fr->snaps[fr->snap_head % fr->snap_cap];
        m->save(m, rs->data);
        rs->frame = frame;
        rs->pc = pc_end;
        rs->input_mask = input_mask;
        rs->state_hash = shash;
        rs->steps_total = fr->total_steps;
        fr->snap_head++;
        if (fr->snap_count < fr->snap_cap) fr->snap_count++;
    }

    // 3. Capture in-RAM DSY4 full hardware state (WRAM/VRAM/ARAM/OAM/CGRAM/regs/DMA/etc.)
    if (frame > 0) capture_dsy_ram(fr, m, frame);

    // 4. Periodic disk jump checkpoint (directly loadable with --from-state)
    if (fr->cfg.disk_auto && fr->cfg.disk_snap_every && frame > 0 &&
        (frame % fr->cfg.disk_snap_every == 0) && fr->state_bytes && m->save) {
        ensure_dir(fr);
        char jdir[600], jpath[640], idxpath[640];
        snprintf(jdir, sizeof jdir, "%s/jump", fr->dir_buf);
        if (mkdir_p(jdir)) {
            uint8_t *tmp = malloc(fr->state_bytes);
            if (tmp) {
                m->save(m, tmp);
                snprintf(jpath, sizeof jpath, "%s/f%llu.state", jdir, (unsigned long long)frame);
                if (write_state_atomic(jpath, tmp, fr->state_bytes)) {
                    fr->disk_snaps++;
                    fr->last_jump_frame = frame;
                    snprintf(fr->last_jump_path, sizeof fr->last_jump_path, "%s", jpath);
                    snprintf(idxpath, sizeof idxpath, "%s/index.tsv", jdir);
                    FILE *ix = fopen(idxpath, fr->jump_header_written ? "a" : "w");
                    if (ix) {
                        if (!fr->jump_header_written) {
                            fprintf(ix, "frame\tpc\tsteps\tdma_ops\tio_ops\tstate_hash\tfile\n");
                            fr->jump_header_written = 1;
                        }
                        fprintf(ix, "%llu\t%06x\t%llu\t%u\t%u\t%016llx\tf%llu.state\n",
                                (unsigned long long)frame, pc_end,
                                (unsigned long long)fr->total_steps,
                                fr->cur_dma_ops, fr->cur_io_reads + fr->cur_io_writes,
                                (unsigned long long)shash, (unsigned long long)frame);
                        fclose(ix);
                    }
                }
                free(tmp);
            }
        }
    }

    // 5. Analyze live reference screen feeds against the exact matching candidate frame
    double best_diff = -1.0;
    double best_mae = 0.0;
    uint32_t best_diff_px = 0, best_tot_px = 0, best_rvf = 0;
    int stop_now = 0;

    { static int dl3 = -1, shown; if (dl3 < 0) dl3 = getenv("DEEPEEL_DIVERGE_LOG") != NULL;
      if (dl3 && shown++ < 3) fprintf(stderr, "screendiff: step 5 reached (active=%d read=%d buf=%d)\n", dp_fb_ref_active != NULL, dp_fb_ref_read != NULL, fr->ref_buf != NULL); }
    if (dp_fb_ref_active && dp_fb_ref_read && fr->ref_buf) {
        for (int k = 0; k < FR_NREF; k++) {
            if (!dp_fb_ref_active(k)) continue;
            int rw = 0, rh = 0, rdone = 0;
            uint32_t rvf = 0, rtot = 0;
            if (!dp_fb_ref_read(k, fr->ref_buf, &rw, &rh, &rvf, &rtot, &rdone)) continue;
            if (rvf == 0 || rvf == fr->ref_last_vframe[k]) continue;
            const ScreenSlot *cs = find_screen(fr, rvf);
            if (!cs) {   // wait until matching frame is in ring
                static int dl2 = -1, shown; if (dl2 < 0) dl2 = getenv("DEEPEEL_DIVERGE_LOG") != NULL;
                if (dl2 && shown++ < 20) fprintf(stderr, "screendiff: no candidate frame for ref vframe %u (ours %llu)\n", rvf, (unsigned long long)frame);
                continue;
            }
            fr->ref_last_vframe[k] = rvf;

            uint32_t dpx = 0, tpx = 0;
            double mae = 0.0;
            double pct = dp_flight_compare_screens(cs->px, cs->w, cs->h,
                                                   fr->ref_buf, rw, rh,
                                                   fr->cfg.diverge_tol, &dpx, &tpx, &mae);
            // The two cores may pair their frames one apart and that offset can change during a movie (a load that
            // ends a frame earlier): when the aligned screens differ, score the neighbouring candidate frames too (up to three frames either way: a fast scene such as a boss
            // shows a few frames of lead as a large picture difference) and keep the best match; the offset in force is reported separately, not as a picture divergence.
            if (fr->cfg.diverge_pct > 0.0 && pct > 0.05) {   // any visible difference: a game running at half rate shows the one-frame phase as a few percent
                for (int d = -3; d <= 3; d++) {
                    if (d == 0) continue;
                    const ScreenSlot *ns = find_screen(fr, (uint32_t)((int64_t)rvf + d));
                    if (!ns) continue;
                    uint32_t d2 = 0, t2 = 0; double m2 = 0.0;
                    double p2 = dp_flight_compare_screens(ns->px, ns->w, ns->h, fr->ref_buf, rw, rh,
                                                          fr->cfg.diverge_tol, &d2, &t2, &m2);
                    if (p2 < pct) { pct = p2; dpx = d2; tpx = t2; mae = m2; cs = ns; fr->ref_off[k] = d; }
                }
                if (fr->ref_off[k] != fr->ref_off_shown[k] && pct < fr->cfg.diverge_pct && (fr->ref_off[k] == 0 || fr->ref_off_shown[k] == 0 || abs(fr->ref_off[k] - fr->ref_off_shown[k]) > 1)) {
                    fr->ref_off_shown[k] = fr->ref_off[k];
                    fprintf(stderr, "deepeel: frame pairing with the reference shifted by %d at reference frame %u (the screens match one frame %s)\n",
                            fr->ref_off[k], rvf, fr->ref_off[k] < 0 ? "earlier" : "later");
                }
            } else {
                fr->ref_off[k] = 0;
            }
            fr->last_diff_pct = pct;
            if (pct > fr->max_diff_pct) fr->max_diff_pct = pct;
            if (pct > best_diff) {
                best_diff = pct; best_mae = mae;
                best_diff_px = dpx; best_tot_px = tpx; best_rvf = rvf;
            }

            // DEEPEEL_DUMP_AT="f1,f2,...": dump the bundle (ours / reference / diff pictures) at these reference frames
            // whatever their difference, to look at a small visual defect that stays under --diverge-pct.
            static const char *dump_at = (const char *)1;
            if (dump_at == (const char *)1) dump_at = getenv("DEEPEEL_DUMP_AT");
            int forced = 0;
            if (dump_at && *dump_at) for (const char *q = dump_at; *q; ) { char *e; unsigned long v = strtoul(q, &e, 10); if (e == q) break; if (v == rvf) forced = 1; q = *e ? e + 1 : e; }
            const int is_div = forced || (fr->cfg.diverge_pct > 0.0 && pct >= fr->cfg.diverge_pct);
            if (dp_fb_set_diff) dp_fb_set_diff(k, rvf, pct, is_div);
            { static int dl = -1; if (dl < 0) dl = getenv("DEEPEEL_DIVERGE_LOG") != NULL;
              if (dl) fprintf(stderr, "screendiff ref=%u ours=%llu pct=%.3f off=%d\n", rvf, (unsigned long long)frame, pct, fr->ref_off[k]); }

            if (is_div) {
                fr->ref_consec_div[k]++;
                fr->ref_consec_ok[k] = 0;
                if (!fr->ref_latched[k] && (forced || fr->ref_consec_div[k] >= fr->cfg.diverge_frames)) {
                    fr->ref_latched[k] = 1;
                    fr->diverges++;
                    fr->last_diverge_frame = rvf;
                    DpFlightEvent dev = {
                        .frame = (uint32_t)frame,
                        .seq   = rvf,
                        .addr  = dpx,
                        .aux   = tpx,
                        .meta  = (uint16_t)(pct * 100.0 > 65535.0 ? 65535u : (unsigned)(pct * 100.0)),
                        .kind  = DP_FE_DIVERGE,
                        .val   = (uint8_t)k
                    };
                    push_ev(fr, dev);
                    const char *rname = dp_fb_ref_name ? dp_fb_ref_name(k) : "ref";
                    dump_bundle(fr, m, rvf, "screen-divergence", k, rname, rvf,
                                pct, dpx, tpx, mae, cs, fr->ref_buf, rw, rh);
                    if (fr->cfg.stop_on_diverge) stop_now = 1;
                }
            } else {
                fr->ref_consec_div[k] = 0;
                // DEEPEEL_DIVERGE_RELATCH=1: every episode dumps (a long watch otherwise stays latched after a first big one).
                { static int rl = -1; if (rl < 0) rl = getenv("DEEPEEL_DIVERGE_RELATCH") != NULL; if (rl) fr->ref_latched[k] = 0; }
                if (fr->ref_latched[k] && pct < fr->cfg.diverge_pct * 0.4) {
                    if (++fr->ref_consec_ok[k] >= 30u) {
                        fr->ref_latched[k] = 0;
                        fr->ref_consec_ok[k] = 0;
                    }
                } else {
                    fr->ref_consec_ok[k] = 0;
                }
            }
        }
    }

    // 6. Record frame telemetry & FRAME event
    FrameStat *st = &fr->stats[fr->stat_head % FR_STAT_RING];
    *st = (FrameStat){
        .frame      = frame,
        .pc_start   = fr->cur_pc_start,
        .pc_end     = pc_end,
        .steps      = fr->cur_seq,
        .io_reads   = fr->cur_io_reads,
        .io_writes  = fr->cur_io_writes,
        .dma_ops    = fr->cur_dma_ops,
        .dma_bytes  = fr->cur_dma_bytes,
        .rom_cov    = rom_cov_bytes,
        .state_hash = shash,
        .input_mask = input_mask,
        .ref_vframe = best_rvf,
        .diff_px    = best_diff_px,
        .tot_px     = best_tot_px,
        .diff_pct   = best_diff >= 0.0 ? best_diff : 0.0,
        .mae        = best_mae
    };
    fr->stat_head++;
    if (fr->stat_count < FR_STAT_RING) fr->stat_count++;

    DpFlightEvent fev = {
        .frame = (uint32_t)frame,
        .seq   = fr->cur_seq,
        .addr  = pc_end,
        .aux   = input_mask,
        .meta  = best_diff >= 0.0
                 ? (uint16_t)(best_diff * 100.0 > 65534.0 ? 65534u : (unsigned)(best_diff * 100.0))
                 : 0xFFFFu,
        .kind  = DP_FE_FRAME,
        .val   = 0
    };
    push_ev(fr, fev);

    // 6b. A watched pad bit went down: dump the machine at this frame (what the game does around a key press, e.g. Start on a logo)
    if (fr->cfg.dump_on_input) {
        const uint32_t pressed = input_mask & ~fr->prev_input & fr->cfg.dump_on_input;
        fr->prev_input = input_mask;
        if (pressed && !fr->manual_dump) {
            fr->manual_dump = 1;
            snprintf(fr->manual_reason, sizeof fr->manual_reason, "input-press-%x", (unsigned)pressed);
        }
    }

    // 7. Manual dump trigger (watch 'D' hotkey, SIGUSR1, or API call)
    if (fr->manual_dump || dp_flight_global_take_dump()) {
        const char *why = fr->manual_dump ? fr->manual_reason : g_dump_why;
        fr->manual_dump = 0;
        const ScreenSlot *cs = find_screen(fr, frame);
        dump_bundle(fr, m, frame, why, -1, "-", (uint32_t)frame,
                    best_diff >= 0.0 ? best_diff : 0.0, best_diff_px, best_tot_px, best_mae,
                    cs, NULL, 0, 0);
    }

    // Reset per-frame accumulators for the upcoming frame
    fr->cur_frame = (uint32_t)(frame + 1u);
    fr->cur_seq = 0;
    fr->cur_pc_start = pc_end;
    fr->cur_io_reads = fr->cur_io_writes = 0;
    fr->cur_dma_ops = 0;
    fr->cur_dma_bytes = 0;

    return stop_now;
}

void dp_flight_stats(const DpFlightRec *fr, DpFlightStats *out) {
    if (!out) return;
    memset(out, 0, sizeof *out);
    if (!fr) return;
    out->total_events = fr->ev_head;
    out->ev_cap = fr->ev_cap;
    out->snap_cap = fr->snap_cap;
    out->snap_count = fr->snap_count;
    out->dsy_cap = fr->dsy_cap;
    out->disk_snaps = fr->disk_snaps;
    out->diverges = fr->diverges;
    out->last_diverge_frame = fr->last_diverge_frame;
    out->last_diff_pct = fr->last_diff_pct;
    out->max_diff_pct = fr->max_diff_pct;
    snprintf(out->last_dump_dir, sizeof out->last_dump_dir, "%s", fr->last_dump_dir);
}
