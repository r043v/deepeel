// core_threads.c: the kernel's service threads — progress monitor, adaptive-jobs controller, resource limits —
// and the end-of-run static inference pass.
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include "../core/zfile.h"
#include "../core/sysmem.h"
#include "stop.h"
#include "../report/report.h"
#include "core_internal.h"

// a short hole between two long code runs is suspect code
#define GAP_HOLE_MAX 16
#define GAP_BLOCK_MIN 256
// length (capped at GAP_BLOCK_MIN) of the run of code-flagged cells that starts next to `pos` and extends in direction `dir`
static size_t code_run_len(const uint8_t *flags, size_t n, size_t pos, int dir, uint8_t code) {
    size_t len = 0;
    if (dir < 0) { while (len < GAP_BLOCK_MIN && pos > len && (flags[pos - 1 - len] & code)) len++; }
    else { while (len < GAP_BLOCK_MIN && pos + len < n && (flags[pos + len] & code)) len++; }
    return len;
}


// progress line: steps, paths, queue, workers busy, ROM bytes seen so far
void *monitor_main(void *arg) {
    Shared *sh = arg;
    unsigned secs = sh->cfg->progress_secs, t = 0;
    time_t t0 = time(NULL); long last_snap = 0, last_live = -1000;
    // live feed = the 4 KiB blocks whose flags differ from the ones this run started with (cumulative, so a missed file loses nothing);
    // the supervisor reads kilobytes instead of the whole 28 MB map.  Blocks changed before this point arrive with the final coverage.bin.
    enum { LIVE_BS = 4096 };
    uint8_t *live_base = sh->cfg->live_flags ? malloc(sh->out->rom_size) : NULL;
    if (live_base) memcpy(live_base, sh->out->flags, sh->out->rom_size);
    while (!__atomic_load_n(&sh->stop_monitor, __ATOMIC_RELAXED)) {
        struct timespec ts = {0, 100000000};
        nanosleep(&ts, NULL);
        if (++t < secs * 10) continue;
        t = 0;
        size_t nat = 0, forced = 0;
        for (size_t i = 0; i < sh->out->rom_size; i++) {
            uint8_t f = sh->out->flags[i];
            if (f & DP_CORE_NATURAL) nat++;
            if (f & DP_CORE_FORCED) forced++;
        }
        pthread_mutex_lock(&sh->mu);
        size_t qn = sh->qn; int act = sh->active;
        pthread_mutex_unlock(&sh->mu);
        unsigned long long st = __atomic_load_n(&sh->steps, __ATOMIC_RELAXED);
        unsigned long long ses = __atomic_load_n(&sh->session_steps, __ATOMIC_RELAXED);
        long el = (long)(time(NULL) - t0);
        fprintf(stderr, "[%ldm%02lds] steps %llu session steps %llu (%.1f M/s) paths %llu queue %zu busy %d ROM bytes natural %zu forced %zu%s\n",
                el / 60, el % 60, st, ses, el ? (st + ses) / 1e6 / el : 0.0,
                (unsigned long long)__atomic_load_n(&sh->paths_done, __ATOMIC_RELAXED), qn, act, nat, forced,
                sh->cfg->max_total ? "" : " (no step limit)");
        if (sh->cfg->live_flags && el - last_live >= 10) {   // supervisor feed, every 10 s (the finished run's coverage.bin carries the rest): header "COV1"+size, then one flag byte per ROM index (read-while-written is harmless: flags only grow)
            char tmp[1100]; snprintf(tmp, sizeof tmp, "%s.tmp", sh->cfg->live_flags);
            last_live = el;
            FILE *lf = dp_zopen(tmp, "wb");
            if (lf && live_base) {
                size_t n = sh->out->rom_size, nb = (n + LIVE_BS - 1) / LIVE_BS, cnt = 0;
                for (size_t k = 0; k < nb; k++) { size_t o = k * LIVE_BS, l = n - o < LIVE_BS ? n - o : LIVE_BS; cnt += memcmp(live_base + o, sh->out->flags + o, l) != 0; }
                uint32_t hd[4] = { 0x3156444Cu /* "LDV1" */, (uint32_t)n, LIVE_BS, (uint32_t)cnt };
                int lok = fwrite(hd, 4, 4, lf) == 4;
                for (size_t k = 0; k < nb && lok; k++) {
                    size_t o = k * LIVE_BS, l = n - o < LIVE_BS ? n - o : LIVE_BS;
                    if (!memcmp(live_base + o, sh->out->flags + o, l)) continue;
                    uint32_t idx = (uint32_t)k; uint8_t blk[LIVE_BS] = { 0 }; memcpy(blk, sh->out->flags + o, l);
                    lok = fwrite(&idx, 4, 1, lf) == 1 && fwrite(blk, 1, LIVE_BS, lf) == LIVE_BS;
                }
                if (fclose(lf) || !lok || rename(tmp, sh->cfg->live_flags)) unlink(tmp);
            } else if (lf) fclose(lf);
        }
        if (sh->cfg->snap_cov && sh->cfg->snap_secs && sh->snap_m && el - last_snap >= (long)sh->cfg->snap_secs) {   // periodic coverage snapshot: a crash or a kill no longer loses the run
            char tmp[1024];
            snprintf(tmp, sizeof tmp, "%s.tmp", sh->cfg->snap_cov);
            dp_core_write_cov(tmp, "snapshot", sh->snap_m, sh->out);
            int ok = rename(tmp, sh->cfg->snap_cov) == 0;
            last_snap = el;
            fprintf(stderr, "[%ldm%02lds] snapshot %s: %s (natural %zu, forced %zu)\n", el / 60, el % 60, sh->cfg->snap_cov, ok ? "written" : "FAILED", nat, forced);
        }
    }
    return NULL;
}


