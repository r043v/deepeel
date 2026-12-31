// pce_machine.c: the PC Engine m0boy runtime as a DpMachine (spec §7.2).
// The explorer still drives the runtime singleton directly; this wrapper is
// the kernel-facing view over the same instance (exploration is sequential).
#include <stdlib.h>
#include <string.h>

#include "../core/coverage.h"
#include "../core/dpmachine.h"
#include "../platform/pce/pce.h"
#include "../explore/core.h"

typedef struct {
    const DpObservers *obs;
    void *user;
    // clones keep the image and initialise the runtime lazily in the worker thread
    // that uses it: the PCE machine state is thread-local
    const uint8_t *img; size_t img_size; int inited;
    int cd, arcade, observing_disc_copy;
    uint64_t frames;   // completed frames (relative clock for sessions)
    const uint8_t *src; size_t src_size;
    // last observed block transfer: an identical one (same code, operands, MPR map, source bytes, observer mode)
    // sets the same flags again, so the byte-by-byte observation is skipped (a game loop may repeat a 64 KiB TII)
    uint64_t blk_sig; int blk_valid;
} PceWrap;
static void pce_ensure(DpMachine *m) {
    PceWrap *w = m->impl;
    if (w->img && !w->inited) {
        if (!dp_pce_init(w->img, w->img_size)) return;
        if (w->arcade && !dp_pce_cd_arcade_enable()) {
            dp_pce_close();
            return;
        }
        w->inited = 1;
    }
}

static uint32_t pce_state_bytes(DpMachine *m) { pce_ensure(m); return (uint32_t)dp_pce_state_size() + 8; }
// Every RET of a non-CD PCE path ends the path (S is a byte, so "S < 0x2000" is always true). Observation on Bonk III, 3 M steps, 1 job: with the cut natural 7347 / forced 7329 ROM bytes (10698 paths); without it natural 6957 / forced 6200 (506 paths, the budget is spent in long runaway returns). Kept on purpose; pinned by core_irq_fork_pce.
static int pce_cut_sp(DpMachine *m) { pce_ensure(m); return 1; }
static uint64_t pce_ctx_reg_hash(DpMachine *m) {   // C11: HuC6280 registers and the MPR bank registers (no clocks)
    pce_ensure(m);
    DpPceCpu c = dp_pce_cpu();
    uint8_t b[] = { c.a, c.x, c.y, c.s, c.p, (uint8_t)c.pc, (uint8_t)(c.pc >> 8), c.mpr[0], c.mpr[1], c.mpr[2], c.mpr[3], c.mpr[4], c.mpr[5], c.mpr[6], c.mpr[7], c.irq_mask, c.speed };
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < sizeof b; i++) h = (h ^ b[i]) * 0x100000001b3ull;
    return h;
}
static uint64_t pce_state_hash(DpMachine *m) { pce_ensure(m); return dp_pce_state_hash(); }   // B5: control state, no clocks
// Coverage context: the eight MPR page registers packed MPR0 first (the
// same layout the recompiler's huc6280 context key uses).
static uint64_t pce_cov_context(DpMachine *m) {
    pce_ensure(m);
    DpPceCpu c = dp_pce_cpu();
    uint64_t key = 0;
    for (unsigned i = 0; i < 8; i++) key |= (uint64_t)c.mpr[i] << (8 * i);
    return key;
}
static void pce_save(DpMachine *m, uint8_t *buf) { pce_ensure(m); dp_pce_save(buf); memcpy(buf + dp_pce_state_size(), &((PceWrap *)m->impl)->frames, 8); }
static void pce_load(DpMachine *m, const uint8_t *buf) { pce_ensure(m); dp_pce_load(buf); memcpy(&((PceWrap *)m->impl)->frames, buf + dp_pce_state_size(), 8); }
static uint8_t pce_fetch(DpMachine *m, uint32_t a) { pce_ensure(m); return dp_pce_peek((uint16_t)a); }
static void pce_fetch_n(DpMachine *m, uint32_t a, uint8_t *o, unsigned n) { pce_ensure(m); dp_pce_peek_n((uint16_t)a, o, n); }
static void pce_poke(DpMachine *m, uint32_t a, uint8_t v) { pce_ensure(m); dp_pce_poke((uint16_t)a, v); }
static int64_t pce_rom_index(DpMachine *m, uint32_t a) {
    pce_ensure(m);
    if (((PceWrap *)m->impl)->observing_disc_copy && a >= 0x10000) return a - 0x10000;
    return dp_pce_rom_index((uint16_t)a);
}

