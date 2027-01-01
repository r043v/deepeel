// core_sites.c: per-site coverage tables, context keys and the conditional solver (split out of core.c).
#include "desync/screencmp.h"
#include <sys/stat.h>
#include <unistd.h>
#include "core_internal.h"
#include "flightrec.h"
#include "stop.h"
#include "tasshot.h"
#include <lz4.h>
#include "../core/sha1.h"
#include "../core/dsy_capture.h"
#include "../report/report.h"
// weak: the standalone kernel tests link without the framebuffer watch (src/gui/fbwatch.c)
extern void dp_watch_frame(const uint32_t *argb, int w, int h, uint64_t frame, uint32_t movie_frame, uint32_t total, int done) __attribute__((weak));
extern int  dp_fb_ref_configured(void) __attribute__((weak));
extern void dp_fb_sync_gate(uint64_t frame) __attribute__((weak));
extern void dp_tasshot_capture(uint64_t, const char *, const uint32_t *, int, int) __attribute__((weak));
extern int dp_tasshot_finish(const char *, const DpTasSummary *) __attribute__((weak));
extern void dp_watch_audio(const int16_t *stereo, unsigned frames) __attribute__((weak));   // the sound of the frame about to be published (44.1 kHz stereo)

extern uint32_t dp_pce_trace_clock(void) __attribute__((weak));   // the PCE machine's CPU cycle at the traced instruction (pcemach.c)

#include <pthread.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>



// 1 when a conditional follows `pc` within 5 sequential instructions (memoised per ROM site)
int cond_ahead(Worker *w, const DpIsa *isa, uint32_t pc) {
    DpMachine *m = w->m;
    int64_t k = m->rom_index(m, pc);
    if (k < 0 || !isa->flow) return 0;
    uint32_t *e = &w->winmemo[(uint64_t)k * 2654435761u >> 16 & 0xFFFF];
    if ((*e >> 1) == (uint32_t)k + 1) return *e & 1;
    int yes = 0;
    uint32_t p = pc, fall = 0, tgt = 0xFFFFFFFFu;
    for (int i = 0; i < 5; i++) {
        uint8_t b[10];
        for (unsigned j = 0; j < sizeof b; j++) b[j] = m->fetch(m, p + j);
        DpFlowInfo f;
        memset(&f, 0, sizeof f);
        if (!isa->flow(b, p, &f) || !f.length) break;
        if (f.kind == DP_FLOW_COND) { yes = i > 0; fall = p + f.length; tgt = f.target >= 0 ? (uint32_t)f.target : 0xFFFFFFFFu; break; }   // the conditional itself starts no window
        if (f.kind != DP_FLOW_SEQ) break;
        p += f.length;
    }
    e[0x10000] = fall; e[0x20000] = tgt;   // the two sides of the conditional the window leads to (a window is useless once both are natural)
    *e = ((uint32_t)k + 1) << 1 | (uint32_t)yes;
    return yes;
}

// the conditional a window leads to has both sides covered by natural paths: nothing left to solve, no snapshot
int win_both_natural(Worker *w, DpCoreResult *loc, DpMachine *m, uint32_t pc) {
    int64_t k = m->rom_index(m, pc);
    const uint32_t *e = &w->winmemo[(uint64_t)k * 2654435761u >> 16 & 0xFFFF];
    uint32_t fall = e[0x10000], tgt = e[0x20000];
    return tgt != 0xFFFFFFFFu && covered_natural(loc, m, fall) && covered_natural(loc, m, tgt);
}

int covered_natural(DpCoreResult *r, DpMachine *m, uint32_t pc) {
    int64_t k = m->rom_index(m, pc);
    return k >= 0 && (size_t)k < r->rom_size && (__atomic_load_n(&r->flags[k], __ATOMIC_RELAXED) & DP_CORE_NATURAL);
}

// per-site fork counter, open addressing on the pc
uint32_t *site_count(SiteTab *t, uint32_t pc) {
    if (t->n * 2 >= t->cap) {
        size_t nc = t->cap ? t->cap * 2 : 256;
        Site *ns = calloc(nc, sizeof *ns);
        for (size_t i = 0; i < t->cap; i++)
            if (t->s[i].count) {
                size_t h = (t->s[i].pc * 2654435761u) & (nc - 1);
                while (ns[h].count) h = (h + 1) & (nc - 1);
                ns[h] = t->s[i];
            }
        free(t->s); t->s = ns; t->cap = nc;
    }
    size_t h = (pc * 2654435761u) & (t->cap - 1);
    while (t->s[h].count && t->s[h].pc != pc) h = (h + 1) & (t->cap - 1);
    if (!t->s[h].count) { t->s[h].pc = pc; t->n++; }
    return &t->s[h].count;
}