// adaptive mode: every second, allowed = cores not used by other processes, lowered when
// MemAvailable is under 10% of the total or 1 GiB.  Worker 0 always runs.
int dp_core_read_cpu(unsigned long long *idle, unsigned long long *total) {
#ifdef _WIN32
    FILETIME i, k, u;   // kernel time includes the idle time
    if (!GetSystemTimes(&i, &k, &u)) return 0;
    const unsigned long long ti = ((unsigned long long)i.dwHighDateTime << 32) | i.dwLowDateTime;
    *idle = ti; *total = (((unsigned long long)k.dwHighDateTime << 32) | k.dwLowDateTime) + (((unsigned long long)u.dwHighDateTime << 32) | u.dwLowDateTime);
    return 1;
#endif
    FILE *f = fopen("/proc/stat", "r");
    if (!f) return 0;
    unsigned long long v[8] = {0};
    int n = fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
    fclose(f);
    if (n < 4) return 0;
    unsigned long long t = 0;
    for (int i = 0; i < 8; i++) t += v[i];
    *idle = v[3] + v[4]; *total = t;
    return 1;
}
static int read_mem(unsigned long long *avail_kb, unsigned long long *total_kb) {
    DpSysMem m;
    if (!dp_sysmem(&m)) return 0;
    *avail_kb = m.avail >> 10; *total_kb = m.total >> 10;
    return 1;
}
void *controller_main(void *arg) {
    Shared *sh = arg;
    long ncpu = sysconf(_SC_NPROCESSORS_ONLN); if (ncpu < 1) ncpu = 1;
    unsigned long long i0 = 0, t0 = 0, i1, t1;
    int have = dp_core_read_cpu(&i0, &t0);
    unsigned ram_cap = sh->wmax;
    struct timespec pc0, pc1, w0, w1;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &pc0); clock_gettime(CLOCK_MONOTONIC, &w0);
    while (!__atomic_load_n(&sh->stop_monitor, __ATOMIC_RELAXED)) {
        struct timespec ts = {1, 0};
        nanosleep(&ts, NULL);
        if (!have || !dp_core_read_cpu(&i1, &t1) || t1 <= t0) { have = dp_core_read_cpu(&i0, &t0); continue; }
        double busy = ncpu * (1.0 - (double)(i1 - i0) / (double)(t1 - t0));   // cores in use, ours included
        i0 = i1; t0 = t1;
        unsigned cur = __atomic_load_n(&sh->allowed, __ATOMIC_RELAXED);
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &pc1); clock_gettime(CLOCK_MONOTONIC, &w1);
        double dw = (w1.tv_sec - w0.tv_sec) + (w1.tv_nsec - w0.tv_nsec) / 1e9;
        double ours_cpu = dw > 0 ? ((pc1.tv_sec - pc0.tv_sec) + (pc1.tv_nsec - pc0.tv_nsec) / 1e9) / dw : 0;   // cores we really got
        pc0 = pc1; w0 = w1;
        double others = busy - ours_cpu; if (others < 0) others = 0;   // cores taken by other processes
        unsigned ours = (unsigned)(ours_cpu + 0.5);
        long want = (long)(ncpu - others + 0.5);
        unsigned long long av, tot;
        if (read_mem(&av, &tot)) {   // RAM cap: persistent, lowered under 10% / 1 GiB free, lifted only above 20% / 2 GiB
            if (av < tot / 10 || av < 1048576ull) { if (ram_cap > 1) ram_cap--; }
            else if (av > tot / 5 && av > 2097152ull && ram_cap < sh->wmax) ram_cap++;
        }
        if (want > (long)ram_cap) want = ram_cap;
        if (want < (long)sh->wmin) want = sh->wmin;
        if (want > (long)sh->wmax) want = sh->wmax;
        if (want != (long)cur && (labs(want - (long)cur) > 1 || want == (long)sh->wmin || want == (long)sh->wmax)) {
            fprintf(stderr, "core: auto workers %u -> %ld (cores busy %.1f, ours %u)\n", cur, want, busy, ours);
            __atomic_store_n(&sh->allowed, (unsigned)want, __ATOMIC_RELAXED);
            pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu);
        }
    }
    return NULL;
}