// one step (an instruction or an interrupt dispatch)
static int pce_run(DpMachine *m) {
    pce_ensure(m);
    int frame_done = 0;
    int ok = dp_pce_step(&frame_done) > 0;
    PceWrap *w = m->impl;
    if (frame_done) w->frames++;
    if (w->cd) {
        uint32_t bytes;
        unsigned channel;
        uint32_t source = dp_pce_cd_copy(&bytes, &channel);
        if (bytes && w->obs && w->obs->on_copy) {
            // The shared copy observer takes a CPU address. Use a scoped range
            // above the 16-bit bus for copies that originate on the disc.
            w->observing_disc_copy = 1;
            w->obs->on_copy(w->user, 0x10000 + source, bytes, channel);
            w->observing_disc_copy = 0;
        }
    }
    return ok;
}

// kernel mask (up down left right button1 button2 start) -> m0boy PCE pad (I, II, Select, Run, Up, Right, Down, Left)
static void pce_set_input(DpMachine *m, uint32_t k) {
    pce_ensure(m);
    uint8_t p = 0;
    if (k & 0x10) p |= 0x01;
    if (k & 0x20) p |= 0x02;
    if (k & 0x40) p |= 0x08;
    if (k & DP_IN_SELECT) p |= 0x04;   // C12
    if (k & 0x01) p |= 0x10;
    if (k & 0x08) p |= 0x20;
    if (k & 0x02) p |= 0x40;
    if (k & 0x04) p |= 0x80;
    dp_pce_input(p);
}
static uint64_t pce_frame(DpMachine *m) { return ((PceWrap *)m->impl)->frames; }
static void pce_watch(DpMachine *m, int on) { (void)m; dp_pce_watch_enable(on); }
static int pce_render(DpMachine *m, uint32_t *argb, unsigned cap, int *w, int *h) { (void)m; return dp_pce_render(argb, cap, w, h); }

// the CPU core touches memory without calling the bus, so the data accesses the kernel observes
// (technique 1 reads, the ROM->RAM copy record, technique 6 streams) are decoded from the instruction
// before it runs: every 65C02/HuC6280 addressing mode of the loads, stores and compares, and the
// block transfers (TII/TDD/TIN/TIA/TAI).  Hardware registers are never peeked (a read could have effects).
static int pce_readable(uint16_t a) {
    unsigned page = dp_pce_mpr(a >> 13);
    return (page >= 0xF8 && page <= 0xFB) || dp_pce_rom_index(a) >= 0;
}
static uint16_t pce_zp(uint8_t z) { return (uint16_t)(0x2000 + z); }
static uint16_t pce_w16(uint16_t a) { return (uint16_t)(dp_pce_peek(a) | dp_pce_peek((uint16_t)(a + 1)) << 8); }