// Key of the configured RAM range (FNV-1a) or of the read RAM (8 bytes per step), mixed with the fork target
uint64_t cell_key(const DpCoreConfig *cfg, const uint8_t *ramread, DpMachine *m, uint32_t other) {
    uint64_t h = 1469598103934665603ull ^ other;
    const uint8_t *view = m->ram_view ? m->ram_view(m) : NULL;
    if (!(cfg->cell_hi > cfg->cell_lo)) {   // semantic cell: the RAM bytes the code has been seen to read (about 4096 at most), no game knowledge
        unsigned n = 0;
        // no contiguous view and indices that are addresses: read 32 bytes per fetch_n (one bank lookup, same bytes as fetch)
        uint8_t buf[32]; uint32_t base = UINT32_MAX;
        const int bulk = m->fetch_n && !m->ram_addr;
        // the read-set is sparse: skip whole unread blocks (this scan runs at every fork)
        for (uint32_t a = 0, rn = rsize(m); a < rn && n < 4096; ) {
            uint64_t w = 0, v = 0;
            if (!(a & ((8u << RAMREAD_BLOCK) - 1)) && rn - a >= (8u << RAMREAD_BLOCK)) { memcpy(&w, ramread + rn + (a >> RAMREAD_BLOCK), 8); if (!w) { a += 8u << RAMREAD_BLOCK; continue; } }
            if (!(a & ((1u << RAMREAD_BLOCK) - 1)) && !ramread[(size_t)rn + (a >> RAMREAD_BLOCK)]) { a += rn - a > (1u << RAMREAD_BLOCK) ? 1u << RAMREAD_BLOCK : rn - a; continue; }
            if (rn - a >= 32) { uint64_t q[4]; memcpy(q, ramread + a, 32); if (!(q[0] | q[1] | q[2] | q[3])) { a += 32; continue; } }
            const uint32_t len = rn - a >= 8 ? 8 : rn - a;
            memcpy(&w, ramread + a, len);   // one mark (0 or 1) per byte
            if (!w) { a += len; continue; }
            if (view && len == 8 && a + 8 <= m->ram_view_len) memcpy(&v, view + a, 8);
            else if (bulk && len == 8 && !(view && a < m->ram_view_len) && (a | 31u) < rn) {
                if ((a & ~31u) != base) { base = a & ~31u; m->fetch_n(m, base, buf, 32); }
                memcpy(&v, buf + (a & 31u), 8);
            } else
                for (uint32_t k = 0; k < len; k++)
                    if (ramread[a + k]) v |= (uint64_t)rbyte(m, view, a + k) << (8 * k);
            h = (h ^ (v & (w * 0xFFu))) * 0x9E3779B97F4A7C15ull;
            h = (h ^ (h >> 29) ^ w ^ ((uint64_t)a << 35)) * 0xD6E8FEB86659FD93ull;   // which bytes, and where
            h ^= h >> 32;
            n += (unsigned)((w * 0x0101010101010101ull) >> 56);   // the marks are 0 or 1
            a += len;
        }
        return h | 1;
    }
    for (uint32_t a = cfg->cell_lo; a <= cfg->cell_hi; a++) { h ^= m->fetch(m, a); h *= 1099511628211ull; }
    return h | 1;   // never 0: 0 marks an empty slot
}