// generic time limits: --min-time S (no stagnation stop before), --max-time S (hard stop),
// --stall-time S (stop after S seconds without a newly covered ROM byte).  All optional, all platforms.
#define LIMITS_SUSPENDED_SECS 5   // a tick lasts 0.2 s: a longer gap means the process was not running
void *limits_main(void *arg) {
    Shared *sh = arg;
    const DpCoreConfig *cfg = sh->cfg;
    time_t t0 = time(NULL), last_gain = t0, tick = t0;
    size_t seen = 0;
    while (!__atomic_load_n(&sh->stop_monitor, __ATOMIC_RELAXED)) {
        struct timespec ts = {0, 200000000};
        nanosleep(&ts, NULL);
        time_t now = time(NULL);
        // A process suspended from outside (the campaign stops forks under IO pressure) did not run: that time counts for neither limit.
        if (now - tick > LIMITS_SUSPENDED_SECS) { t0 += now - tick; last_gain += now - tick; }
        tick = now;
        size_t n = 0;
        if (cfg->stall_secs) for (size_t i = 0; i < sh->out->rom_size; i++) {
            uint8_t flags = __atomic_load_n(&sh->out->flags[i], __ATOMIC_RELAXED);
            if (flags & (SNAP_OBSERVED | DP_CORE_FORCED)) n++;
        }
        if (n > seen) { seen = n; last_gain = now; }
        int why = 0;
        if (cfg->max_secs && (uint32_t)(now - t0) >= cfg->max_secs) why = 1;
        else if (cfg->stall_secs && (uint32_t)(now - t0) >= cfg->min_secs && (uint32_t)(now - last_gain) >= cfg->stall_secs) why = 2;
        if (why) {
            __atomic_store_n(&sh->halt, why, __ATOMIC_RELAXED);
            pthread_mutex_lock(&sh->mu); pthread_cond_broadcast(&sh->cv); pthread_mutex_unlock(&sh->mu);
            break;
        }
    }
    return NULL;
}