// effective address of a data access of `op` at `pc` (the operand bytes follow it); 0 when it has none.
// *wr is 1 for a pure store.  Read-modify-write and compare/load/ALU opcodes are reads.
static int pce_ea(uint16_t pc, uint8_t op, uint16_t *ea, int *wr) {
    DpPceCpu c = dp_pce_cpu();
    uint8_t b1 = dp_pce_peek((uint16_t)(pc + 1));
    uint16_t ab = pce_w16((uint16_t)(pc + 1));
    *wr = 0;
    switch (op) {
    case 0x9C: *ea = ab; *wr = 1; return 1;                                   // stz abs
    case 0x9E: *ea = (uint16_t)(ab + c.x); *wr = 1; return 1;                 // stz abs,x
    case 0x64: *ea = pce_zp(b1); *wr = 1; return 1;                           // stz zp
    case 0x74: *ea = pce_zp((uint8_t)(b1 + c.x)); *wr = 1; return 1;          // stz zp,x
    case 0x84: *ea = pce_zp(b1); *wr = 1; return 1;                           // sty zp
    case 0x94: *ea = pce_zp((uint8_t)(b1 + c.x)); *wr = 1; return 1;          // sty zp,x
    case 0x8C: *ea = ab; *wr = 1; return 1;                                   // sty abs
    case 0x86: *ea = pce_zp(b1); *wr = 1; return 1;                           // stx zp
    case 0x96: *ea = pce_zp((uint8_t)(b1 + c.y)); *wr = 1; return 1;          // stx zp,y
    case 0x8E: *ea = ab; *wr = 1; return 1;                                   // stx abs
    case 0xB6: *ea = pce_zp((uint8_t)(b1 + c.y)); return 1;                   // ldx zp,y
    case 0xBE: *ea = (uint16_t)(ab + c.y); return 1;                          // ldx abs,y
    case 0x34: *ea = pce_zp((uint8_t)(b1 + c.x)); return 1;                   // bit zp,x
    case 0x3C: *ea = (uint16_t)(ab + c.x); return 1;                          // bit abs,x
    case 0xB4: *ea = pce_zp((uint8_t)(b1 + c.x)); return 1;                   // ldy zp,x
    case 0xBC: *ea = (uint16_t)(ab + c.x); return 1;                          // ldy abs,x
    case 0x04: case 0x14: case 0x0C: case 0x1C:                               // tsb/trb
        *ea = (op & 8) ? ab : pce_zp(b1); return 1;
    case 0x24: case 0xA4: case 0xC4: case 0xE4: case 0xA6: *ea = pce_zp(b1); return 1;
    case 0x2C: case 0xAC: case 0xCC: case 0xEC: case 0xAE: *ea = ab; return 1;
    default: break;
    }
    if ((op & 3) == 1) {                                                      // ora and adc sta lda cmp sbc
        int store = (op >> 5) == 4;
        switch ((op >> 2) & 7) {
        case 0: *ea = pce_w16(pce_zp((uint8_t)(b1 + c.x))); break;                          // (zp,x)
        case 1: *ea = pce_zp(b1); break;                                                    // zp
        case 2: return 0;                                                                   // immediate
        case 3: *ea = ab; break;                                                            // abs
        case 4: *ea = (uint16_t)(pce_w16(pce_zp(b1)) + c.y); break;                         // (zp),y
        case 5: *ea = pce_zp((uint8_t)(b1 + c.x)); break;                                   // zp,x
        case 6: *ea = (uint16_t)(ab + c.y); break;                                          // abs,y
        default: *ea = (uint16_t)(ab + c.x); break;                                         // abs,x
        }
        *wr = store;
        return 1;
    }
    if ((op & 0x1F) == 0x12) { *ea = pce_w16(pce_zp(b1)); *wr = op == 0x92; return 1; }   // (zp) forms
    if ((op & 3) == 2 && op != 0x82 && op != 0xA2 && op != 0xC2) {                        // asl rol lsr ror dec inc (rmw)
        switch ((op >> 2) & 7) {
        case 1: *ea = pce_zp(b1); return 1;
        case 3: *ea = ab; return 1;
        case 5: *ea = pce_zp((uint8_t)(b1 + c.x)); return 1;
        case 7: *ea = (uint16_t)(ab + c.x); return 1;
        default: return 0;
        }
    }
    return 0;
}