// C11: the context projection of a fork: the machine's registers and mapper (ctx_reg_hash) plus the RAM pages the code of this ROM
// page and of the target's page has been seen to read (the liveness bitmap `live`), mixed with the target.  Dead registers cannot be
// told apart without operand decoding, so every register stays in the key: the projection only drops the RAM the code never reads.
uint64_t proj_key(const DpCoreResult *r, DpMachine *m, uint32_t pc, uint32_t other) {
    uint64_t h = 1469598103934665603ull ^ m->ctx_reg_hash(m) ^ ((uint64_t)other << 24);
    int64_t ks[2] = { m->rom_index(m, pc), m->rom_index(m, other) };
    const uint8_t *view = m->ram_view ? m->ram_view(m) : NULL;
    const uint32_t rn = rsize(m);
    for (int s = 0; s < 2; s++) {
        int64_t k = ks[s];
        if (k < 0 || (size_t)k >= r->rom_size || !r->live) continue;
        const uint32_t *row = r->live + ((size_t)k >> 8) * r->live_w;
        for (uint32_t w = 0; w < r->live_w; w++)
            for (uint32_t bits = row[w]; bits; bits &= bits - 1) {
                uint32_t pg = w * 32u + (uint32_t)__builtin_ctz(bits);
                uint32_t a = pg << 8, e = a + 256;
                if (view && e <= m->ram_view_len && e <= rn) {   // contiguous page: 8 bytes per multiply instead of one
                    for (; a < e; a += 8) { uint64_t w; memcpy(&w, view + a, 8); h = (h ^ w ^ ((uint64_t)s << 61)) * 0x9E3779B97F4A7C15ull; h ^= h >> 32; }
                } else
                for (; a < e && a < rn; a++) { h ^= rbyte(m, view, a) | ((uint64_t)s << 8); h *= 1099511628211ull; }
            }
        h ^= 0x9E3779B97F4A7C15ull;
    }
    return h | 1;
}

// 1 when the key is new (inserted), 0 when already present; caller holds sh->mu
int keyset_insert(uint64_t **set, size_t *cap, size_t *n, uint64_t key) {
    if (*n * 2 >= *cap) {
        size_t nc = *cap ? *cap * 2 : 1024;
        uint64_t *ns = calloc(nc, sizeof *ns);
        if (!ns) return 1;
        for (size_t i = 0; i < *cap; i++)
            if ((*set)[i]) { size_t h = keyhash((*set)[i]) & (nc - 1); while (ns[h]) h = (h + 1) & (nc - 1); ns[h] = (*set)[i]; }
        free(*set); *set = ns; *cap = nc;
    }
    size_t h = keyhash(key) & (*cap - 1);
    while ((*set)[h]) { if ((*set)[h] == key) return 0; h = (h + 1) & (*cap - 1); }
    (*set)[h] = key; (*n)++;
    return 1;
}
int cell_insert(Shared *sh, uint64_t key) { return keyset_insert(&sh->cellset, &sh->cellcap, &sh->celln, key); }

// A2: the context re-arm of B1 generalized to every fork technique (index replays, RNG,
// signatures, IRQ): one more fire of a technique already spent at this site, when the
// semantic cell (the RAM the code has been seen to read) differs from every one seen
// before.  The visit heuristic (1, 2, 4, 8) bounds the attempts; probe_ctx_cap bounds
// the productive contexts per site across every technique (saturation counted, never
// silent).  `tag` is the 4-bit channel in the key's top bits (8 index, 10 rng, 12 sig,
// 13 irq, 11 the B1 event probes); `sub` distinguishes sibling keys of one site (the
// IRQ delay).  1 when the (site, cell) pair was fresh and is now spent.
int ctx_rearm(Worker *w, const DpCoreConfig *cfg, DpCoreResult *loc, DpMachine *m,
                     int64_t ri, uint64_t tag, uint64_t sub, unsigned visit) {
    Shared *sh = w->sh;
    if (!sh->probectx || ri < 0) return 0;
    if (!cfg->unbounded && (!cfg->probe_ctx_cap || cfg->probe_ctx_cap <= 1)) return 0;
    if (!cfg->unbounded && (!visit || visit > 8 || (visit & (visit - 1)))) return 0;
    unsigned pcx = __atomic_load_n(&sh->probectx[ri], __ATOMIC_RELAXED);
    if (!pcx) return 0;                                           // a site that produced nothing stays spent
    if (!cfg->unbounded && pcx >= cfg->probe_ctx_cap) { loc->probe_ctx_sat++; return 0; }
    // Recompute the semantic cell at each attempt; a memo of already spent
    // composed keys still skips the shared lock.
    // The read set can remain unchanged while its RAM values change, and
    // loading a snapshot can change them without an observed write.
    uint64_t ck = cell_key(cfg, sh->ramread, m, (uint32_t)ri) ^ 0x5bd1e995u;
    if (cfg->unbounded && m->ctx_reg_hash) ck ^= keyhash(m->ctx_reg_hash(m));
    uint64_t pk = (keyhash(ck ^ ((uint64_t)ri << 32) ^ (tag << 24) ^ sub) & ((1ull << 60) - 1)) | (tag << 60);
    if (w->ckspent[keyhash(pk) & 4095] == pk + 1) return 0;   // known spent, the shared set only grows
    pthread_mutex_lock(&sh->mu);
    int fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, pk);
    pthread_mutex_unlock(&sh->mu);
    w->ckspent[keyhash(pk) & 4095] = pk + 1;
    return fresh;
}

