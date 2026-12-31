// core_closure.c: the kernel's static passes — the closure over executed transfers, the regstate-aware walker,
// jump/code tables, the speculative sweep and the end-of-run static proof.
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "core_internal.h"

// static closure (all ISAs): from a natural executed direct transfer, the target and the fall-through are
// swept linearly under the live bank mapping, following direct jumps/calls/conditionals, until a return, an
// unconditional jump, a computed transfer, an illegal opcode, a known byte or a non-ROM address.  The bytes are
// marked DP_CORE_STATIC: reachable code that no path executed, never counted as natural.
#define CLOSURE_INSTR 4096
// C3: one static walker over a "view" of the code: the live machine (its mapping at this moment) or a ROM image
// laid out bank*window + offset.  The two views differ only in how a pc becomes a compact ROM index and where the bytes come from.
// Geometry of the image layout (bank * win + offset): where the two windows sit and which one is the fixed bank.
typedef struct { uint32_t base; unsigned win; uint32_t nbanks; int fixed_high; } ImgGeo;
static ImgGeo img_geo(const DpMachine *m, const DpCoreConfig *cfg, unsigned win) {
    ImgGeo g = { m ? m->code_base : 0, win, cfg->rom_image_size / win, m ? m->fixed_high : 0 };
    return g;
}
static uint32_t geo_fixed_bank(const ImgGeo *g) { return g->fixed_high ? (g->nbanks ? g->nbanks - 1 : 0) : 0; }
// image index of address `pc` seen while `bk` is the switchable bank; -1 outside the two windows
static int64_t geo_index(const ImgGeo *g, uint32_t pc, uint32_t bk) {
    if (pc < g->base || pc - g->base >= 2u * g->win) return -1;
    uint32_t off = pc - g->base, w = off >= g->win;
    if (g->nbanks <= 1 && w) return -1;   // a single window (linear ROM, or one 16 KiB bank): the second window is not ROM
    return (int64_t)(((unsigned)w == (unsigned)g->fixed_high ? geo_fixed_bank(g) : bk) * g->win + (off & (g->win - 1u)));
}
// address and window of image bank `b` at offset `o`
static uint32_t geo_pc(const ImgGeo *g, uint32_t b, uint32_t o) {
    unsigned w = (b == geo_fixed_bank(g)) ? (unsigned)g->fixed_high : 1u - (unsigned)g->fixed_high;
    return g->base + w * g->win + o;
}
typedef struct { DpMachine *m; const DpCoreConfig *cfg; ImgGeo g; } ClosureView;
static int64_t cview_index(const ClosureView *v, const DpCoreResult *r, uint32_t pc, uint32_t bk) {
    if (v->m) { int64_t k = v->m->rom_index(v->m, pc); return (k >= 0 && (size_t)k < r->rom_size) ? k : -1; }
    int64_t ix = geo_index(&v->g, pc, bk);
    return (ix >= 0 && (size_t)ix + 1 <= v->cfg->rom_image_size && (size_t)ix < r->rom_size) ? ix : -1;
}
// --- C3: the regstate-aware closure (the generic port of the Sega closure's
// register tracking).  The ISA supplies the transfer table (DpIsa.reg_effect)
// and the machine the concrete state (DpMachine.get_regs); the walker carries
// a DpRegState per path.  Caps are per worker, counted, never silent; under
// --unbounded they are lifted (the seed set grows instead).
_Static_assert(DP_REG_N == 24, "reg_hash reads the known bytes as three words");
uint64_t reg_hash(const DpRegState *s) {   // four independent lanes (the old byte-by-byte chain was 48 dependent multiplications); the hash only keys the seen-set
    uint64_t k[3], l0 = 0xcbf29ce484222325ull, l1 = 0x9E3779B97F4A7C15ull, l2 = 0xC2B2AE3D27D4EB4Full, l3 = 0x165667B19E3779F9ull;
    memcpy(k, s->known, sizeof k);   // DP_REG_N (24) known bytes as three words
    for (unsigned i = 0; i < DP_REG_N; i += 4) {
        l0 = (l0 ^ s->v[i]) * 0x100000001b3ull;
        l1 = (l1 ^ s->v[i + 1]) * 0x100000001b3ull;
        l2 = (l2 ^ s->v[i + 2]) * 0x100000001b3ull;
        l3 = (l3 ^ s->v[i + 3]) * 0x100000001b3ull;
    }
    uint64_t h = l0 ^ (l1 * 0x9E3779B97F4A7C15ull) ^ (l2 * 0xC2B2AE3D27D4EB4Full) ^ (l3 * 0x165667B19E3779F9ull);
    for (unsigned i = 0; i < 3; i++) { h ^= k[i]; h *= 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
    return h;
}
int regwalk_seen(RegWalk *rw, uint64_t key) {   // 1 only when already present
    size_t h = (size_t)(key * 0x9E3779B97F4A7C15ull >> 40) & (rw->set_cap - 1);
    for (unsigned i = 0; i < rw->set_cap; i++, h = (h + 1) & (rw->set_cap - 1)) {
        if (!rw->set[h]) return 0;
        if (rw->set[h] == key) return 1;
    }
    return 0;
}
static int regwalk_grow(RegWalk *rw) {   // rehash into a twice-as-large table (1 on success)
    if (rw->set_cap > UINT_MAX / 2) return 0;
    unsigned ncap = rw->set_cap << 1;
    uint64_t *ns = calloc(ncap, sizeof *ns);
    if (!ns) return 0;
    for (unsigned i = 0; i < rw->set_cap; i++) {
        if (!rw->set[i]) continue;
        size_t h = (size_t)(rw->set[i] * 0x9E3779B97F4A7C15ull >> 40) & (ncap - 1);
        while (ns[h]) h = (h + 1) & (ncap - 1);
        ns[h] = rw->set[i];
    }
    free(rw->set);
    rw->set = ns;
    rw->set_cap = ncap;
    return 1;
}
int regwalk_insert(RegWalk *rw, uint64_t key) {   // 1 inserted, 0 refused: the hard ceiling is reached
    if (rw->set_n >= rw->set_cap - rw->set_cap / 4 && ((!rw->cfg->unbounded && rw->set_cap >= REG_SET_CEIL) || !regwalk_grow(rw))) return 0;
    size_t h = (size_t)(key * 0x9E3779B97F4A7C15ull >> 40) & (rw->set_cap - 1);
    for (unsigned i = 0; i < rw->set_cap; i++, h = (h + 1) & (rw->set_cap - 1)) {
        if (!rw->set[h]) { rw->set[h] = key; rw->set_n++; return 1; }
        if (rw->set[h] == key) return 1;
    }
    return 0;
}
#define CLOSURE_BANK_NODES 16
typedef struct { uint32_t addr; uint8_t val; int parent; uint32_t sel; } BankPoke;
// put the machine in the view of `node`: the saved live state, then the chain of mapper writes that led to the node
static void bank_apply(DpMachine *m, const uint8_t *snap, const BankPoke *pk, int node) {
    int chain[CLOSURE_BANK_NODES + 1], n = 0;
    for (int i = node; i > 0 && n < CLOSURE_BANK_NODES; i = pk[i].parent) chain[n++] = i;
    m->load(m, snap);
    while (n--) {
        if (pk[chain[n]].sel) m->map_sel_write(m, pk[chain[n]].sel, pk[chain[n]].val);   // tam: the MPRs the mask selects
        else m->poke(m, pk[chain[n]].addr, pk[chain[n]].val);
    }
}
// C3: the return stack of a walk path (the shadow of what the real stack would hold): a direct call pushes its return address and the walk
// continues there only when the callee reaches a return, so inline data after a call (the callee pops it and jumps past) is never swept
// as code and a callee that never returns never marks the caller's continuation.  Same rule as the Sega closure, ISA-neutral.
#define CLOSURE_RET 8
typedef struct { uint32_t pc[CLOSURE_RET], bk[CLOSURE_RET], trust[CLOSURE_RET]; unsigned n; } RetStk;
// a provable ROM read handed to DpIsa.reg_effect: the byte lands, the proof is
// recorded once per ROM byte (the explicit-constant-operand evidence)
typedef struct { RegWalk *rw; ClosureView v; const uint32_t *bk; } ProvCtx;
static int closure_prov_read(void *ctx, uint32_t addr, uint8_t *v) {
    ProvCtx *c = ctx;
    int64_t k = cview_index(&c->v, c->rw->r, addr, *c->bk);
    if (k < 0 || (size_t)k >= c->rw->rom_size) {
        // not ROM: the machine's RAM still answers (a pop or a read through a
        // concrete stack pointer) — no data proof is recorded for it
        if (c->v.m && c->v.m->fetch) { *v = c->v.m->fetch(c->v.m, addr); return 1; }
        return 0;
    }
    if (!(c->rw->provd[k >> 3] & (0x80u >> (k & 7)))) {
        c->rw->provd[k >> 3] |= (uint8_t)(0x80u >> (k & 7));
        c->rw->r->prov_data_bytes++;
    }
    *v = c->v.m ? c->v.m->fetch(c->v.m, addr) : c->v.cfg->rom_image[k];
    return 1;
}
// "zero data marked code" point 3: the first bytes of an untrusted entry (a
// call's fall-through, the inline-data idiom) are checked against the ISA's
// data signature (repeated rst $38, accumulator-store soup, undocumented
// no-op prefixes) and the entry is refused when they match.  A generic
// "eight sequential instructions with no control transfer" rule was tried and
// rejected on the bench: real straight-line leaf code (unrolled shifts,
// save/restore prologues) decodes exactly like that, and refusing its entry
// lost provably real code on Ace of Aces and Bank Panic.  The classic
// first-step guards (padding and pointer runs, data flags) are NOT
// duplicated: when the first step would hit one, the entry is left to the
// walk so it stops there with its own counter (closure_stopped_data).
static int closure_entry_is_data(const DpCoreResult *r, const DpIsa *isa, const ClosureView *v, uint32_t pc, int64_t k) {
    uint8_t w[10] = {0};
    if (v->m) for (unsigned i = 0; i < sizeof w; i++) w[i] = v->m->fetch(v->m, pc + i);
    else for (unsigned i = 0; i < sizeof w && (size_t)k + i < v->cfg->rom_image_size; i++) w[i] = v->cfg->rom_image[k + i];
    if ((w[0] == 0x00 || w[0] == 0xFF) && w[1] == w[0] && w[2] == w[0] && w[3] == w[0] && w[4] == w[0] && w[5] == w[0] && w[6] == w[0] && w[7] == w[0]) return 0;   // padding: the in-walk guard stops the first step
    int hit = !isa->no_ptr16_guard;
    for (int o = 0; o <= 4 && hit; o++) {   // a run of 3 pointer-like words covering the first byte: the in-walk guard handles it
        int ok = 1;
        for (int q = 0; q < 3 && ok; q++) { uint16_t wd = (uint16_t)(w[o + 2 * q] | w[o + 2 * q + 1] << 8); ok = wd >= 0x4000 && wd < 0x8000; }
        hit = ok;
    }
    if (hit) return 0;
    if (k >= 0 && (__atomic_load_n(&r->flags[k], __ATOMIC_RELAXED) & (DP_CORE_DATA | DP_CORE_COPIED))) return 0;   // a data-marked root: the walk stops on it
    return isa->entry_data_sig && isa->entry_data_sig(w, 8);
}
// A register-based table (DpCodeTable.base_reg): the base is the register's proven value plus the displacement.  `rs`: a walk's
// constants, or NULL for the concrete CPU.  Only ROM tables count (a table in RAM is data the program writes).  Returns 0 when
// the register is not fully known or the table is not in the ROM.
int code_table_resolve(DpMachine *m, const DpIsa *isa, DpCodeTable *t, const DpRegState *rs) {
    if (t->base_reg < 0) return 1;
    DpRegState cur;
    if (!rs) { if (!m->get_regs || !m->get_regs(m, &cur)) return 0; rs = &cur; }
    unsigned pw = isa->ptr_width >= 4 ? 0x0Fu : (1u << (isa->ptr_width ? isa->ptr_width : 2)) - 1;
    if ((unsigned)t->base_reg >= DP_REG_N || (rs->known[t->base_reg] & pw) != pw) return 0;
    uint32_t vmask = isa->ptr_width >= 4 ? 0xFFFFFFFFu : isa->ptr_width == 3 ? 0x00FFFFFFu : 0x0000FFFFu;
    t->base = (rs->v[t->base_reg] + (uint32_t)t->disp) & vmask;
    t->base_reg = -1;
    return m->rom_index(m, t->base) >= 0;
}

// Targets of a code table (DpIsa.code_table): `rel` tables hold signed word offsets from the base and end where the first
// entry's target begins; absolute tables hold pointers and may start one slot early (object ids begin at 1).
// An entry must be even, inside the ROM and decode as a legal instruction.  Returns the number of targets written.
unsigned code_table_targets(DpMachine *m, const DpIsa *isa, const DpCodeTable *t, uint32_t *out, unsigned max) {
    uint32_t first = 0xFFFFFFFFu; unsigned cnt = 0;
    const unsigned w = t->stride;
    const unsigned le = !isa->big_endian;
    const uint32_t amask = isa->ptr_width == 3 ? 0x00FFFFFFu : UINT32_MAX;
    const unsigned limit = t->count && t->count < DP_CODE_TABLE_MAX ? t->count : DP_CODE_TABLE_MAX;
    if (t->slots) {   // a run of branch instructions: every slot of the same opcode class is a root
        const unsigned opb = le ? w - 1u : 0u;   // the byte of a slot that holds its opcode
        unsigned hi = m->fetch(m, t->base + opb);
        for (unsigned e = 0; e < limit && cnt < max; e++) {
            uint32_t ea = (t->base + e * w) & amask;
            if (m->fetch(m, ea + opb) != hi || m->rom_index(m, ea) < 0) break;
            uint8_t b[10]; for (unsigned i = 0; i < sizeof b; i++) b[i] = m->fetch(m, ea + i);
            DpFlowInfo f; memset(&f, 0, sizeof f);
            if (!isa->flow(b, ea, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL) break;
            out[cnt++] = ea;
        }
        return cnt;
    }
    for (unsigned e = 0; e < limit && cnt < max; e++) {
        uint32_t ea = (t->base + e * w) & amask;
        if (t->rel && ea >= first) break;
        uint32_t v = 0; for (unsigned i = 0; i < w; i++) v |= (uint32_t)m->fetch(m, ea + i) << (8 * (le ? i : w - 1 - i));
        uint32_t tg;
        if (t->rel) tg = (t->base + (uint32_t)(int32_t)t->tdelta + (uint32_t)(int32_t)(int16_t)v) & amask;
        else if (le) tg = (isa->reg_target ? isa->reg_target(NULL, t->base, v) : v) | t->hi;
        else { if (v & ~amask) { if (e == 0) continue; break; } tg = v | (w == 2 ? t->hi : 0); }
        int bad = (tg & 1u) || m->rom_index(m, tg) < 0;
        if (!bad) {
            uint8_t b[10]; for (unsigned i = 0; i < sizeof b; i++) b[i] = m->fetch(m, tg + i);
            DpFlowInfo f; memset(&f, 0, sizeof f);
            bad = !isa->flow(b, tg, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL;
        }
        if (bad) { if ((!t->rel || t->tdelta) && e == 0) continue; break; }   // absolute tables: slot 0 may be the code before the table
        if (t->rel && tg > ea && tg < first) first = tg;
        out[cnt++] = tg;
    }
    return cnt;
}

// A walk's pending-side stack grows on demand (doubling, on the heap) instead of dropping roots at a fixed 256 entries: a dropped branch
// side left whole routines unreached (Sonic 1 final boss, 1 712 drops on a 600 s run).  The cap stays (reported by closure_stack_dropped).
static int closure_grow(uint32_t (**stack)[4], RetStk **rets, DpRegState **rg, unsigned *depth, uint32_t (**heap)[4], RetStk **hret, DpRegState **hrg, unsigned cap) {
    if (*depth >= cap) return 0;
    unsigned nd = *depth * 2 > cap ? cap : *depth * 2;
    uint32_t (*ns)[4] = malloc((size_t)nd * sizeof *ns); RetStk *nr = malloc((size_t)nd * sizeof *nr); DpRegState *ng = malloc((size_t)nd * sizeof *ng);
    if (!ns || !nr || !ng) { free(ns); free(nr); free(ng); return 0; }
    memcpy(ns, *stack, (size_t)*depth * sizeof *ns); memcpy(nr, *rets, (size_t)*depth * sizeof *nr); memcpy(ng, *rg, (size_t)*depth * sizeof *ng);
    free(*heap); free(*hret); free(*hrg);
    *heap = *stack = ns; *hret = *rets = nr; *hrg = *rg = ng; *depth = nd;
    return 1;
}
static void closure_run(DpCoreResult *r, const ClosureView *v, const DpIsa *isa, uint32_t root, uint32_t bank, uint32_t trust0,
                        const DpRegState *regs0, int thru0, unsigned budget0, RegWalk *rw) {
    uint32_t stack_s[256][4]; RetStk rets_s[256]; DpRegState rg_s[256];
    uint32_t (*stack)[4] = stack_s; RetStk *rets = rets_s; DpRegState *rg = rg_s;
    unsigned depth = 256, kthru_cap = 4096, seen_cap = 8192;
    uint32_t (*heap)[4] = NULL; RetStk *hret = NULL; DpRegState *hrg = NULL;
    if (v->cfg && v->cfg->unbounded) {   // P11: the fixed walk caps lift under --unbounded (budget and data rules still stop it); failures fall back silently to the small tables
        heap = malloc(4096 * sizeof *heap); hret = malloc(4096 * sizeof *hret); hrg = malloc(4096 * sizeof *hrg);
        if (heap && hret && hrg) { stack = heap; rets = hret; rg = hrg; depth = 4096; kthru_cap = 65536; seen_cap = 65536; }
    }
#define CLOSURE_ROOM() (sp < depth || closure_grow(&stack, &rets, &rg, &depth, &heap, &hret, &hrg, (v->cfg && v->cfg->unbounded) ? (1u << 22) : (1u << 14)))
    RetStk cr; unsigned sp = 0, budget = budget0 ? budget0 : (unsigned)CLOSURE_INSTR, kthru = 0, thru = (unsigned)thru0; cr.n = 0; uint64_t *seen = NULL;
    // C3: bank-switch simulation.  `ld a,n` then a store of A to a mapper bank register is replayed through the machine's own
    // mapper (poke) so the rest of the walk sees the new ROM view; every walk restores the live state when it ends and each
    // pending root remembers the chain of writes it was pushed under (node 0 = the live view).
    BankPoke pk[CLOSURE_BANK_NODES + 1]; int npk = 0, cur = 0, acc_known = 0, acc_age = 0; uint8_t acc = 0; uint8_t *snap = NULL;
    // C3: the register-constant state of the walk path (one per pending side; a
    // seeded walk starts from the concrete CPU registers, a plain one from all-unknown)
    DpRegState regs;
    int have_regs = (regs0 != NULL || isa->code_table != NULL) && isa->reg_effect != NULL;   // an ISA with register-based code tables tracks constants in every walk (lea T,a1 ; jmp helper)
    unsigned spw = isa->sp_width;   // the modeled stack: word size; the register width and stack page come from the ISA (6502 S is 8 bits above $0100)
    uint32_t spmask = isa->sp_addr_mask;                 // value mask of the SP bits that index memory
    unsigned spk = spmask, spb = 0;                      // known-bits mask of the same bytes (known[] is per byte)
    while (spk) { spb++; spk >>= 8; }
    uint32_t spknown = spb ? (1u << spb) - 1 : 0;
    if (regs0) regs = *regs0; else dp_regstate_clear(&regs);
#define CLOSURE_POP() do { sp--; cr = rets[sp]; thru = 0; pc = stack[sp][0]; bk = stack[sp][1]; trust = stack[sp][2]; acc_known = 0; regs = rg[sp]; \
        if (stack[sp][3] && budget < CLOSURE_INSTR / 8) budget = CLOSURE_INSTR / 8;   /* a simulated view gets its own bounded budget */ \
        if ((int)stack[sp][3] != cur) { bank_apply(v->m, snap, pk, (int)stack[sp][3]); cur = (int)stack[sp][3]; } } while (0)
    uint32_t trust = trust0;   // A13: code reached from executed code is trusted; the fall-through after a CALL is not (inline data idiom)
    uint32_t pc = root, bk = bank;
    ProvCtx pctx = { rw, *v, &bk };   // after bk: the provable reads follow the walk's live bank
    DpProvRom rom = { &pctx, closure_prov_read };
    if (v->m && !thru0) {   // the live walk counts its roots and skips a root already known (a seeded walk starts on executed code: it walks through)
        int64_t k0 = cview_index(v, r, pc, bk);
        if (k0 >= 0 && !trust0 && r->prov && r->prov[k0]) goto done;   // a provisional root holds nothing new for another untrusted walk
        if (k0 < 0 || (__atomic_load_n(&r->flags[k0], __ATOMIC_RELAXED) & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC))) goto done;
        r->closure_roots++;
    }
    if (!trust0 && !thru0) {   // point 3: a plain untrusted entry (a call's fall-through root) whose first instructions decode like data is refused
        int64_t k0 = cview_index(v, r, pc, bk);
        if (k0 >= 0 && closure_entry_is_data(r, isa, v, pc, k0)) { r->closure_entry_refused++; goto done; }
    }
    for (;;) {
        int64_t k = cview_index(v, r, pc, bk);
        int pass = 0;
        int known = k >= 0 && ((__atomic_load_n(&r->flags[k], __ATOMIC_RELAXED) & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC))
                               || (!trust && r->prov && r->prov[k]));   // a provisional byte holds nothing new for an untrusted walk; a trusted one must reach it to promote it
        // a known helper entered with a ROM address in a register (lea Table(pc),a5 ; jmp helper) is walked through once per distinct
        // register context: the helper's own table read resolves for this caller, which the first caller's walk could not do for it
        uint64_t rctx = 0;
        if (known && have_regs && isa->code_table && v->m && !cr.n && !thru)
            for (unsigned ri = 0; ri < DP_REG_N; ri++)
                if ((regs.known[ri] & 0x0F) == 0x0F && v->m->rom_index(v->m, regs.v[ri] & (isa->big_endian ? 0xFFFFFFu : 0xFFFFFFFFu)) >= 0 && (int)ri != (int)isa->sp_slot)
                    rctx = (rctx ^ ((uint64_t)regs.v[ri] + ri)) * 0x100000001B3ull;
        if (known && r->closure_ret && (cr.n || thru || rctx) && kthru < kthru_cap) {   // each known address is walked through once per walk
            if (!seen) seen = calloc(seen_cap, sizeof *seen);
            if (seen) {
                uint64_t key = ((uint64_t)k + 1) ^ (rctx << 20); size_t hh = (size_t)(key * 0x9E3779B97F4A7C15ull >> 51) & (seen_cap - 1); int dup = 0;
                while (seen[hh]) { if (seen[hh] == key) { dup = 1; break; } hh = (hh + 1) & (seen_cap - 1); }
                if (!dup) { seen[hh] = key; known = 0; kthru++; pass = 1; }
            }
        }   // C3: a pending return walks through known code (a per-walk allowance of 2048 instructions) to find the callee's ret
        if (k < 0 || !budget || known) {
            if (v->m && k >= 0 && !budget) r->closure_capped++;
            if (!sp) goto done;
            CLOSURE_POP();
            if (!budget) budget = 1;
            continue;
        }
        if (!trust && (__atomic_load_n(&r->flags[k], __ATOMIC_RELAXED) & (DP_CORE_DATA | DP_CORE_COPIED))) {   // untrusted code stops on data
            r->closure_stopped_data++;
            if (!sp) goto done;
            CLOSURE_POP();
            continue;
        }
        uint8_t b[10] = {0};
        if (v->m) for (unsigned i = 0; i < sizeof b; i++) b[i] = v->m->fetch(v->m, pc + i);
        else for (unsigned i = 0; i < sizeof b && (size_t)k + i < v->cfg->rom_image_size; i++) b[i] = v->cfg->rom_image[k + i];
        if (!trust && !isa->big_endian && !isa->no_ptr16_guard) {   // untrusted code stops inside a run of 3 pointer-like words (dispatch table), either alignment
            uint8_t w[12] = {0};   // bytes pc-4 .. pc+7
            if (v->m) for (int i = 0; i < 12; i++) w[i] = v->m->fetch(v->m, (uint32_t)((int)pc - 4 + i));
            else if (v->cfg && v->cfg->rom_image)
                for (int i = 0; i < 12; i++) { int64_t q = (int64_t)k - 4 + i; if (q >= 0 && (size_t)q < v->cfg->rom_image_size) w[i] = v->cfg->rom_image[q]; }
            int hit = 0;
            for (int o = 0; o <= 4 && !hit; o++) {   // a run of 3 words that covers the current byte (offset 4)
                int ok = 1;
                for (int q = 0; q < 3 && ok; q++) { uint16_t wd = (uint16_t)(w[o + 2 * q] | w[o + 2 * q + 1] << 8); ok = wd >= 0x4000 && wd < 0x8000; }
                hit = ok;
            }
            if (hit) {
                r->closure_stopped_data++;
                if (!sp) goto done;
                CLOSURE_POP();
                continue;
            }
        }
        if (!trust && (b[0] == 0x00 || b[0] == 0xFF) && b[1] == b[0] && b[2] == b[0] && b[3] == b[0] && b[4] == b[0] && b[5] == b[0] && b[6] == b[0] && b[7] == b[0]) {   // untrusted code stops on a padding run (8 bytes)
            r->closure_stopped_data++;
            if (!sp) goto done;
            CLOSURE_POP();
            continue;
        }
        DpFlowInfo f; memset(&f, 0, sizeof f);
        if (!isa->flow(b, pc, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL) {
            if (!sp) goto done;
            CLOSURE_POP();
            continue;
        }
        if (!pass) budget--;   // a walk through known code has its own allowance (kthru), it never eats the budget of new code
        if (v->m && r->closure_banks) {
            uint8_t av; uint32_t ad, sel;
            if (isa->acc_imm && isa->acc_imm(b, &av)) { acc = av; acc_known = 1; acc_age = 0; }
            else if (isa->st_acc_abs && isa->st_acc_abs(b, &ad)) {
                int is_map = acc_known && v->m->poke && npk < CLOSURE_BANK_NODES &&
                             (v->m->rom_index(v->m, ad) >= 0 || (v->m->mapper_reg && v->m->mapper_reg(v->m, ad)));
                if (is_map) {
                    if (!snap) { snap = malloc(v->m->state_bytes(v->m)); if (snap) v->m->save(v->m, snap); }
                    if (snap) {
                        // additive and last: the walk goes on under the view it already has (exactly the plain walk); the continuation under
                        // the new view is queued behind it and only gets what budget is left
                        pk[++npk] = (BankPoke){ ad, acc, cur, 0 }; r->closure_bank_sims++;
                        if (CLOSURE_ROOM()) { rets[sp] = cr; stack[sp][0] = pc + f.length; stack[sp][1] = bk; stack[sp][2] = trust; stack[sp][3] = (uint32_t)npk; rg[sp] = regs; sp++; }
                        else r->closure_stack_dropped++;
                    }
                }
            }
            // C3/fix_pce_tam: the HuC6280's lda #page / tam #mask motif — A goes into the selected MPRs,
            // the walk continues under the re-mapped windows (the old engine's static_tam, generic form)
            else if (isa->acc_map_write && v->m->map_sel_write && acc_known && npk < CLOSURE_BANK_NODES &&
                     isa->acc_map_write(b, &sel) && sel) {
                if (!snap) { snap = malloc(v->m->state_bytes(v->m)); if (snap) v->m->save(v->m, snap); }
                if (snap) {
                    pk[++npk] = (BankPoke){ 0, acc, cur, sel }; r->closure_bank_sims++;
                    if (CLOSURE_ROOM()) { rets[sp] = cr; stack[sp][0] = pc + f.length; stack[sp][1] = bk; stack[sp][2] = trust; stack[sp][3] = (uint32_t)npk; rg[sp] = regs; sp++; }
                    else r->closure_stack_dropped++;
                }
            }
            else if (acc_known && (f.kind != DP_FLOW_SEQ || ++acc_age > 2)) acc_known = 0;
        }
        if (isa->out_port && v->m && v->m->port_control) {   // C3: an OUT to a memory-control port can hide the stack RAM and the mapped ROM:
            int pk = 0; uint16_t pv = 0;                     // the concrete SP and the ghost-return pile die (the Sega closure's port_effect)
            if (isa->out_port(b, &pk, &pv) && v->m->port_control(v->m, pv, pk)) {
                r->closure_stack_invalidations += cr.n;
                cr.n = 0;
                regs.known[isa->sp_slot] = 0;
            }
        }
        if (r->isa_mode && k >= 0 && !r->isa_mode[k]) r->isa_mode[k] = (pc & isa->mode_mask) ? 2 : 1;
        if (k >= 0 && r->starts) __atomic_store_n(&r->starts[k], 1, __ATOMIC_RELAXED);
        for (unsigned i = 0; i < f.length; i++) {
            int64_t q = v->m ? cview_index(v, r, pc + i, bk) : (k + i < (int64_t)r->rom_size ? k + i : -1);
            if (q >= 0) {
                if (i == 0 && r->starts) __atomic_store_n(&r->starts[q], 1, __ATOMIC_RELAXED);
                if (i == 0 && v->m && v->m->cov_context) dp_cov_token_add(r, (uint32_t)q, pc, v->m->cov_context(v->m), 0);
                dp_core_win(r->win, (size_t)q, pc + i);
                // "zero data marked code" point 2: a byte reached by a trusted walk (a proven edge from
                // executed code) is static; a byte reached only by an untrusted one (a call's fall-through,
                // a concrete-stack return) is provisional — counted as code once execution, a trusted walk
                // or the Sega closure confirms it, never by the provisional marking itself
                if (trust) {
                    uint8_t old = __atomic_fetch_or(&r->flags[q], DP_CORE_STATIC, __ATOMIC_RELAXED);
                    if (!(old & (DP_CORE_STATIC | DP_CORE_NATURAL | DP_CORE_FORCED))) r->closure_bytes++;
                } else if (!(__atomic_load_n(&r->flags[q], __ATOMIC_RELAXED) & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC))) {
                    if (r->prov && !__atomic_exchange_n(&r->prov[q], 1, __ATOMIC_RELAXED)) r->closure_bytes++;
                }
            }
        }
        // C3: the transfer table rides the walk; a register-indirect transfer
        // resolves through the constants proven so far (per-site value cap,
        // counted, never silent; lifted under --unbounded)
        int indirect_ok = 0;
        int32_t tgt = f.target;
        if (have_regs && f.pair != DP_REG_PAIR_NONE && (f.kind == DP_FLOW_INDIRECT || (f.kind == DP_FLOW_CALL && f.target < 0))) {
            unsigned pw = isa->ptr_width, pm = pw >= 4 ? 0x0Fu : (1u << pw) - 1;
            uint32_t vmask = pw >= 4 ? 0xFFFFFFFFu : pw == 3 ? 0x00FFFFFFu : 0x0000FFFFu;
            if ((regs.known[f.pair] & pm) == pm) {
                tgt = (int32_t)(regs.v[f.pair] & vmask);
                if (isa->reg_target) tgt = (int32_t)isa->reg_target(b, pc, (uint32_t)tgt);
                int64_t kt = cview_index(v, r, (uint32_t)tgt, bk);
                if (kt >= 0 && rw && !rw->cfg->unbounded) {
                    uint32_t islot = (uint32_t)k & rw->mask;
                    if (rw->ind_vals[islot] >= REG_IND_CAP) { r->closure_reg_indirect_sat++; tgt = f.target; }
                    else { rw->ind_vals[islot]++; indirect_ok = 1; }
                } else if (kt >= 0) indirect_ok = 1;
                else r->closure_unresolved++;   // a resolved target outside the mapped view: counted, never silent
                if (indirect_ok) r->closure_reg_indirect++;
            } else r->closure_reg_miss++;
        }
        // C3: the concrete-stack return (the Sega closure's returns_resolved).
        // A seeded walk enters routines without having pushed their call: when
        // the walk carries a fully known SP (the machine's own stack), a `ret`
        // takes its continuation from the address the machine holds there.  The
        // entry state is read before reg_effect: the pop address is the SP the
        // instruction sees.  Per-site cap as for the indirect resolutions;
        // untrusted continuation (the path may have drifted from the machine's).
        if (spw && cr.n == 0 && (f.kind == DP_FLOW_RET || (f.kind == DP_FLOW_COND && f.target < 0)) &&
            (regs.known[isa->sp_slot] & spknown) == spknown && v->m) {
            unsigned retw = spw, retb = 0, retoff = 0;   // the return opcode's own pull: width, address bias (6502 rts adds one) and byte offset (6502 pushes pre-decrement); unmodeled opcodes (rti, rte) fall past
            uint32_t spv = 0, ra = 0;
            DpRegState rs = regs;
            if (isa->sp_ret && !isa->sp_ret(b, &retw, &retb, &retoff)) goto no_stackret;
            spv = regs.v[isa->sp_slot] & spmask;
            if (isa->big_endian) for (unsigned i = 0; i < retw; i++) ra = (ra << 8) | v->m->fetch(v->m, isa->sp_base | ((spv + retoff + i) & spmask));
            else for (unsigned i = 0; i < retw; i++) ra |= (uint32_t)v->m->fetch(v->m, isa->sp_base | ((spv + retoff + i) & spmask)) << (8 * i);
            ra += retb;
            rs.v[isa->sp_slot] = (regs.v[isa->sp_slot] & ~spmask) | ((spv + retw) & spmask);
            int64_t kt = cview_index(v, r, ra, bk);
            if (f.kind == DP_FLOW_RET) {
                if (kt < 0) r->closure_unresolved++;   // not a mapped ROM address: counted, never followed
                else if (rw && !rw->cfg->unbounded && rw->ind_vals[(uint32_t)k & rw->mask] >= REG_IND_CAP) r->closure_reg_indirect_sat++;
                else {
                    if (rw) rw->ind_vals[(uint32_t)k & rw->mask]++;
                    r->closure_reg_stackrets++;
                    regs = rs;
                    pc = ra; trust = 0; thru = 1; continue;
                }
            } else if (kt >= 0 && CLOSURE_ROOM()) {   // ret cc: the taken side pops and jumps, the walk goes on past it
                if (rw && !rw->cfg->unbounded && rw->ind_vals[(uint32_t)k & rw->mask] >= REG_IND_CAP) r->closure_reg_indirect_sat++;
                else {
                    if (rw) rw->ind_vals[(uint32_t)k & rw->mask]++;
                    rets[sp] = cr; stack[sp][0] = ra; stack[sp][1] = bk; stack[sp][2] = 0; stack[sp][3] = (uint32_t)cur; rg[sp] = rs; sp++;
                    r->closure_reg_stackrets++;
                }
            } else if (kt < 0) r->closure_unresolved++;
            else r->closure_stack_dropped++;
        }
no_stackret:;
        DpRegState regs_pre = regs;   // the state before this instruction: a table read's base register (adda.w (a1,d0.w),a1 rewrites it)
        if (have_regs && isa->reg_effect) {   // the constants survive per the ISA's transfer table
            DpRegState nxt;
            isa->reg_effect(b, pc, &regs, &nxt, &rom);
            regs = nxt;
        }
        if (v->m && isa->code_table && (f.kind == DP_FLOW_INDIRECT || f.kind == DP_FLOW_SEQ)) {   // a PC-relative table met by the walk: every entry is a root
            DpCodeTable ct = {0}; uint32_t lp = 0;
            if (isa->code_table(v->m, pc, b, &ct, &lp) && code_table_resolve(v->m, isa, &ct, &regs_pre)) {
                uint32_t tg[DP_CODE_TABLE_MAX];
                unsigned n = code_table_targets(v->m, isa, &ct, tg, DP_CODE_TABLE_MAX);
                for (unsigned i = 0; i < n; i++) {
                    if (cview_index(v, r, tg[i], bk) < 0) continue;
                    if (CLOSURE_ROOM()) { rets[sp] = cr; rets[sp].n = 0; stack[sp][0] = tg[i]; stack[sp][1] = bk; stack[sp][2] = trust; stack[sp][3] = (uint32_t)cur; rg[sp] = regs; sp++; }
                    else r->closure_stack_dropped++;
                }
                if (n) { r->closure_jp_tables++; r->closure_jp_entries += n; r->prov_data_bytes += (uint64_t)n * (ct.slots ? 0 : ct.stride);
                    if (!pass) { unsigned more = n * 512u, room = 16u * CLOSURE_INSTR; budget = budget + more > room ? (budget > room ? budget : room) : budget + more; } }   // every entry brings its own routine: the budget grows with the fan-out (bounded)
            }
        }
        if (isa->code_ptr_store && !pass) {   // B10: an immediate routine address parked in RAM becomes an untrusted entry (never from a pass over known code)
            uint32_t cp;
            if (isa->code_ptr_store(b, &cp) && !(cp & 1u)) {
                int64_t kc = cview_index(v, r, cp, bk);
                if (kc >= 0 && !(__atomic_load_n(&r->flags[kc], __ATOMIC_RELAXED) & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC))) {
                    if (closure_entry_is_data(r, isa, v, cp, kc)) r->closure_entry_refused++;
                    else if (CLOSURE_ROOM()) { rets[sp] = cr; rets[sp].n = 0; stack[sp][0] = cp; stack[sp][1] = bk; stack[sp][2] = 0; stack[sp][3] = (uint32_t)cur; rg[sp] = regs; sp++; r->closure_ptr_stores++; }
                    else r->closure_stack_dropped++;
                }
            }
        }
        int fall = f.fall || f.kind == DP_FLOW_SEQ || f.kind == DP_FLOW_COND || f.kind == DP_FLOW_CALL;
        if (f.kind != DP_FLOW_RET && (f.target >= 0 || (indirect_ok && f.kind == DP_FLOW_INDIRECT)) &&
            (f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_COND || f.kind == DP_FLOW_CALL || (f.kind == DP_FLOW_INDIRECT && indirect_ok)) && tgt >= 0) {
            if (cview_index(v, r, (uint32_t)tgt, bk) < 0) r->closure_unresolved++;
            else if (CLOSURE_ROOM()) {
                rets[sp] = cr;
                if (r->closure_ret && f.kind == DP_FLOW_CALL && f.cond < 0 && cr.n < CLOSURE_RET && !(__atomic_load_n(&r->flags[cview_index(v, r, (uint32_t)tgt, bk)], __ATOMIC_RELAXED) & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC))) {   // a callee already known is not walked again: its return cannot be followed, the legacy fall-through applies   // the callee's path remembers where it returns to
                    rets[sp].pc[cr.n] = pc + f.length; rets[sp].bk[cr.n] = bk; rets[sp].trust[cr.n] = trust; rets[sp].n = cr.n + 1;
                }
                stack[sp][0] = (uint32_t)tgt; stack[sp][1] = bk; stack[sp][2] = trust; stack[sp][3] = (uint32_t)cur; rg[sp] = regs; sp++;
                if (f.kind == DP_FLOW_CALL && spw && (rg[sp - 1].known[isa->sp_slot] & spknown) == spknown) {   // the callee runs with the return address pushed
                    rg[sp - 1].v[isa->sp_slot] = (rg[sp - 1].v[isa->sp_slot] & ~spmask) | ((rg[sp - 1].v[isa->sp_slot] - spw) & spmask);
                }
            }
            else r->closure_stack_dropped++;   // a root lost to the fixed stack is counted, never silent
        }
        const int icall = f.kind == DP_FLOW_INDIRECT && f.call && f.fall;   // `jsr (An)` / `jsr d(pc,Dn)`: a computed call still returns to the next instruction (untrusted, like a direct call)
        if (f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_RET || (f.kind == DP_FLOW_INDIRECT && !icall) || f.halt) fall = 0;
        else if (icall) fall = 1;
        if (r->closure_ret && cr.n && (f.kind == DP_FLOW_RET || (f.kind == DP_FLOW_COND && f.target < 0))) {
            // a return: the caller's continuation, carrying the trust the call site had (the callee proved the address is code)
            uint32_t rpc = cr.pc[cr.n - 1], rbk = cr.bk[cr.n - 1], rtr = cr.trust[cr.n - 1];
            if (f.kind == DP_FLOW_COND) {   // a conditional return: the taken side is queued, the walk goes on past it
                if (CLOSURE_ROOM()) { rets[sp] = cr; rets[sp].n--; stack[sp][0] = rpc; stack[sp][1] = rbk; stack[sp][2] = rtr; stack[sp][3] = (uint32_t)cur; rg[sp] = regs; sp++; r->closure_rets++; }
                else r->closure_stack_dropped++;
            } else { cr.n--; pc = rpc; bk = rbk; trust = rtr; thru = 1; r->closure_rets++; continue; }   // the continuation after a proven return walks through what the blind fall-through already marked (the callee's register constants ride on, the Sega closure's own rule)
        }
        if (fall) {
            if (f.kind == DP_FLOW_CALL || icall) {   // point 3: the fall-through continuation of a call (always untrusted, A13) is checked like an entry
                int64_t kx = cview_index(v, r, pc + f.length, bk);
                if (kx >= 0 && closure_entry_is_data(r, isa, v, pc + f.length, kx)) {
                    r->closure_entry_refused++;
                    if (!sp) goto done;
                    CLOSURE_POP();
                    continue;
                }
            }
            pc += f.length;
            if (f.kind == DP_FLOW_CALL || icall) trust = 0;   // A13: no trust after a call unless the callee was observed to return
        }
        else { if (!sp) goto done; CLOSURE_POP(); }
    }