static int pce_cd_bus_write(const PceWrap *w, const DpPceCpu *c, uint16_t addr) {
    unsigned page = c->mpr[addr >> 13];
    return w->cd && ((page == 0xFF && (addr & 0x1C00) == 0x1800) ||
                     (w->arcade && page >= 0x40 && page <= 0x43));
}

static void pce_data_access(PceWrap *w, uint16_t pc, uint8_t op) {
    DpPceCpu c = dp_pce_cpu();
    if (op == 0x73 || op == 0xC3 || op == 0xD3 || op == 0xE3 || op == 0xF3) {   // block transfers: src, dst, length
        uint16_t src = pce_w16((uint16_t)(pc + 1)), dst = pce_w16((uint16_t)(pc + 3)), len = pce_w16((uint16_t)(pc + 5));
        unsigned n = len ? len : 0x10000u;
        uint64_t sig = 0xcbf29ce484222325ull;
        #define SIGMIX(v) (sig = (sig ^ (uint64_t)(v)) * 0x100000001b3ull)
        SIGMIX(pc); SIGMIX(op); SIGMIX(src); SIGMIX(dst); SIGMIX(n); SIGMIX(w->obs->mode ? w->obs->mode(w->user) : 0);
        for (int k = 0; k < 8; k++) SIGMIX(c.mpr[k]);
        // source bytes: ROM is immutable (the MPR map in the signature identifies it), so only a source touching
        // anything else (WRAM, VRAM ports...) is hashed byte by byte
        unsigned lo = op == 0xC3 ? (unsigned)src - (n - 1) : src, hi = op == 0xC3 ? src : op == 0xF3 ? (unsigned)src + 1 : (unsigned)src + n - 1;
        int rom_src = op != 0xC3 || n - 1 <= src;   // a descending run must not wrap below 0
        if (rom_src && hi > 0xFFFF) rom_src = 0;
        for (unsigned pg = lo >> 13; rom_src && pg <= (hi >> 13); pg++)
            if (dp_pce_rom_index((uint16_t)(pg << 13)) < 0) rom_src = 0;
        if (!rom_src)
            for (unsigned i = 0; i < n; i++) {
                uint16_t sa = (uint16_t)(op == 0xC3 ? src - i : op == 0xF3 ? src + (i & 1) : src + i);
                SIGMIX(pce_readable(sa) ? dp_pce_peek(sa) : 0x100);
            }
        #undef SIGMIX
        if (!w->cd && w->blk_valid && w->blk_sig == sig) return;
        w->blk_sig = sig; w->blk_valid = 1;
        for (unsigned i = 0; i < n; i++) {
            uint16_t sa, da;
            switch (op) {
            case 0x73: sa = (uint16_t)(src + i); da = (uint16_t)(dst + i); break;          // tii
            case 0xC3: sa = (uint16_t)(src - i); da = (uint16_t)(dst - i); break;          // tdd
            case 0xD3: sa = (uint16_t)(src + i); da = dst; break;                          // tin
            case 0xE3: sa = (uint16_t)(src + i); da = (uint16_t)(dst + (i & 1)); break;    // tia: destination alternates
            default:   sa = (uint16_t)(src + (i & 1)); da = (uint16_t)(dst + i); break;    // tai: source alternates
            }
            int rd = pce_readable(sa);
            uint8_t v = rd ? dp_pce_peek(sa) : 0;
            if (rd && w->obs->on_read) w->obs->on_read(w->user, sa, v);
            if (w->obs->on_write && !pce_cd_bus_write(w, &c, da)) w->obs->on_write(w->user, da, v);
        }
        return;
    }
    uint16_t ea; int wr;
    if (!pce_ea(pc, op, &ea, &wr)) return;
    if (wr) {
        uint8_t v = op == 0x9C || op == 0x9E || op == 0x64 || op == 0x74 ? 0 :
                    (op == 0x84 || op == 0x94 || op == 0x8C) ? c.y :
                    (op == 0x86 || op == 0x96 || op == 0x8E) ? c.x : c.a;
        if (w->obs->on_write && !pce_cd_bus_write(w, &c, ea)) w->obs->on_write(w->user, ea, v);
    } else if (w->obs->on_read) {
        if (pce_readable(ea)) w->obs->on_read(w->user, ea, dp_pce_peek(ea));
    }
}