// one more productive context at the site (shared counter, capped at 255)
void ctx_note(Shared *sh, int64_t ri) {
    if (!sh->probectx || ri < 0) return;
    unsigned pcx = __atomic_load_n(&sh->probectx[ri], __ATOMIC_RELAXED);
    if (pcx < 255) __atomic_store_n(&sh->probectx[ri], (uint8_t)(pcx + 1), __ATOMIC_RELAXED);
}


// pad masks cycled by play sessions (kernel mask bits: up down left right button1 button2 start)
// technique 1 (concolic form): the window start state `wsnap` is replayed with each RAM byte the window read set
// to a few candidate values (immediates of the window, +-1, 0, 1, 0xFF); a value that makes the conditional at
// `condpc` land on `other` is queued as a *natural* state (source: solved), no forced inversion.  Returns the
// number of states queued; the caller falls back to the forced fork when 0.
unsigned solve_cond(Worker *w, const DpCoreConfig *cfg, uint32_t condpc, uint32_t other, uint32_t input) {
    Shared *sh = w->sh; DpMachine *m = w->m; DpCoreResult *loc = &w->loc;
    uint8_t cand[64]; unsigned nc = 0;
    #define ADDC(v) do { uint8_t v_ = (uint8_t)(v); unsigned q_ = 0; while (q_ < nc && cand[q_] != v_) q_++; if (q_ == nc && nc < sizeof cand) cand[nc++] = v_; } while (0)
    for (unsigned i = 0; i < w->win_ni; i++) { ADDC(w->win_imm[i]); ADDC(w->win_imm[i] + 1); ADDC(w->win_imm[i] - 1); }
    ADDC(0); ADDC(1); ADDC(0xFF);
    for (unsigned b = 1; b < 8; b++) ADDC(1u << b);   // B2: powers of two (bit tests)
    unsigned queued = 0;
    const int kept = w->win_kept && dp_mach_keep(m, DP_KEEP_CURRENT) != NULL;
    uint8_t *cur = kept ? NULL : dp_state_alloc(sh->sbytes), *snap = dp_state_alloc(sh->sbytes);
    if ((!cur && !kept) || !snap) { free(cur); free(snap); return 0; }
    if (!kept) m->save(m, cur);
    #define TO_WINDOW() do { if (w->win_kept) m->rewind(m, DP_KEEP_WINDOW); else m->load(m, w->wsnap); } while (0)
    int saved_forced = w->cobs.forced, saved_track = w->cobs.track;
    obs_forced(&w->cobs, forced_deeper(saved_forced)); w->cobs.track = 0;
    for (unsigned a = 0; a < w->cobs.nram; a++) {
        uint32_t addr = w->cobs.ram[a];
        pthread_mutex_lock(&sh->mu);
        int fresh = keyset_insert(&sh->probeset, &sh->probecap, &sh->proben, (keyhash(((uint64_t)m->rom_index(m, condpc) + 1) * 0x9E3779B97F4A7C15ull ^ ((uint64_t)addr << 8) ^ ((uint64_t)other << 40)) & ((1ull << 60) - 1)) | (9ull << 60));   // A23: hashed (site, address, side)
        pthread_mutex_unlock(&sh->mu);
        if (!fresh) continue;
        loc->solve_tries++;
        // B2: the likely candidates first, then (full enumeration) every other byte value
        int hit = 0;
        for (unsigned c = 0; c < nc + 256 && !hit; c++) {
            uint8_t val;
            if (c < nc) val = cand[c];
            else {
                unsigned v = c - nc, q = 0;
                while (q < nc && cand[q] != (uint8_t)v) q++;
                if (q < nc) continue;   // already tried
                val = (uint8_t)v;
            }
            TO_WINDOW();
            m->poke(m, addr, val);
            int reached = 0;
            for (int st = 0; st < 16 && m->pc(m) != condpc; st++) if (!m->run(m)) break;
            if (m->pc(m) == condpc) { m->run(m); reached = 1; }
            if (reached && m->pc(m) == other) {
                TO_WINDOW();   // only a value that works is saved: a machine may keep what a save names
                m->poke(m, addr, val);
                m->save(m, snap);
                pthread_mutex_lock(&sh->mu);
                queue_push(sh, w->m, (Pending){ snap, w->win_pc, 0, 0, input, 0, 0, DP_SRC_SOLVED });
                pthread_cond_signal(&sh->cv);
                pthread_mutex_unlock(&sh->mu);
                snap = dp_state_alloc(sh->sbytes);
                if (!snap) goto out;
                queued++; loc->solved_forks++;
                hit = 1;
            }
        }
    }
out:
    obs_forced(&w->cobs, saved_forced); w->cobs.track = saved_track;
    if (kept) m->rewind(m, DP_KEEP_CURRENT); else m->load(m, cur);
    free(cur); free(snap);
    (void)cfg;
    return queued;
    #undef TO_WINDOW
    #undef ADDC
}