done:
    free(seen); free(heap); free(hret); free(hrg);
    if (snap) { v->m->load(v->m, snap); free(snap); }   // the live machine is left exactly as the walk found it
#undef CLOSURE_POP
#undef CLOSURE_ROOM
}
// The window the B11 helpers decode: in one call where the machine offers it (the table scans ask millions of times).
static inline void chain_window(DpMachine *m, uint32_t pc, uint8_t b[10]) {
    if (m->fetch_n) m->fetch_n(m, pc, b, 10);
    else for (unsigned i = 0; i < 10; i++) b[i] = m->fetch(m, pc + i);
}
// B11 helper (dispatch-confirmed entries): like chain_plausible but a single instruction before the terminator is enough
// (`move.b x,d0 ; bra y` stubs); legal instructions only, a terminator within 24.
int chain_short(DpMachine *m, const DpIsa *isa, uint32_t pc) {
    for (unsigned n = 0; n < 24; n++) {
        uint8_t b[10]; chain_window(m, pc, b);
        DpFlowInfo f; memset(&f, 0, sizeof f);
        if (!isa->flow(b, pc, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL) return 0;
        if (f.kind == DP_FLOW_RET || f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_INDIRECT) return n >= 1;
        pc += f.length;
    }
    return 0;
}
// B11 helper: the address starts a straight-line chain of legal instructions that ends (within 24 instructions) in a return,
// an unconditional or computed jump, with at least 3 instructions before it.
int chain_plausible(DpMachine *m, const DpIsa *isa, uint32_t pc) {
    for (unsigned n = 0; n < 24; n++) {
        uint8_t b[10]; chain_window(m, pc, b);
        DpFlowInfo f; memset(&f, 0, sizeof f);
        if (!isa->flow(b, pc, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL) return 0;
        if (f.kind == DP_FLOW_RET || f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_INDIRECT) return n >= 2;
        pc += f.length;
    }
    return 0;
}
// B11 helper: eight consecutive legal instructions (or a terminator first): a routine too long to reach its terminator inside chain_short's window.
int chain_legal(DpMachine *m, const DpIsa *isa, uint32_t pc) {
    for (unsigned n = 0; n < 8; n++) {
        uint8_t b[10]; chain_window(m, pc, b);
        DpFlowInfo f; memset(&f, 0, sizeof f);
        if (!isa->flow(b, pc, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL) return 0;
        if (f.kind == DP_FLOW_RET || f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_INDIRECT) return 1;
        pc += f.length;
    }
    return 1;
}
// B11 helper: the address is a bare transfer stub (`jmp d16(pc)` / `bra` as the very first instruction): an entry of a table the dispatcher proves.
int chain_stub(DpMachine *m, const DpIsa *isa, uint32_t pc) {
    uint8_t b[10]; chain_window(m, pc, b);
    DpFlowInfo f; memset(&f, 0, sizeof f);
    return isa->flow(b, pc, &f) && f.length && f.kind == DP_FLOW_JUMP;
}
void closure_walk(DpCoreResult *r, DpMachine *m, const DpIsa *isa, uint32_t root, RegWalk *rw) {
    ClosureView v = { m, NULL, { 0, 0, 0, 0 } };
    closure_run(r, &v, isa, root, 0, 1, NULL, 0, CLOSURE_INSTR, rw);
}
void closure_walk_untrusted(DpCoreResult *r, DpMachine *m, const DpIsa *isa, uint32_t root, RegWalk *rw) {
    ClosureView v = { m, NULL, { 0, 0, 0, 0 } };
    closure_run(r, &v, isa, root, 0, 0, NULL, 0, CLOSURE_INSTR, rw);   // A13: the return address of a call may be inline data
}
// C3: the executed step seeds a walk from the concrete CPU registers — the
// Sega closure's per-step bootstrapping, generic.  Untrusted (the A13 data
// guards apply) and walk-through (it starts inside executed code), like the
// reference.
void closure_walk_regs(DpCoreResult *r, DpMachine *m, const DpIsa *isa, uint32_t root, const DpRegState *regs, RegWalk *rw) {
    ClosureView v = { m, NULL, { 0, 0, 0, 0 } };
    closure_run(r, &v, isa, root, 0, 0, regs, 1, CLOSURE_INSTR, rw);
}

// --- static proof: the end-of-run pass over the merged flags.  A naturally executed direct transfer proves its other
// side (the target, the fall-through of a conditional): the code there is walked, through forced bytes too (the live
// closure stops on them), up to a return, a computed transfer, an illegal opcode, read data or executed code.  The
// marks are DP_CORE_STATIC.  A target is followed only when its ROM byte is certain: a relative branch inside its
// 8 KiB page on every ISA; absolute targets where the mapping is fixed (GB banking, linear ROM).  The fall-through of a
// call is followed only when execution was seen to come back from that callee (inline data after a call otherwise).
typedef struct {
    DpCoreResult *r; const DpMachine *m; const DpIsa *isa; const uint8_t *rom; size_t n;
    uint8_t *seen, *returns;   // bitmaps over ROM indices: walked instruction starts; callees seen to return
    uint8_t *disp;             // callees that dispatch through the pointer table written after their call
    uint8_t *mode;             // DpIsa.mode_mask: per ROM index, 2 = decode with the mode bits set (r->isa_mode, extended by the walk)
    uint32_t *stack; size_t sp, cap;
} Proof;
#define PROOF_BIT(b, i) ((b)[(i) >> 3] & (1u << ((i) & 7)))
#define PROOF_SET(b, i) ((b)[(i) >> 3] |= (uint8_t)(1u << ((i) & 7)))
static uint32_t proof_pc(const Proof *p, size_t k) {
    if (p->m->fixed_low_banked) return (uint32_t)(k < 0x4000u ? k : 0x4000u + (k & 0x3FFFu));
    if (p->m->linear && !p->m->page_shift) return (p->m->code_base + (uint32_t)k) | (p->mode && p->mode[k] == 2 ? p->isa->mode_mask : 0);
    return p->m->code_base + (uint32_t)(k & 0x1FFFu);   // some window: only relative targets are used
}
static int proof_decode(const Proof *p, size_t k, uint32_t pc, DpFlowInfo *f) {
    uint8_t b[10] = {0};
    for (unsigned i = 0; i < sizeof b && k + i < p->n; i++) b[i] = p->rom[k + i];
    memset(f, 0, sizeof *f);
    return p->isa->flow(b, pc, f) && f->length && f->kind != DP_FLOW_ILLEGAL && k + f->length <= p->n;
}
// ROM index of the direct target of the instruction at k, or -1 when the mapping leaves it uncertain
// the GB mapping of address t as seen by the instruction at k
static int64_t proof_gb(const Proof *p, size_t k, uint32_t t) {
    if (t < 0x4000u) return t < p->n ? (int64_t)t : -1;
    if (t >= 0x8000u) return -1;
    size_t bank = k >> 14;
    if (!bank) { if (p->n > 0x8000u) return -1; bank = 1; }   // the fixed bank does not say which bank it calls
    size_t x = bank * 0x4000u + (t & 0x3FFFu);
    return x < p->n ? (int64_t)x : -1;
}
static int64_t proof_target(const Proof *p, size_t k, const DpFlowInfo *f) {
    if (f->target < 0) return -1;
    uint32_t pc = proof_pc(p, k), t = (uint32_t)f->target;
    if (p->mode) {   // a mode-tagged ISA: the walk learns the target's mode, then indexes the plain address
        int64_t x = (int64_t)(t & ~p->isa->mode_mask) - (int64_t)p->m->code_base;
        if (x < 0 || (size_t)x >= p->n) return -1;
        if (!p->mode[x]) p->mode[x] = (t & p->isa->mode_mask) ? 2 : 1;
        return x;
    }
    if (p->m->fixed_low_banked) return proof_gb(p, k, t);
    if (p->m->linear && !p->m->page_shift) {
        if (t < p->m->code_base || t - p->m->code_base >= p->n) return -1;
        return (int64_t)(t - p->m->code_base);
    }
    DpFlowInfo g; uint32_t pc2 = pc ^ 0x0100u;   // a relative branch moves with its own address, an absolute one does not
    if (!proof_decode(p, k, pc2, &g) || g.target < 0 || (uint32_t)(g.target - (int32_t)pc2) != (uint32_t)(f->target - (int32_t)pc)) return -1;
    int64_t x = (int64_t)k + (int32_t)(t - pc);
    return (x >= 0 && (size_t)x < p->n && ((size_t)x >> 13) == (k >> 13)) ? x : -1;
}
static void proof_push(Proof *p, int64_t k) {
    if (k < 0 || (size_t)k >= p->n || PROOF_BIT(p->seen, k) || (p->r->flags[k] & (DP_CORE_NATURAL | DP_CORE_DATA | DP_CORE_COPIED | DP_CORE_COMPRESSED))) return;
    if (p->sp == p->cap) {
        size_t nc = p->cap ? p->cap * 2 : 1024; uint32_t *ns = realloc(p->stack, nc * sizeof *ns);
        if (!ns) return;
        p->stack = ns; p->cap = nc;
    }
    p->stack[p->sp++] = (uint32_t)k;
}
// the next instruction in the same page (banked) or anywhere (linear)
static int64_t proof_next(const Proof *p, size_t k, unsigned len) {
    size_t x = k + len;
    if (!(p->m->linear && !p->m->page_shift) && (x >> 13) != (k >> 13)) return -1;
    return x < p->n ? (int64_t)x : -1;
}
// Entries of the pointer table at `a`, the bytes after a call to a dispatcher (GB: the idiom is `rst`, then `dw`).  The
// table ends at executed or walked code, at the lowest entry that follows it, or at a word that is no code address.
#define PROOF_TABLE_MAX 256
static unsigned proof_table(const Proof *p, size_t call, size_t a, uint32_t *out) {
    unsigned n = 0; size_t low = (size_t)-1;
    for (; n < PROOF_TABLE_MAX && a + 1 < p->n && (a >> 14) == (call >> 14) && a < low; a += 2) {
        if (((p->r->flags[a] | p->r->flags[a + 1]) & DP_CORE_NATURAL) || PROOF_BIT(p->seen, a)) break;
        uint32_t w = p->rom[a] | (uint32_t)p->rom[a + 1] << 8;
        int64_t x = w >= p->isa->code_min ? proof_gb(p, call, w) : -1;
        if (x < 0) break;
        if ((size_t)x > a && (size_t)x < low) low = (size_t)x;
        out[n++] = (uint32_t)x;
    }
    return n;
}
static void proof_walk(Proof *p) {
    while (p->sp) {
        size_t k = p->stack[--p->sp];
        if (PROOF_BIT(p->seen, k)) continue;
        PROOF_SET(p->seen, k);
        if (k + 8 <= p->n && (p->rom[k] == 0x00 || p->rom[k] == 0xFF) && !memcmp(p->rom + k, p->rom + k + 1, 7)) continue;   // filler
        DpFlowInfo f;
        if (!proof_decode(p, k, proof_pc(p, k), &f)) continue;
        int clash = 0;
        for (unsigned i = 0; i < f.length; i++) if (p->r->flags[k + i] & (DP_CORE_NATURAL | DP_CORE_DATA | DP_CORE_COPIED | DP_CORE_COMPRESSED)) clash = 1;
        if (clash) continue;
        if (p->r->starts) __atomic_store_n(&p->r->starts[k], 1, __ATOMIC_RELAXED);
        if (p->m->cov_context) dp_cov_token_add(p->r, (uint32_t)k, proof_pc(p, k), p->m->cov_context((DpMachine *)p->m), 0);
        for (unsigned i = 0; i < f.length; i++) {
            dp_core_win(p->r->win, k + i, proof_pc(p, k) + i);
            uint8_t old = p->r->flags[k + i];
            if (old & DP_CORE_STATIC) continue;
            p->r->flags[k + i] = old | DP_CORE_STATIC; p->r->proof_bytes++;
            if (old & DP_CORE_FORCED) p->r->proof_forced++;
        }
        int direct = f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_COND || f.kind == DP_FLOW_CALL;
        int64_t t = direct ? proof_target(p, k, &f) : -1;
        if (t >= 0) proof_push(p, t);
        if (f.kind == DP_FLOW_CALL && f.cond < 0 && t >= 0 && PROOF_BIT(p->disp, t)) {   // the other entries of the table are code
            uint32_t e[PROOF_TABLE_MAX]; unsigned ne = proof_table(p, k, k + f.length, e);
            for (unsigned i = 0; i < ne; i++) proof_push(p, e[i]);
            continue;
        }
        int fall = f.kind == DP_FLOW_SEQ || f.kind == DP_FLOW_COND || (f.kind == DP_FLOW_INDIRECT && f.fall && f.cond >= 0);
        if (f.kind == DP_FLOW_CALL) fall = f.cond >= 0 || (t >= 0 && PROOF_BIT(p->returns, t));
        if (fall && !f.halt) {
            int64_t nx = proof_next(p, k, f.length);
            if (p->mode && nx >= 0 && !p->mode[nx]) p->mode[nx] = p->mode[k] ? p->mode[k] : 1;
            proof_push(p, nx);
        }
    }
}
// The tables behind the computed jumps that ran (r->jtent: GB, where the bank of a word follows from the table's own
// address).  Observed entries at most PROOF_JT_GAP bytes apart make one table; the words between them are its entries,
// and so are the neighbours whose target stays within PROOF_JT_SPAN of the targets that were jumped to.
#define PROOF_JT_GAP 16
#define PROOF_JT_SPAN 256
static int64_t proof_jt_word(const Proof *p, size_t a) {
    uint32_t w = p->rom[a] | (uint32_t)p->rom[a + 1] << 8;
    return w >= p->isa->code_min ? proof_gb(p, a, w) : -1;
}
static void proof_jump_tables(Proof *p) {
    const uint8_t *jt = p->r->jtent, *fl = p->r->flags;
    for (size_t a = 0; a + 1 < p->n; a++) {
        if (!jt[a]) continue;
        size_t last = a; int64_t lo = INT64_MAX, hi = -1;
        for (size_t b = a; b + 1 < p->n && b <= last + PROOF_JT_GAP && (b >> 14) == (a >> 14); b += 2) {
            if (b != a && ((fl[b] | fl[b + 1]) & DP_CORE_NATURAL)) break;
            if (!jt[b]) continue;
            last = b;
            int64_t x = proof_jt_word(p, b);
            if (x < 0 || !(fl[x] & DP_CORE_NATURAL)) continue;   // the jump went to another bank: it says nothing
            if (x < lo) lo = x;
            if (x > hi) hi = x;
        }
        if (hi >= 0) {
            lo -= PROOF_JT_SPAN; hi += PROOF_JT_SPAN;
            uint64_t before = p->r->proof_bytes;
            for (int dir = -1; dir <= 1; dir += 2) {   // outwards from the observed entries; -1 also covers the words between them
                int64_t low = INT64_MAX;   // a table ends where the lowest code it points at begins
                for (int64_t b = dir > 0 ? (int64_t)last + 2 : (int64_t)last; b >= 0 && b + 1 < (int64_t)p->n && ((size_t)b >> 14) == (a >> 14); b += 2 * dir) {
                    int inside = b >= (int64_t)a && b <= (int64_t)last;
                    if (!inside && (((fl[b] | fl[b + 1]) & DP_CORE_NATURAL) || PROOF_BIT(p->seen, b))) break;
                    int64_t x = proof_jt_word(p, (size_t)b);
                    if (!inside && (x < lo || x > hi || (dir > 0 && b >= low))) break;
                    if (x < 0) continue;
                    if (x > b && x < low) low = x;
                    size_t sp = p->sp;
                    proof_push(p, x);
                    if (p->sp > sp) { p->r->proof_roots++; proof_walk(p); }
                }
            }
            p->r->proof_jt_bytes += p->r->proof_bytes - before;
        }
        a = last + 1;
    }
}
void static_proof(DpCoreResult *r, const DpMachine *m, const DpCoreConfig *cfg) {
    Proof p = { .r = r, .m = m, .isa = m->isa, .rom = cfg->rom_image, .n = r->rom_size < cfg->rom_image_size ? r->rom_size : cfg->rom_image_size,
                .mode = r->isa_mode };
    p.seen = calloc(p.n / 8 + 1, 1); p.returns = calloc(p.n / 8 + 1, 1); p.disp = calloc(p.n / 8 + 1, 1);
    // three sweeps over the executed runs (each starts on an instruction): the callees that return, then the dispatchers
    // (never seen to return, and a word after one of their calls was executed), then the seeds
    for (int sweep = 0; p.seen && p.returns && p.disp && sweep < 3; sweep++) {
        for (size_t k = 0; k < p.n; ) {
            if (!(r->flags[k] & DP_CORE_NATURAL)) { k++; continue; }
            DpFlowInfo f;
            int ok = proof_decode(&p, k, proof_pc(&p, k), &f);
            for (unsigned i = 0; ok && i < f.length; i++) ok = (r->flags[k + i] & DP_CORE_NATURAL) != 0;
            if (!ok) { while (k < p.n && (r->flags[k] & DP_CORE_NATURAL)) k++; continue; }   // out of step: the rest of the run is left alone
            int direct = f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_COND || f.kind == DP_FLOW_CALL;
            int64_t t = direct ? proof_target(&p, k, &f) : -1, nx = proof_next(&p, k, f.length);
            if (!sweep) {
                if (f.kind == DP_FLOW_CALL && f.cond < 0 && t >= 0 && nx >= 0 && (r->flags[nx] & DP_CORE_NATURAL)) PROOF_SET(p.returns, t);
            } else if (sweep == 1) {
                if (m->fixed_low_banked && f.kind == DP_FLOW_CALL && f.cond < 0 && t >= 0 && !PROOF_BIT(p.returns, t) && nx >= 0 && !(r->flags[nx] & DP_CORE_NATURAL)) {
                    uint32_t e[PROOF_TABLE_MAX]; unsigned ne = proof_table(&p, k, (size_t)nx, e);
                    for (unsigned i = 0; i < ne; i++) if (r->flags[e[i]] & DP_CORE_NATURAL) PROOF_SET(p.disp, t);
                }
            } else {
                size_t before = p.sp;
                if (t >= 0) proof_push(&p, t);
                if (f.kind == DP_FLOW_CALL && f.cond < 0 && t >= 0 && nx >= 0 && PROOF_BIT(p.disp, t)) {
                    uint32_t e[PROOF_TABLE_MAX]; unsigned ne = proof_table(&p, k, (size_t)nx, e);
                    for (unsigned i = 0; i < ne; i++) proof_push(&p, e[i]);
                }
                if (f.kind == DP_FLOW_COND && nx >= 0) proof_push(&p, nx);
                if (p.sp > before) { r->proof_roots += p.sp - before; proof_walk(&p); }
            }
            k += f.length;
        }
    }
    if (m->fixed_low_banked && r->jtent && p.seen && p.returns && p.disp) proof_jump_tables(&p);
    free(p.seen); free(p.returns); free(p.disp); free(p.stack);
}

// B8: speculative disassembly of the holes (never "known"): in the gaps left by every other technique, a candidate chain of
// legal instructions is accepted when it ends in a return / unconditional jump / halt, every direct target lands on known
// code or on an instruction start of the chain itself, and it is not padding.  Works on the 16 KiB-window image layout.
// Marks r->spec only; the bytes stay out of the natural / forced / static classes.
// `only` >= 0: scan that one image page only, executed at the 8 KiB window address `wbase` (PCE page journal)
static void speculative_gaps_page(DpCoreResult *r, const DpIsa *isa, const DpCoreConfig *cfg, const DpMachine *mach, unsigned win, int64_t only, uint32_t wbase) {
    ImgGeo g = img_geo(mach, cfg, win);
    if (only >= 0) g.base = only ? wbase - win : wbase;   // page 0 is the fixed bank (window 0 of the geometry); others the switchable one
    if (!cfg->rom_image || !r->spec || !isa->flow) return;
    const uint8_t known = DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_STATIC;
    size_t img = cfg->rom_image_size < r->rom_size ? cfg->rom_image_size : r->rom_size;
    for (size_t bank = only >= 0 ? (size_t)only : 0; bank * win < img && (only < 0 || bank == (size_t)only); bank++) {
        for (uint32_t o = 0; o < win && bank * win + o < img; ) {
            size_t ix = bank * win + o;
            if ((r->flags[ix] & (known | DP_CORE_DATA | DP_CORE_COPIED)) || r->spec[ix] || (cfg->rom_known && cfg->rom_known[ix]) || (!bank && o < isa->code_min && (isa->big_endian || o >= 0x100)) || ((o & 1u) && isa->big_endian)) { o++; continue; }   // the cartridge header is data
            uint32_t starts[64]; unsigned ns = 0, len = 0; int ok = 0, same = 1; uint8_t first_op = 0;
            if (cfg->rom_image[ix] == 0x00 || cfg->rom_image[ix] == 0xFF) { o++; continue; }   // padding never starts a routine
            uint32_t tg[64]; unsigned nt = 0;
            int refd = r->refs && r->refs[ix]; unsigned need = refd ? 2 : 3;   // B9: a reference from executed code reinforces the candidate
            uint32_t cur = o;
            while (ns < 64) {
                size_t cx = bank * win + cur;
                if (cx >= img || cur >= win) break;
                if ((r->flags[cx] & (DP_CORE_DATA | DP_CORE_COPIED)) || r->spec[cx] || (cfg->rom_known && cfg->rom_known[cx])) break;
                if (r->flags[cx] & known) { ok = ns >= need; break; }   // runs into known code: the chain is consistent with it
                uint8_t b[10] = {0};
                for (unsigned i = 0; i < sizeof b && cx + i < img; i++) b[i] = cfg->rom_image[cx + i];
                uint32_t pc = geo_pc(&g, (uint32_t)bank, cur);
                DpFlowInfo f; memset(&f, 0, sizeof f);
                if (!isa->flow(b, pc, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL || f.length > win - cur || f.length > img - cx) break;
                if (ns && b[0] != first_op) same = 0;
                if (!ns) first_op = b[0];
                starts[ns++] = cur;
                if (f.target >= 0 && (f.kind == DP_FLOW_JUMP || f.kind == DP_FLOW_COND || f.kind == DP_FLOW_CALL) && nt < 64) {
                    uint32_t t = (uint32_t)f.target;
                    if (geo_index(&g, t, (uint32_t)bank) < 0 || (only > 0 && t < wbase)) { ns = 0; break; }   // a target outside the ROM windows: not a routine
                    tg[nt++] = t;
                }
                len = cur + f.length - o;
                int term = f.kind == DP_FLOW_RET || f.kind == DP_FLOW_INDIRECT || f.halt || (f.kind == DP_FLOW_JUMP && !f.fall);
                cur += f.length;
                if (term) { ok = ns >= need && !same; break; }
            }
            if (ok) {   // every direct target: known code, or an instruction start of this chain
                for (unsigned i = 0; i < nt && ok; i++) {
                    uint32_t t = tg[i];
                    int64_t txi = geo_index(&g, t, (uint32_t)bank); size_t tx = txi < 0 ? (size_t)-1 : (size_t)txi;
                    int good = tx < img && (r->flags[tx] & known);
                    if (!good && txi >= 0 && (size_t)txi / win == bank) {
                        uint32_t off = t & (win - 1u);
                        for (unsigned k = 0; k < ns; k++) if (starts[k] == off) good = 1;
                    }
                    if (!good) ok = 0;
                }
            }
            if (ok && len) {
                // 2: the run also starts where a routine can (after known code, another such run, a RET or two
                // padding bytes); only those are written into the coverage of the Sega/MSX machines
                const uint8_t *im = cfg->rom_image;
                const int bounded = ix >= 2 && ((r->flags[ix - 1] & known) || r->spec[ix - 1] == 2 || im[ix - 1] == 0xC9 ||
                                                ((im[ix - 1] == 0x00 || im[ix - 1] == 0xFF) && im[ix - 2] == im[ix - 1]));
                if (r->starts) for (unsigned i = 0; i < ns; i++) __atomic_store_n(&r->starts[bank * win + starts[i]], 1, __ATOMIC_RELAXED);
                for (unsigned i = 0; i < len; i++) { r->spec[ix + i] = bounded ? 2 : 1; r->spec_bytes++; }
                r->spec_runs++; if (refd) r->spec_ref_runs++;
                o += len;
            } else o++;
        }
    }
}

void speculative_gaps(DpCoreResult *r, const DpIsa *isa, const DpCoreConfig *cfg, const DpMachine *mach, unsigned win) {
    speculative_gaps_page(r, isa, cfg, mach, win, -1, 0);
}
// B8 on a mapper whose pages run at journaled windows: every page that was executed is scanned at its own address
void speculative_gaps_pages(DpCoreResult *r, const DpIsa *isa, const DpCoreConfig *cfg, const DpMachine *mach) {
    unsigned sh = mach->page_shift, win = 1u << sh;
    if (!cfg->rom_image || !r->page_win) return;
    size_t img = cfg->rom_image_size < r->rom_size ? cfg->rom_image_size : r->rom_size;
    // windows the mapper was seen to run code at; a page never executed is tried at each of them (a candidate is accepted
    // only when it decodes cleanly, so a wrong window yields nothing, and the first window to accept keeps the bytes)
    unsigned seen_w = 0;
    for (size_t p = 0; p * win < img; p++) if (r->page_win[p]) seen_w |= 1u << (r->page_win[p] - 1u);
    for (size_t p = 0; p * win < img; p++) {
        unsigned w = r->page_win[p];
        if (w) { speculative_gaps_page(r, isa, cfg, mach, win, (int64_t)p, (uint32_t)(w - 1u) << sh); continue; }
        for (unsigned k = 0; k < 8; k++)
            if ((seen_w & (1u << k))) speculative_gaps_page(r, isa, cfg, mach, win, (int64_t)p, (uint32_t)k << sh);
    }
}

// S4 (sm83/z80): an executed `jp hl` preceded (within 24 bytes) by `ld hl,nn` reads a table of code
// pointers at nn; each entry that starts a legal instruction is a static root.  Stride 2, up to 64 words.
// Static walk straight on the ROM image, for a target in a bank the machine does not currently map (S4 stride 3).
// Addresses < 0x4000 are bank 0, the others fold into the target's own bank.
static void closure_walk_img(DpCoreResult *r, const DpCoreConfig *cfg, const DpIsa *isa, uint32_t bank, uint32_t root, unsigned win, RegWalk *rw) {
    ClosureView v = { NULL, cfg, img_geo(NULL, cfg, win) };
    closure_run(r, &v, isa, root, bank, 1, NULL, 0, CLOSURE_INSTR, rw);
}

// S4 stride 3: entries are {addr lo, addr hi, bank}; the table sits in the currently mapped window.
static int closure_jp_table3(DpCoreResult *r, DpMachine *m, const DpCoreConfig *cfg, const DpIsa *isa, uint32_t base, int min_entries, RegWalk *rw) {
    if (!cfg->rom_image || base >= 0x8000) return 0;
    unsigned win = m->bank_shift ? 1u << m->bank_shift : 0x4000u;   // the machine's window geometry (E5)
    int64_t bi = base < win ? (int64_t)base : m->rom_index(m, base);
    if (bi < 0 || (size_t)bi + 6 > cfg->rom_image_size) return 0;
    uint32_t nbanks = (uint32_t)(cfg->rom_image_size / win);
    int cnt = 0;
    uint32_t tg[64][2];
    for (int e = 0; e < 64 && (size_t)bi + (size_t)e * 3 + 2 < cfg->rom_image_size; e++) {
        const uint8_t *en = cfg->rom_image + bi + (size_t)e * 3;
        uint32_t t = en[0] | (uint32_t)en[1] << 8, eb = en[2];
        unsigned topwin = m->rom_top_win ? m->rom_top_win : 2u;   // the machine's ROM window count (P3 hygiene: was the GB 2-window top)
        if (eb >= nbanks || t == 0x0000u || t == 0xFFFFu || t < isa->code_min || t >= topwin * win) break;
        uint32_t ix = (t < win ? 0 : eb) * win + (t & (win - 1u));
        if (ix >= r->rom_size || ix >= cfg->rom_image_size) break;
        uint8_t b[10] = {0};
        for (unsigned i = 0; i < sizeof b && ix + i < cfg->rom_image_size; i++) b[i] = cfg->rom_image[ix + i];
        DpFlowInfo f; memset(&f, 0, sizeof f);
        if (!isa->flow(b, t, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL) break;
        tg[cnt][0] = t; tg[cnt][1] = eb; cnt++;
    }
    if (cnt < min_entries) return 0;   // validated first: nothing is marked for a table that does not hold up
    for (int e = 0; e < cnt; e++) {
        r->closure_jp_entries++; r->prov_data_bytes += 3; r->closure_roots++;
        closure_walk_img(r, cfg, isa, tg[e][1], tg[e][0], win, rw);
    }
    if (cnt) r->closure_jp_tables++;
    return cnt;
}

// S4 (6502/huc6280): `jmp (abs)` ($6C) or `jmp (abs,x)` ($7C, HuC6280) whose
// operand sits in the mapped ROM window — the words that follow are a table of
// code pointers in the same window; each target that starts a legal instruction
// is a static root (stride 2, up to 64 words).  The kernel's first banked
// static-closure form for these ISAs (audit E5): the same-window semantics are
// the machine's own view, the walk needs no per-mapper geometry.
void closure_abs_table(DpCoreResult *r, DpMachine *m, const DpIsa *isa, uint32_t ta, RegWalk *rw) {
    int cnt = 0;
    for (unsigned e = 0; e < 64; e++) {
        uint32_t a = ta + e * 2u;
        uint32_t t = (uint32_t)m->fetch(m, a) | ((uint32_t)m->fetch(m, a + 1) << 8);
        if (m->rom_index(m, t) < 0) break;   // outside the ROM: end of the table
        uint8_t b[10] = {0};
        for (unsigned i = 0; i < sizeof b; i++) b[i] = m->fetch(m, t + i);
        DpFlowInfo f; memset(&f, 0, sizeof f);
        if (!isa->flow(b, t, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL) break;
        cnt++;
        closure_walk(r, m, isa, t, rw);
    }
    if (cnt) { r->closure_jp_tables++; r->closure_jp_entries += (uint64_t)cnt; r->prov_data_bytes += (uint64_t)cnt * 2; }
}

// A11: legal code target for a jp-table entry: the GB header ($0000-$014F) is not code on sm83, but z80
// (SMS/MSX/SG) code legitimately sits low; the upper bound is the machine's own ROM window, not $8000.
static int jp_target_ok(DpMachine *m, const DpIsa *isa, uint32_t t) {
    uint32_t lo = isa->code_min;
    return t >= lo && t < 0x10000u && m->rom_index(m, t) >= 0;
}

static int ring_has(const uint32_t *ring, unsigned n, uint32_t pc) {
    for (unsigned i = 0; i < n && i < 32; i++) if (ring[i] == pc) return 1;
    return 0;
}

// pair: 0 HL (`jp hl`/`jp (hl)`), 1 IX, 2 IY (`jp (ix)`/`jp (iy)`, P4) — the backward scan
// looks for the matching pair load (`ld hl,nn` / DD|FD `ld ix,nn`).
void closure_jp_table(DpCoreResult *r, DpMachine *m, const DpCoreConfig *cfg, const DpIsa *isa, uint32_t pc, unsigned pair, const uint32_t *ring, unsigned nring, RegWalk *rw) {
    if (!isa->hl_jp_table) return;
    if (pair == 0) {   // byte-granular: ld b,n / ld c,m then ld h,b / ld l,c (or the reverse pair) before the jump
        int hb = -1, lc = -1, mv = 0;
        for (uint32_t d = 1; d <= 24 && d <= pc; d++) {
            uint8_t o = m->fetch(m, pc - d);
            if (o == 0x60 || o == 0x69) mv |= o == 0x60 ? 1 : 2;
            if (d >= 2 && hb < 0 && m->fetch(m, pc - d) == 0x06) hb = m->fetch(m, pc - d + 1);
            if (d >= 2 && lc < 0 && m->fetch(m, pc - d) == 0x0E) lc = m->fetch(m, pc - d + 1);
        }
        if (mv == 3 && hb >= 0 && lc >= 0 && jp_target_ok(m, isa, (uint32_t)(hb << 8 | lc))) {
            uint32_t t = (uint32_t)(hb << 8 | lc);
            int64_t kt = m->rom_index(m, t);
            if (kt >= 0 && (size_t)kt < r->rom_size && !(r->flags[kt] & DP_CORE_STATIC)) r->closure_jp_entries++;
            closure_walk(r, m, isa, t, rw);
            return;
        }
    }
    for (uint32_t d = pair ? 4u : 3u; d <= 24 && d <= pc; d++) {
        uint8_t lop = m->fetch(m, pc - d);
        int base_ok;
        if (pair)   // DD/FD 21 nn nn: the prefix starts the instruction, the operand rides two bytes further
            base_ok = lop == (pair == 1 ? 0xDDu : 0xFDu) && m->fetch(m, pc - d + 1) == 0x21;
        else {
            base_ok = lop == 0x21;
            if (lop == 0x11 || lop == 0x01)   // ld de/bc,nn then add hl,de/bc, or ld a,(de/bc) pointer reads, before the jump
                for (uint32_t q = pc - d + 3; q < pc; q++) { uint8_t o = m->fetch(m, q); if (o == (lop == 0x11 ? 0x19 : 0x09) || o == (lop == 0x11 ? 0x1A : 0x0A)) { base_ok = 1; break; } }
        }
        if (!base_ok) continue;
        if (ring && !ring_has(ring, nring, pc - d)) continue;   // A12: the load must be an executed opcode, not an operand byte that looks like one
        uint32_t base = m->fetch(m, pc - d + (pair ? 2u : 1u)) | (uint32_t)m->fetch(m, pc - d + (pair ? 3u : 2u)) << 8;
        if (base < 0x100 || m->rom_index(m, base) < 0) continue;
        int cnt = 0;
        for (int e = 0; e < 64; e++) {
            uint32_t t = m->fetch(m, base + e * 2) | (uint32_t)m->fetch(m, base + e * 2 + 1) << 8;
            if (!jp_target_ok(m, isa, t)) break;
            uint8_t b[10]; for (unsigned i = 0; i < sizeof b; i++) b[i] = m->fetch(m, t + i);
            DpFlowInfo f; memset(&f, 0, sizeof f);
            if (!isa->flow(b, t, &f) || !f.length || f.kind == DP_FLOW_ILLEGAL) break;
            uint32_t ea = base + (uint32_t)e * 2; int fresh = 1;
            for (unsigned z = 0; z < r->jp_seen_n; z++) if (r->jp_seen[z] == ea) { fresh = 0; break; }
            if (fresh) {
                if (r->jp_seen_n == r->jp_seen_cap) {
                    unsigned nc = r->jp_seen_cap ? r->jp_seen_cap * 2 : 256;
                    uint32_t *ns = realloc(r->jp_seen, nc * sizeof *ns);
                    if (ns) { r->jp_seen = ns; r->jp_seen_cap = nc; }
                }
                if (r->jp_seen_n < r->jp_seen_cap) r->jp_seen[r->jp_seen_n++] = ea;
            }
            if (fresh) {
                r->closure_jp_entries++; r->prov_data_bytes += 2;
            }
            closure_walk(r, m, isa, t, rw);
            cnt++;
        }
        if (cnt) { r->closure_jp_tables++; if (cnt < 2) closure_jp_table3(r, m, cfg, isa, base, 2, rw); return; }   // a lone stride-2 word may be the head of a stride-3 table
        if (closure_jp_table3(r, m, cfg, isa, base, 1, rw)) return;   // stride 3: the entries name their own bank
    }
}

// 68000 PC-relative code table: word entries are signed offsets from the base; the table ends where the
// first entry's target begins (the code the offsets point at follows the table).
void closure_code_table(DpCoreResult *r, DpMachine *m, const DpIsa *isa, const DpCodeTable *t, RegWalk *rw) {
    uint32_t tg[DP_CODE_TABLE_MAX];
    unsigned n = code_table_targets(m, isa, t, tg, DP_CODE_TABLE_MAX);
    for (unsigned i = 0; i < n; i++) closure_walk(r, m, isa, tg[i], rw);
    if (n) { r->closure_jp_tables++; r->closure_jp_entries += n; r->prov_data_bytes += (uint64_t)n * (t->slots ? 0 : t->stride); }
}

void mark(Shared *sh, DpCoreResult *r, DpMachine *m, uint32_t pc, unsigned len, int forced, uint32_t origin, uint8_t actor) {
    uint32_t nat_src = !forced ? (origin ? origin : DP_SRC_FORK_NATURAL) : 0;
    uint8_t how = forced ? DP_CORE_FORCED : DP_CORE_NATURAL;
    if (sh->cfg->fabricated_forced && (nat_src & DP_SRC_DYN_FABRICATED)) how = DP_CORE_FORCED;   // the source bit stays
    if (m->cov_context) {   // the coverage's @address and ~context tokens for this instruction head
        const uint64_t ctx = m->cov_context(m);
        const int entered = !r->cov_last_valid || pc != r->cov_last_pc + r->cov_last_len;
        r->cov_last_pc = pc; r->cov_last_len = (uint8_t)(len > 255 ? 255 : len); r->cov_last_valid = 1;
        const int64_t k0 = m->rom_index(m, pc);
        if (k0 >= 0 && (size_t)k0 < r->rom_size) dp_cov_token_add(r, (uint32_t)k0, pc, ctx, entered);
    }
    for (unsigned i = 0; i < len; i++) {
        int64_t k = m->rom_index(m, pc + i);
        if (k >= 0 && (size_t)k < r->rom_size) {
            if (!i && r->hits && (how & DP_CORE_NATURAL)) __atomic_fetch_add(&r->hits[k], 1, __ATOMIC_RELAXED);   // P13: execution heat of the instruction head, the game's own flow only
            if (!i && r->isa_mode && (how & DP_CORE_NATURAL || !r->isa_mode[k])) __atomic_store_n(&r->isa_mode[k], (uint8_t)((pc & m->isa->mode_mask) ? 2 : 1), __ATOMIC_RELAXED);
            if (m->page_shift && r->page_win && how & DP_CORE_NATURAL) __atomic_store_n(&r->page_win[(size_t)k >> m->page_shift], (uint8_t)(1u + (((pc + i) >> m->page_shift) & 7u)), __ATOMIC_RELAXED);
            dp_core_win(r->win, (size_t)k, pc + i);
            uint32_t srcbit = nat_src ? nat_src : forced_source(forced);   // A6: only a natural flow can be fabricated
            uint8_t bits = how | (i == 0 ? ((how & DP_CORE_NATURAL) ? DP_CORE_START_NATURAL : DP_CORE_START_FORCED) : 0);
            // read first: an atomic read-modify-write on an already covered byte only bounces the cache line
            uint8_t cur = __atomic_load_n(&r->flags[k], __ATOMIC_RELAXED);
            if ((cur & bits) == bits && (__atomic_load_n(&r->src_flags[k], __ATOMIC_RELAXED) & srcbit) == srcbit) continue;
            uint8_t old = __atomic_fetch_or(&r->flags[k], bits, __ATOMIC_RELAXED);
            if (!(old & (DP_CORE_NATURAL | DP_CORE_FORCED))) {
                r->first_seen[k] = __atomic_load_n(&sh->steps, __ATOMIC_RELAXED) + 1;
                r->first_actor[k] = actor;   // P13/A9: the byte's first-cover actor (0 on non-session paths, the src_flags carry the family)
                if (r->in_novelty_path) r->novelty_new_bytes++; else r->plain_new_bytes++;
            }
            __atomic_fetch_or(&r->src_flags[k], srcbit, __ATOMIC_RELAXED);
        }
    }
}

// A ramp byte: pc is in ROM and inside a run of at least DP_RAMP_FF ($FF) or DP_RAMP_00 ($00)
// identical bytes.  $FF chains rst $38 (never the head of real code twice in a row, see
// entry_data_sig); $00 needs a longer run so the real nop delay lines of timing code stay code.
// Only the bytes a path reaches from the ramp byte before (falling through, or an rst $38
// returning to the next byte) are padding: the byte a jump, a call or the reset lands on is an
// entry (the nop at $0100 before jp, a call target nop before ret) and stays code (run_path).
#define DP_RAMP_FF 16
#define DP_RAMP_00 33
int rom_ramp(DpMachine *m, uint32_t pc, uint8_t v) {
    if (v != 0xFF && v != 0x00) return 0;
    if (m->rom_index(m, pc) < 0) return 0;
    const unsigned need = v == 0xFF ? DP_RAMP_FF : DP_RAMP_00;
    unsigned n = 1;
    for (unsigned i = 1; i < need && n < need; i++) { if (m->rom_index(m, pc - i) < 0 || m->fetch(m, pc - i) != v) break; n++; }
    for (unsigned i = 1; i < need && n < need; i++) { if (m->rom_index(m, pc + i) < 0 || m->fetch(m, pc + i) != v) break; n++; }
    return n >= need;
}