static void pce_trace_fn(void *user, uint16_t pc, uint8_t op) {
    PceWrap *w = user;
    if (w->obs) pce_data_access(w, pc, op);
    if (w->obs && w->obs->on_step) w->obs->on_step(w->user, pc, op, 0);
}
static void pce_hle_rom_read(void *user, uint32_t source, uint16_t addr) {
    PceWrap *w = user;
    if (w->obs->on_read && source < dp_pce_rom_size())
        w->obs->on_read(w->user, addr, dp_pce_rom()[source]);
}

static void pce_hle_io_read(void *user, uint16_t reg, uint8_t value) {
    PceWrap *w = user;
    if (w->obs->on_read) w->obs->on_read(w->user, reg, value);
}

static void pce_hle_io_write(void *user, uint16_t reg, uint8_t value) {
    PceWrap *w = user;
    if (w->obs->on_write) w->obs->on_write(w->user, reg, value);
}

static void pce_observe(DpMachine *m, const DpObservers *o, void *user) {
    PceWrap *w = m->impl;
    pce_ensure(m);
    w->obs = o; w->user = user;
    dp_pce_trace(o ? pce_trace_fn : NULL, w);
    if (w->cd) {
        DpPceObserver bridge = { .user = w, .rom_read = pce_hle_rom_read,
            .io_read = pce_hle_io_read, .io_write = pce_hle_io_write, .hle_only = 1 };
        dp_pce_observe(o ? &bridge : NULL);
    }
}

static void pce_close(DpMachine *m) {
    PceWrap *w = m->impl;
    if (w->inited || w->cd) dp_pce_close();
    free(m->impl);
    free(m);
}

// wraps the live runtime singleton (dp_pce_init already done, or call it first)
static uint32_t pce_pc(DpMachine *m) { pce_ensure(m); return dp_pce_cpu().pc; }
static void pce_set_pc(DpMachine *m, uint32_t pc) { pce_ensure(m); dp_pce_set_pc((uint16_t)pc); }