// Direct RAM loads into the accumulator/index register (techniques 3, 4, 7 on every ISA):
// the per-ISA decode lives in DpIsa.ram_load (M1); this wrapper adds the shared ROM check.
// Returns the load length and fills the address, the width in bytes (big-endian ISAs: the low-order byte is the last)
// and the destination data register (68000) when `bytes` is such a load of a non-ROM byte, else 0.
int direct_ram_load(DpMachine *m, const DpIsa *isa, const uint8_t *b, uint32_t *addr, int *idx_reg, int *width, int *dreg) {
    *idx_reg = 0; *width = 1; *dreg = -1;
    if (!isa->ram_load) return 0;
    int len = isa->ram_load(b, addr, idx_reg, width, dreg);
    if (!len || m->rom_index(m, *addr) >= 0) return 0;
    return len;
}

// technique 3: a RAM value compared with a constant, as one site.  Fills the address, value and width.
int ram_signature(DpMachine *m, const DpIsa *isa, uint32_t pc, const uint8_t *b, int dl_len, int idx_reg, uint32_t dl_addr,
                         int dl_width, int dl_dreg, uint32_t *addr, uint32_t *val, int *width) {
    uint8_t f[10];
    for (unsigned i = 0; i < sizeof f; i++) f[i] = m->fetch(m, pc + (dl_len ? (unsigned)dl_len : 0) + i);
    if (isa->ram_signature_wide &&
        isa->ram_signature_wide(m, pc, b, f, dl_len, dl_width, dl_dreg, dl_addr, addr, val, width))
        return 1;
    if (!dl_len || !isa->cmp_imm || idx_reg || f[0] != isa->cmp_imm) return 0;
    *addr = dl_addr; *val = f[1]; *width = 1;
    return 1;
}

// 1 when a ROM table access indexed by the loaded value follows within 16 bytes (technique 7):
// the per-ISA decode lives in DpIsa.rom_table_follows / DpIsa.table_proven (M1).
// B4: proven length (in entries) of the word table whose base load follows the RAM load; 0 when unproven.
// An entry is proven while its word designates the ROM at or above the ISA's legal-code floor (a legal code target).

// writes `v` over `width` bytes at `addr`, most significant byte first
void poke_wide(DpMachine *m, uint32_t addr, int width, uint32_t v) {
    for (int i = 0; i < width; i++) m->poke(m, addr + (uint32_t)i, (uint8_t)(v >> (8 * (width - 1 - i))));
}


static int pc_is_padding(DpMachine *m, uint32_t pc) {
    for (unsigned k = 0; k < 8; k++) { uint8_t b = m->fetch(m, pc + k); if (b != 0x00 && b != 0xFF) return 0; }
    return 1;
}
unsigned platform_entries(DpMachine *m, int with_reset, uint32_t pcs[DP_ENTRIES_MAX]) {
    unsigned n = 0;
    for (int i = 0; m->plat && i < m->plat->entry_count && n < DP_ENTRIES_MAX; i++) {
        const DpEntry *e = &m->plat->entries[i];
        if (e->kind == DP_SEED_RESET && !with_reset) continue;
        uint32_t pc = e->addr;
        if (e->cell) {   // a vector cell, in the byte order of the CPU
            const unsigned be = m->isa && m->isa->big_endian;
            pc = (uint32_t)(m->fetch(m, (uint32_t)e->addr + be) | (m->fetch(m, (uint32_t)e->addr + !be) << 8));
        }
        if (!pc_is_padding(m, pc)) pcs[n++] = pc;
    }
    return n;
}