// C4: static inference over the classified map, one implementation for every ISA.  Padding runs, small gaps between
// classified cells and the siblings of copied tables are tagged in r->inferred (DP_MAP_*): inferences, never
// observations, and a classified byte is never overwritten.
typedef struct { size_t run, word, head; } SibWord;   // a read word naming the start of a copied run
static int sib_order(const void *a, const void *b) {
    const SibWord *x = a, *y = b;
    return x->run != y->run ? (x->run > y->run) - (x->run < y->run) : (x->word > y->word) - (x->word < y->word);
}
void infer_static(DpCoreResult *r, DpMachine *m, const DpCoreConfig *cfg) {
    const uint8_t *img = cfg->rom_image;
    size_t n = r->rom_size;
    if (!img || cfg->rom_image_size < n || !n) return;
    r->inferred = calloc(n, 1);
    if (!r->inferred) return;
    const uint8_t any = DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_COPIED | DP_CORE_COMPRESSED | DP_CORE_DATA | DP_CORE_STATIC;
    const uint8_t code = DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC;
    // padding: a run of one value over bytes nothing classified ($00/$FF from 8 bytes, the others from 32)
    for (size_t i = 0; i < n;) {
        size_t j = i;
        while (j < n && img[j] == img[i] && !(r->flags[j] & any)) j++;
        size_t len = j - i;
        if (len >= ((img[i] == 0 || img[i] == 0xFF) ? 8u : 32u)) {
            for (size_t k = i; k < j; k++) r->inferred[k] = DP_MAP_PAD;
            r->padding_bytes += len;
        }
        i = j > i ? j : i + 1;
    }
    // copy-table siblings: a verbatim-copied run whose source address appears as a word of a data table; the other
    // entries of that table point at same-length siblings.  The word resolves through the machine's final mapping.
    const unsigned pw = m->isa && m->isa->ptr_width ? m->isa->ptr_width : 0;
    if (pw == 2 || pw == 4) {
        unsigned be = m->isa->big_endian;
        // one pass over the read words: only those that name the start of a copied run (or up to 3 bytes before) are kept
        SibWord *sib = NULL; size_t nsib = 0, csib = 0, at = 0;
        for (size_t k = 0; k + pw <= n; k++) {
            if (!(r->flags[k] & DP_CORE_DATA) && !(k && (r->flags[k - 1] & DP_CORE_DATA))) continue;
            uint32_t w = 0;
            for (unsigned b = 0; b < pw; b++) w |= (uint32_t)img[k + (be ? pw - 1 - b : b)] << (8 * b);
            const int64_t head = m->rom_index(m, w);
            for (size_t s = head < 0 ? n : (size_t)head; s < n && s <= (size_t)head + 3; s++) {
                if (!(r->flags[s] & DP_CORE_COPIED) || (s && (r->flags[s - 1] & DP_CORE_COPIED))) continue;
                if (nsib == csib) {
                    const size_t c = csib ? csib * 2 : 256;
                    SibWord *g = realloc(sib, c * sizeof *g);
                    if (!g) { fprintf(stderr, "deepeel: copy-table inference cut short, out of memory\n"); goto collected; }
                    sib = g; csib = c;
                }
                sib[nsib++] = (SibWord){ s, k, (size_t)head };
            }
        }
collected:
        if (nsib) qsort(sib, nsib, sizeof *sib, sib_order);
        for (size_t s = 0; s < n;) {
            if (!(r->flags[s] & DP_CORE_COPIED)) { s++; continue; }
            size_t e = s; while (e < n && (r->flags[e] & DP_CORE_COPIED)) e++;
            size_t len = e - s;
            if (len >= 8 && len <= 4096) {
                while (at < nsib && sib[at].run < s) at++;
                for (; at < nsib && sib[at].run == s; at++) {
                    const size_t k = sib[at].word;
                    const int64_t head = (int64_t)sib[at].head;   // the copy's first byte can be missed by the read/write pairing: accept a table word a few bytes before the run
                    size_t blen = len + (s - (size_t)head);
                    if (blen < 16) continue;
                    size_t t0 = k, t1 = k + pw; unsigned entries = 1;
                    for (;;) {   // walk the table both ways while the words resolve into the ROM
                        if (entries >= 256 || t0 < pw) break;
                        uint32_t v = 0; for (unsigned b = 0; b < pw; b++) v |= (uint32_t)img[t0 - pw + (be ? pw - 1 - b : b)] << (8 * b);
                        if (m->rom_index(m, v) < 0) break;
                        t0 -= pw; entries++;
                    }
                    for (;;) {
                        if (entries >= 256 || t1 + pw > n) break;
                        uint32_t v = 0; for (unsigned b = 0; b < pw; b++) v |= (uint32_t)img[t1 + (be ? pw - 1 - b : b)] << (8 * b);
                        if (m->rom_index(m, v) < 0) break;
                        t1 += pw; entries++;
                    }
                    if (entries < 2) continue;
                    r->sib_tables++;
                    for (size_t q = t0; q < t1; q += pw) {
                        uint32_t v = 0; for (unsigned b = 0; b < pw; b++) v |= (uint32_t)img[q + (be ? pw - 1 - b : b)] << (8 * b);
                        int64_t tb = m->rom_index(m, v);
                        if (tb < 0 || tb == head) continue;
                        size_t end = (size_t)tb + blen > n ? n : (size_t)tb + blen;
                        int hit = 0;
                        for (size_t i = (size_t)tb; i < end && !hit; i++) if (r->flags[i] & code) hit = 1;
                        if (hit) { r->sib_refused++; continue; }
                        for (size_t i = (size_t)tb; i < end; i++)
                            if (!(r->flags[i] & any) && !r->inferred[i]) { r->inferred[i] = DP_MAP_INF_DATA; r->sib_bytes++; }
                    }
                    for (size_t q = t0; q < t1; q++) if (!(r->flags[q] & any) && !r->inferred[q]) r->inferred[q] = DP_MAP_TABLE;
                }
            }
            s = e;
        }
        free(sib);
    }
    // jump tables: around a data cell the run read, contiguous words that resolve to executed code form a dispatch table
    if (pw == 2 || pw == 4) {
        unsigned be = m->isa->big_endian;
        #define JT_WORD(p, out) do { uint32_t v_ = 0; for (unsigned b_ = 0; b_ < pw; b_++) v_ |= (uint32_t)img[(p) + (be ? pw - 1 - b_ : b_)] << (8 * b_); \
            int64_t t_ = m->rom_index(m, v_); (out) = (t_ >= 0 && (size_t)t_ < n && (r->flags[t_] & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC))); } while (0)
        for (size_t k = 0; k + pw <= n; k++) {
            if (!(r->flags[k] & DP_CORE_DATA) || (r->flags[k] & (DP_CORE_NATURAL | DP_CORE_FORCED))) continue;
            for (unsigned al = 0; al < pw; al++) {
                if (k < al) continue;
                size_t a = k - al; int ok;
                if (a + pw > n) continue;
                JT_WORD(a, ok);
                if (!ok || r->inferred[a] == DP_MAP_TABLE) continue;
                size_t lo = a, hi = a; unsigned entries = 1;
                for (;;) { if (lo < pw || entries >= 256) break; JT_WORD(lo - pw, ok); if (!ok) break; lo -= pw; entries++; }
                for (;;) { if (hi + 2 * pw > n || entries >= 256) break; JT_WORD(hi + pw, ok); if (!ok) break; hi += pw; entries++; }
                if (entries < 2) continue;
                r->jt_tables++;
                for (size_t q = lo; q < hi + pw; q++)
                    if (!(r->flags[q] & (DP_CORE_NATURAL | DP_CORE_FORCED)) && r->inferred[q] != DP_MAP_TABLE) { r->inferred[q] = DP_MAP_TABLE; r->jt_bytes++; }
                break;
            }
        }
        #undef JT_WORD
    }
    // small gaps between classified cells
    for (size_t i = 0; i < n;) {
        if ((r->flags[i] & any) || r->inferred[i]) { i++; continue; }
        size_t j = i;
        while (j < n && !(r->flags[j] & any) && !r->inferred[j]) j++;
        size_t len = j - i;
        uint8_t lf = i ? r->flags[i - 1] : 0, rf = j < n ? r->flags[j] : 0, c = 0;
        int lpad = i && r->inferred[i - 1] == DP_MAP_PAD, rpad = j < n && r->inferred[j] == DP_MAP_PAD;
        int ltab = i && r->inferred[i - 1] == DP_MAP_TABLE, rtab = j < n && r->inferred[j] == DP_MAP_TABLE;
        if (len <= 3 && (lf & code) && (rf & code)) c = DP_MAP_INF_CODE;
        // a short hole in the middle of a huge contiguous code block: its neighbours are code on both sides over a long stretch, so it is
        // suspect code (an inference, never an observation: nothing is executed, no jump is induced)
        else if (len <= GAP_HOLE_MAX && (lf & code) && (rf & code) && code_run_len(r->flags, n, i, -1, code) >= GAP_BLOCK_MIN && code_run_len(r->flags, n, j, +1, code) >= GAP_BLOCK_MIN) c = DP_MAP_INF_CODE;
        else if (len <= 1024 && lpad && (j >= n || rpad || !(rf & any))) c = DP_MAP_INF_PAD;
        else if (len <= 1024 && ((lf & any) || (rf & any))) c = DP_MAP_INF_DATA;
        /* The residual shapes of a long campaign (Zelda US: the last unknown
         * bytes): a small gap inside a run of table entries — the period
         * detection missed an entry — stays table; and a data gap bounded by
         * another inference (inferred-data blob tail, table|padding or
         * table|table boundary) with no kernel-classified code on either side
         * stays inferred data — the same data-continuity shape the report
         * level has always inferred (data neighbours, up to 1024).  All are
         * inferences, never observations. */
        else if (len <= 16 && ltab && rtab) c = DP_MAP_TABLE;
        else if (len <= 1024 && !((lf | rf) & code) &&
                 ((i && (r->inferred[i - 1] == DP_MAP_INF_DATA || r->inferred[i - 1] == DP_MAP_TABLE)) ||
                  (j < n && (r->inferred[j] == DP_MAP_INF_DATA || r->inferred[j] == DP_MAP_TABLE))))
            c = DP_MAP_INF_DATA;
        if (c) {
            for (size_t k = i; k < j; k++) r->inferred[k] = c;
            if (c == DP_MAP_INF_CODE) r->inferred_code += len; else if (c == DP_MAP_INF_PAD) r->inferred_pad += len; else if (c == DP_MAP_TABLE) r->jt_bytes += len; else r->inferred_data += len;
        }
        i = j;
    }
}

#undef LEAN_PATH