// register seeds (music rips): the HuC6280 A register and stack pointer are
// directly writable (a == 0xFF / sp == 0xFFFF leave the register untouched)
static int pce_seed_regs(DpMachine *m, uint8_t a, uint16_t sp) {
    pce_ensure(m);
    if (a != 0xFF) dp_pce_set_a(a);
    if (sp != 0xFFFF) dp_pce_set_sp((uint8_t)sp);
    return 1;
}
// C3: the concrete HuC6280 registers and MPR bank windows (every byte known)
static int pce_get_regs(DpMachine *m, DpRegState *out) {
    pce_ensure(m);
    DpPceCpu c = dp_pce_cpu();
    dp_regstate_clear(out);
    out->v[DP_HUCR_A] = c.a; out->v[DP_HUCR_X] = c.x; out->v[DP_HUCR_Y] = c.y; out->v[DP_HUCR_S] = c.s;
    for (unsigned i = 0; i < 8; i++) out->v[DP_HUCR_MPR0 + i] = c.mpr[i];
    for (unsigned i = 0; i < 4; i++) out->known[i] = 1;
    for (unsigned i = DP_HUCR_MPR0; i <= DP_HUCR_MPR7; i++) out->known[i] = 1;
    return 1;
}
// per-bank seeding: the $4000-$7FFF window shows 16 KiB block `bank`
static int pce_bank_view(DpMachine *m, unsigned bank) {
    pce_ensure(m);
    return bank ? dp_pce_bank16(bank) : 0;
}
// the closure's tam simulation (C3/fix_pce_tam): the MPRs the mask selects take A
static int pce_map_sel_write(DpMachine *m, uint32_t sel, uint8_t val) {
    pce_ensure(m);
    if (!sel || sel > 0xFF) return 0;
    dp_pce_set_mpr_mask(sel, val);
    return 1;
}
// nonsense cut (audit E2): the HuC6280 stack lives in work RAM $2000-$3FFF
// (MPR1) — an SP below that pops the hardware I/O page; a stack an MPR2+ page
// maps into RAM is legal, so only the low bound cuts
static int pce_cut_pc(DpMachine *m, uint32_t pc) {
    if (!((PceWrap *)m->impl)->cd) return pc < 0x2000u;
    uint8_t page = dp_pce_mpr((pc & 0xFFFF) >> 13);
    return !(page == 0 || (page >= 0x68 && page <= 0x87) || (page >= 0xF8 && page <= 0xFB));
}   // nonsense cut (audit E2): the MPR0 hardware I/O page never holds code
// shared DP_DEST_* knowledge, in the hardware page only: the VDC data port writes graphics memory while its VRAM
// register is selected (sprites when it points into the sprite table), the VCE holds the palette, the PSG the notes
// and, through $0806, the waveforms and the direct samples
static uint8_t pce_data_dest(DpMachine *m, uint32_t a) {
    (void)m;
    if (dp_pce_mpr(a >> 13) != 0xFF) return DP_DEST_NONE;
    const uint32_t b = a & 0x1FFF;
    if (b < 0x0400) return !(b & 2) ? DP_DEST_NONE : (uint8_t)dp_pce_vram_dest();
    if (b < 0x0800) return (b & 6) == 4 ? DP_DEST_CRAM : DP_DEST_NONE;
    if (b < 0x0C00) return (b & 15) == 6 ? DP_DEST_SAMPLE : (b & 15) <= 9 ? DP_DEST_MUSIC : DP_DEST_NONE;
    return DP_DEST_NONE;
}

// the HuC6280 mirrors RAM into MPR-mapped windows (no fixed echo page): no pc cut

// technique 2 (interrupts): where the CPU unmasks (CLI, PLP, RTI, or a write to the interrupt
// mask $1402) one alternative per source (1 = VDC, 2 = timer) is forked with that source raised,
// as the old PCE engine's fork_irq
static int pce_event_probe(void *user, DpMachine *m, uint32_t pc, const uint8_t *bytes, unsigned k, uint8_t *save) {
    (void)user;
    // the old engine's pad forks: an abs read of the pad ports ($1000-$13FF of the hardware
    // page 0xFF, as the bridge routes them) holds one button per alternative from here on
    // (every mask with --pad-full, as the NES probe)
    if ((((PceWrap *)m->impl)->cd && bytes[0] == 0x20 && bytes[1] == 0x63 && bytes[2] == 0xE0 && dp_pce_cpu().mpr[7] == 0) ||
        ((bytes[0] == 0xAD || bytes[0] == 0xBD || bytes[0] == 0xB9 || bytes[0] == 0xBC || bytes[0] == 0xAE) &&   // lda/ldy/ldx abs[,x/y] — stores excluded
        ((bytes[2] << 8) | bytes[1]) >= 0x1000 && ((bytes[2] << 8) | bytes[1]) <= 0x13FF &&
        dp_pce_cpu().mpr[((bytes[2] << 8) | bytes[1]) >> 13] == 0xFF)) {
        static const uint32_t pads[] = { DP_IN_B1, DP_IN_B2, DP_IN_START, DP_IN_UP, DP_IN_RIGHT, DP_IN_DOWN, DP_IN_LEFT, DP_IN_SELECT };
        unsigned n = m->pad_full ? dp_pad_count(m->input_bits) : (unsigned)(sizeof pads / sizeof *pads);
        if (getenv("DP_PAD_DEBUG")) fprintf(stderr, "PADDBG k=%u n=%u pad_full=%u bits=%x\n", k, n, m->pad_full, m->input_bits);
        if (k >= n) return 0;
        uint8_t *tmp = dp_mach_snapshot(m);
        if (!tmp) return 0;
        m->set_input(m, m->pad_full ? dp_pad_subset(m->input_bits, k) : pads[k]);
        m->save(m, save);
        dp_mach_snapshot_restore(m, tmp);
        return 1;
    }
    // `lda $0000..$03FF` of the VDC status register (I/O page mapped at MPR0): one state per status value,
    // the instruction runs on the live machine, A is overwritten, the state is saved, the live state restored
    if (bytes[0] == 0xAD && ((bytes[2] << 8) | bytes[1]) < 0x0400 && !(bytes[1] & 3)) {
        static const uint8_t vdc[] = {0x00, 0x20, 0x04, 0x40, 0x24};   // idle, vblank, raster, busy, vblank+raster
        if (k >= sizeof vdc) return 0;
        uint8_t *tmp = dp_mach_snapshot(m);
        if (!tmp) return 0;
        m->run(m);
        dp_pce_set_a(vdc[k]);
        m->save(m, save);
        dp_mach_snapshot_restore(m, tmp);
        return 1;
    }
    if (k >= (dp_pce_cd_irq_enabled() ? 3u : 2u)) return 0;
    int unmask = bytes[0] == 0x58 || bytes[0] == 0x28 || bytes[0] == 0x40;
    if (!unmask && (bytes[0] == 0x8D || bytes[0] == 0x9C) && (((bytes[2] << 8) | bytes[1]) & 0x1FFF) == 0x1402) unmask = 1;
    if (!unmask) return 0;
    uint8_t *tmp = dp_mach_snapshot(m);
    if (!tmp) return 0;
    dp_pce_raise((int)k + 1);
    m->save(m, save);
    dp_mach_snapshot_restore(m, tmp);
    return 1;
}
// techniques 9 / IRQ fork: when the next step would dispatch an interrupt, the state where it lands `delay`
// instructions later (the I flag held for those instructions; the latch stays raised)
static int pce_irq_alt(void *user, DpMachine *m, unsigned delay, uint8_t *save) {
    (void)user;
    pce_ensure(m);
    if (!dp_pce_irq_due()) return 0;
    uint8_t *tmp = dp_mach_snapshot(m);
    if (!tmp) return 0;
    uint8_t p0 = dp_pce_cpu().p;
    dp_pce_set_flags((uint8_t)(p0 | 0x04));
    int ok = 1;
    for (unsigned i = 0; i < delay && ok; i++) ok = m->run(m);
    if (ok) {
        dp_pce_set_flags((uint8_t)((dp_pce_cpu().p & ~0x04) | (p0 & 0x04)));
        m->save(m, save);
    }
    dp_mach_snapshot_restore(m, tmp);
    return ok;
}
const DpPlatformHooks *dp_machine_pce_hooks(void) {
    static const DpPlatformHooks h = { .event_probe = pce_event_probe, .irq_alt = pce_irq_alt };
    return &h;
}

static int pce_attach(DpMachine *m) {
    pce_ensure(m);
    PceWrap *w = m->impl;
    return !w->img || w->inited;
}
static DpMachine *pce_clone(DpMachine *m, unsigned worker) {
    (void)worker;
    PceWrap *o = m->impl, *w = calloc(1, sizeof *w);
    DpMachine *c = calloc(1, sizeof *c);
    if (!w || !c || !o->src) { free(w); free(c); return NULL; }
    *c = *m;
    w->img = o->src;
    w->cd = o->cd;
    w->arcade = o->arcade;
    w->img_size = o->src_size;
    c->impl = w;
    c->attach = pce_attach;
    return c;
}
void dp_machine_pce_arcade(DpMachine *m) { ((PceWrap *)m->impl)->arcade = 1; }

void dp_machine_pce_source(DpMachine *m, const uint8_t *data, size_t size) {
    PceWrap *w = m->impl;
    w->src = data; w->src_size = size;
    w->cd = dp_pce_is_cd(data, size);
    if (w->cd) {
        m->cut_sp = NULL; // The HuC6280 stack address is always $2100 plus S.
        m->bank_view = NULL; // A physical CD offset is not an MPR bank.
        m->ctx_reg_hash = NULL; // WRAM-only projection would merge distinct overlays.
    }
    m->clone = pce_clone;
}

// ctx_components: the HuC6280 state a section can depend on (the MPR bank registers are the mapper) and the RAM pages
static const DpCtxComp pce_ctx[] = {
    { "a", DP_CC_REG, 0, 1 }, { "x", DP_CC_REG, 1, 1 }, { "y", DP_CC_REG, 2, 1 }, { "sp", DP_CC_REG, 3, 1 }, { "p", DP_CC_REG, 4, 1 }, { "mpr0", DP_CC_REG, 5, 1 }, { "mpr1", DP_CC_REG, 6, 1 }, { "mpr2", DP_CC_REG, 7, 1 }, { "mpr3", DP_CC_REG, 8, 1 }, { "mpr4", DP_CC_REG, 9, 1 }, { "mpr5", DP_CC_REG, 10, 1 }, { "mpr6", DP_CC_REG, 11, 1 }, { "mpr7", DP_CC_REG, 12, 1 },
    { "ram", DP_CC_PAGES, -1, 0x2000 }, { "vram", DP_CC_PAGES, -1, 0x10000 },
};
static int pce_ctx_components(DpMachine *m, const DpCtxComp **out) {
    (void)m;
    *out = pce_ctx;
    return (int)(sizeof pce_ctx / sizeof *pce_ctx);
}

static unsigned pce_domains(DpMachine *m, DpDomain *out, unsigned max) {
    unsigned n = 0; const uint8_t *d; uint32_t l; const char *nm; (void)m;
    while (n < max && (nm = dp_pce_domain(n, &d, &l))) { out[n].name = nm; out[n].data = d; out[n].len = l; n++; }
    return n;
}

DpMachine *dp_machine_pce(void) {
    PceWrap *w = calloc(1, sizeof *w);
    DpMachine *m = calloc(1, sizeof *m);
    if (!w || !m) { free(w); free(m); return NULL; }
    m->name = "pce";
    m->input_bits = 0xFF;   // up down left right I II Start Select (the pad probes)
    m->domains = pce_domains;
    m->work_ram_base = 0x2000u; m->work_ram_len = 0x2000u;
    m->impl = w;             // the huc6280 DpIsa wrapper is not extracted yet
    m->state_bytes = pce_state_bytes;
    m->save = pce_save;
    m->state_hash = pce_state_hash;
    m->load = pce_load;
    m->fetch_n = pce_fetch_n; m->fetch = pce_fetch;
    m->poke = pce_poke;
    m->rom_index = pce_rom_index;
    m->linear = 1; m->code_base = 0xE000; m->bank_window = 0x4000u; m->page_shift = 13;   // B8: each 8 KiB page is scanned at the MPR window the kernel journaled it executing at
    m->cov_windows = 1; m->cov_context = pce_cov_context; m->cov_ctx_digits = 16;
    m->run = pce_run;
    m->observe = pce_observe;
    m->close = pce_close;
    m->isa = dp_isa_huc6280();
    m->cut_pc = pce_cut_pc;
    m->ctx_components = pce_ctx_components;
    m->ctx_reg_hash = pce_ctx_reg_hash;
    m->get_regs = pce_get_regs;
    m->pc = pce_pc;
    m->set_pc = pce_set_pc;
    m->seed_regs = pce_seed_regs;
    m->bank_view = pce_bank_view;
    m->map_sel_write = pce_map_sel_write;
    m->cut_sp = pce_cut_sp;
    m->data_dest = pce_data_dest;
    m->frame = pce_frame;
    m->watch = pce_watch; m->render = pce_render;
    m->plat = dp_pce_platform();
    m->set_input = pce_set_input;
    m->frame_ns = 16715000;
    return m;
}
