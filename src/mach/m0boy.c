/* m0boy machine host: context registry, hook dispatch, state images.
 * The generated instances file (cmake) owns the prefixed symbols: its
 * forwarders observe through dp_gbl_hook_* and then call the real runtime
 * symbol of that instance. */
#include "m0boy.h"
#include "gbl_cart.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static DpMach *mach_at[DP_GBL_VARIANTS][DP_GBL_MACHINES];

int dp_mach_pick_variant(const uint8_t *header) {
    unsigned mbc;
    uint32_t eram;
    if (!gbl_cart_shape(header, &mbc, &eram)) return -1;
    for (int v = 0; v < DP_GBL_VARIANTS; v++)
        if (dp_gbl_variant_mbc[v] == mbc && dp_gbl_variant_eram[v] == eram) return v;
    return -1;
}

// Mappers the machine does not implement but whose ROM banking a compiled variant reproduces closely
// enough to explore the ROM: the cartridge-specific extras (IR, camera sensor, RTC-like registers) are
// not modelled.  NULL when the mapper is exact or unsupported.
const char *dp_mach_mapper_note(const uint8_t *header) {
    switch (header[0x147]) {
    case 0x20: return "MBC6 explored as MBC5 (flash and second bank window not modelled)";
    case 0x22: return "MBC7 explored as MBC5 (accelerometer and EEPROM not modelled)";
    case 0xFC: return "Pocket Camera explored as MBC5 (sensor and camera registers not modelled)";
    case 0xFE: return "HuC3 explored as MBC5 (clock, speaker and IR not modelled)";
    case 0xFF: return "HuC1 explored as MBC1 (infrared port not modelled)";
    }
    return NULL;
}

DpMach *dp_mach_open(int vi, int ii) {
    if (vi < 0 || vi >= DP_GBL_VARIANTS || ii < 0 || ii >= DP_GBL_MACHINES) return NULL;
    if (mach_at[vi][ii]) return mach_at[vi][ii];
    DpMach *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    m->api = dp_gbl_inst[vi][ii];
    m->vi = vi;
    m->ii = ii;
    m->api->interp_only[0] = 1; /* the whole ROM goes through the interpreter */
    mach_at[vi][ii] = m;
    return m;
}

DpMach *dp_mach_open_exclusive(int vi, int ii) {
    if (vi < 0 || vi >= DP_GBL_VARIANTS || ii < 0 || ii >= DP_GBL_MACHINES) return NULL;
    if (mach_at[vi][ii]) return NULL; // the slot is taken (sessions, preview)
    return dp_mach_open(vi, ii);
}

void dp_mach_attach(DpMach *m, void *owner,
                    void (*on_step)(DpMach *, uint16_t, uint8_t, int),
                    void (*on_read)(DpMach *, uint16_t, uint8_t),
                    void (*on_write)(DpMach *, uint16_t, uint8_t),
                    void (*on_vblank)(DpMach *)) {
    m->owner = owner;
    m->on_step = on_step;
    m->on_read = on_read;
    m->on_write = on_write;
    m->on_copy = NULL;
    m->on_vblank = on_vblank;
}

void dp_mach_close(DpMach *m) {
    if (!m) return;
    mach_at[m->vi][m->ii] = NULL;
    free(m);
}

void dp_mach_set_rom(DpMach *m, const uint8_t *rom, uint32_t size) {
    if (size > m->api->rom_max) size = m->api->rom_max; // the caller checked
    memcpy(m->api->rom, rom, size);
    m->cart_rom = rom;
    *m->api->rtc_present = size > 0x147 && (rom[0x147] == 0x0f || rom[0x147] == 0x10);
    m->cgb_bios_mapped = 0;
    *m->api->rom_banks = gbl_cart_banks(size);
    *m->api->mbc1m = (uint8_t)gbl_cart_is_mbc1m(rom, size);
}

void dp_mach_map_cgb_bios(DpMach *m, int mapped) {
    if (!m->cgb_bios || m->cgb_bios_mapped == mapped) return;
    const uint8_t *image = mapped ? m->cgb_bios : m->cart_rom;
    memcpy(m->api->rom, image, 0x100);
    memcpy(m->api->rom + 0x200, image + 0x200, 0x700);
    m->cgb_bios_mapped = (uint8_t)mapped;
}

void dp_mach_start_cgb_bios(DpMach *m, const uint8_t *bios, uint32_t initial_cycles) {
    m->cgb_bios = bios;
    dp_mach_map_cgb_bios(m, 1);
    gbl_cpu_t *cpu = m->api->gbr;
    cpu->pc = cpu->sp = cpu->bc = cpu->de = cpu->hl = 0;
    cpu->a = cpu->nf = cpu->hf = cpu->cf = 0;
    cpu->zr = 1;
    m->api->wr(0xff04, 0);
    cpu->cyc += initial_cycles;
    m->api->wr(0xff40, 0);
    m->api->io[0x0f] = 0;
}

/* The boot ROM HLE of the instance (gbl_boot_hle.h), on a machine at power-on
 * with its cartridge loaded: 0 = hand-off reached, 1 = locked, < 0 = the variant
 * is not run by this build.  Same variant numbering as GblBootVariant. */
int dp_gb_boot_hle(DpMach *m, int variant, uint32_t lock_frame) {
    if (variant < 0 || variant >= GBL_BOOT_COUNT || !m->api->boot_hle) return -1;
    m->booting = 1;
    GblBootInput in; memset(&in, 0, sizeof in);
    in.lock_frame = lock_frame;
    int rc = m->api->boot_hle(variant, &in, NULL);
    m->booting = 0;
    m->last_instrs = *m->api->interp_instrs;
    if (rc < 0) return rc;
    m->cgb_bios_mapped = 0;
    return rc;
}

static void restart(DpMach *m) {
    m->last_instrs = 0;
    m->stalls = 0;
    dp_mach_map_cgb_bios(m, 0);
}

void dp_mach_reset(DpMach *m) {
    restart(m);
    m->api->reset();
}

void dp_mach_power_on(DpMach *m) {
    restart(m);
    m->api->power_on();
}

void dp_mach_skip_boot(DpMach *m) {
    dp_mach_power_on(m);
    m->api->skip_boot();
}

int dp_mach_run(DpMach *m) {
    m->cut = DP_CUT_NONE;
    m->in_vblank = 0;
    if (setjmp(m->jmp)) return m->cut;
    m->api->run(); /* never returns; hooks longjmp */
    return DP_CUT_NONE;
}

void dp_mach_cut(DpMach *m, int reason) {
    /* The vblank event fires inside the PPU sync of a register read, i.e. in the
     * middle of an instruction (gbr.pc already past the opcode).  A slice end
     * cut right there would resume on the operand byte (ldh a,[$41] -> ld b,c):
     * defer it to the next instruction start, where pc is exact.  QUIT and the
     * dead-halt watchdog stay immediate (nothing executes in a dead halt). */
    if (m->in_vblank && reason == DP_CUT_SEGEND) {
        m->cut_pending = reason;
        return;
    }
    m->cut = reason;
    m->cut_pending = 0;
    longjmp(m->jmp, 1);
}

/* gbl_state_io streams the state in a fixed order; a plain cursor buffer is
 * the whole transport.  A load rebuilds the derived page maps, so execution
 * simply continues from the image's gbr.pc - no restart dance needed here. */
typedef struct { uint8_t *buf; uint32_t pos, cap; } DpStIo;

static void st_save(void *data, uint32_t bytes, void *ctx) {
    DpStIo *io = ctx;
    if (io->pos + bytes <= io->cap) memcpy(io->buf + io->pos, data, bytes);
    io->pos += bytes;
}

static void st_load(void *data, uint32_t bytes, void *ctx) {
    DpStIo *io = ctx;
    if (io->pos + bytes <= io->cap) memcpy(data, io->buf + io->pos, bytes);
    io->pos += bytes;
}

uint32_t dp_mach_state_bytes(DpMach *m) { return m->api->state_bytes(); }

void dp_mach_save(DpMach *m, uint8_t *buf) {
    DpStIo io = {buf, 0, dp_mach_state_bytes(m)};
    m->api->state_io(st_save, &io, 0);
}

void dp_mach_load(DpMach *m, const uint8_t *buf) {
    DpStIo io = {(uint8_t *)buf, 0, dp_mach_state_bytes(m)};
    m->api->state_io(st_load, &io, 1);
}

uint8_t dp_mach_op(DpMach *m, uint16_t pc) {
    const uint8_t *page = m->api->rmap[pc >> 12];
    return page ? page[pc] : 0xFF;
}

/* ---- hooks --------------------------------------------------------------- */

void dp_gbl_hook_coverage(int v, int i, uint16_t bank, uint16_t addr, int entry) {
    (void)v;
    (void)i;
    (void)bank;
    (void)addr;
    (void)entry; /* exec marking happens in the engine's on_step */
}

int dp_dbg_trace;
FILE *dp_dbg_trace_f;
static FILE *dp_instr_f;
static int instr_init_win;
void dp_gbl_hook_trace(int v, int i, uint16_t pc) {
    DpMach *m = mach_at[v][i];
    if (!m) return;
    if (m->cut_pending) dp_mach_cut(m, m->cut_pending); /* instruction boundary: pc is exact */
    if (dp_dbg_trace && dp_dbg_trace_f) { // desync diagnostics: one frame's pc sequence
        const gbl_cpu_t *c = m->api->gbr;
        fprintf(dp_dbg_trace_f, "%d.%d %04x %02x %04x %04x %04x %04x cyc=%u ime=%u if=%02x s=%02x%02x%02x%02x\n", v, i, pc, c->a, c->bc, c->de, c->hl, c->sp, (unsigned)c->cyc, c->ime, m->api->io ? m->api->io[0x0F] : 0, m->api->eram[0x8f7], m->api->eram[0x8f8], m->api->eram[0x8f9], m->api->eram[0x8fa]);
    }
    /* The stepping observer may cut before this instruction executes. */
    /* Match the CPU bus even when the fast page is unmapped (HRAM/VRAM)
     * or an OAM DMA changes the value fetched from an otherwise mapped page. */
    if (m->on_step) m->on_step(m, pc, m->api->rd(pc), 0);
    // DEEPEEL_TAS_INSTR=<file>: one "<cycle> <pc> <a> <f> <bc> <de> <hl> <sp> <ime>"
    // per executed instruction, the same columns tools/gbhawk_ref --instr writes
    {
        static int instr_init; // getenv once, not on every instruction
        if (!instr_init) {
            instr_init = 1;
            const char *p = getenv("DEEPEEL_TAS_INSTR");
            if (p) dp_instr_f = fopen(p, "w");
        }
        static uint32_t win_lo, win_hi = 0xFFFFFFFFu; // DEEPEEL_TAS_INSTR_WIN=lo-hi (cycles): trace only that window
        if (!instr_init_win) {
            instr_init_win = 1;
            const char *w = getenv("DEEPEEL_TAS_INSTR_WIN");
            if (w) sscanf(w, "%u-%u", &win_lo, &win_hi);
        }
        if (dp_instr_f && (uint32_t)(m->api->gbr->cyc - win_lo) <= win_hi - win_lo) {
            const gbl_cpu_t *c = m->api->gbr;
            uint8_t f = (uint8_t)((c->zr == 0 ? 0x80 : 0) | (c->nf ? 0x40 : 0) | (c->hf ? 0x20 : 0) | (c->cf ? 0x10 : 0));
            fprintf(dp_instr_f, "%u %04x %02x %02x %04x %04x %04x %04x %u\n", (unsigned)c->cyc, pc, c->a, f, c->bc, c->de, c->hl, c->sp, c->ime);
            if (getenv("DEEPEEL_TAS_INSTR_IF")) fprintf(dp_instr_f, "#IF=%02x IE=%02x LY=%02x\n", m->api->io[0x0F], m->api->ie ? *m->api->ie : 0, m->api->io[0x44]);
        }
    }
}

uint8_t dp_gbl_hook_read(int v, int i, uint16_t a, uint8_t val) {
    DpMach *m = mach_at[v][i];
    if (m && m->probe_enabled && m->probe_address == a) {
        m->probe_hit = 1;
        val = m->probe_value;
    }
    static long watchr = -2;
    if (watchr == -2) {
        const char *e = getenv("DEEPEEL_DEBUG_WATCHR"); // desync diagnostics
        watchr = e ? strtol(e, NULL, 16) : -1;
    }
    if (m && watchr == a) fprintf(stderr, "R v=%u a=%04x val=%02x pc=%04x cyc=%u\n",
        (unsigned)*m->api->frame, a, val, m->api->gbr->pc, (unsigned)m->api->gbr->cyc);
    if (m && m->on_read) m->on_read(m, a, val);
    return val;
}

void dp_gbl_hook_write(int v, int i, uint16_t a, uint8_t val) {
    DpMach *m = mach_at[v][i];
    if (m && a == 0xff50 && val) dp_mach_map_cgb_bios(m, 0);
    static long watchw = -2;
    if (watchw == -2) {
        const char *e = getenv("DEEPEEL_DEBUG_WATCHW"); // desync diagnostics
        watchw = e ? strtol(e, NULL, 16) : -1;
    }
    static long wlo = -2, whi = -1;
    if (wlo == -2) {
        const char *e = getenv("DEEPEEL_DEBUG_WATCHWR"); // "lo-hi" hex range, desync diagnostics
        wlo = -1;
        if (e && sscanf(e, "%lx-%lx", &wlo, &whi) != 2) wlo = -1;
    }
    if (m && (watchw == a || (wlo >= 0 && a >= wlo && a <= whi))) {
        const gbl_cpu_t *c = m->api->gbr;
        fprintf(stderr, "W v=%u a=%04x val=%02x pc=%04x af=%02x bc=%04x de=%04x hl=%04x sp=%04x bank=%u\n",
                (unsigned)*m->api->frame, a, val, c->pc, c->a, c->bc, c->de, c->hl, c->sp, c->rom_bank);
    }
    if (m && m->on_write) m->on_write(m, a, val);
}

void dp_gbl_hook_dma(int v, int i, uint16_t src, uint16_t dst, uint16_t len, unsigned channel) {
    DpMach *m = mach_at[v][i];
    if (m && m->on_copy) m->on_copy(m, src, dst, len, channel);
}

uint16_t *dp_gbl_hook_line_begin(int v, int i, uint8_t ly) {
    DpMach *m = mach_at[v][i];
    if (!m || !m->render || ly >= 144) return NULL;
    return m->line;
}

void dp_gbl_hook_line_end(int v, int i, uint8_t ly) {
    DpMach *m = mach_at[v][i];
    if (!m || !m->render) return;
    if (ly < 144) {
        for (int x = 0; x < 160; x++) { m->screen[ly][x] = (uint8_t)m->line[x]; m->screen16[ly][x] = m->line[x]; }
        m->lines++;
    }
}

void dp_gbl_hook_vblank(int v, int i) {
    DpMach *m = mach_at[v][i];
    if (!m) return;
    if (dp_dbg_trace && dp_dbg_trace_f) fprintf(dp_dbg_trace_f, "VBLANK pc=%04x cyc=%u\n", m->api->gbr->pc, (unsigned)m->api->gbr->cyc);
    uint32_t instrs = *m->api->interp_instrs;
    if (instrs == m->last_instrs && !m->booting) {
        /* a frame without a single interpreted instruction: halted with
         * nothing left that can wake it */
        if (++m->stalls >= 8) {
            m->stalls = 0;
            dp_mach_cut(m, DP_CUT_HALT);
            return;
        }
    } else {
        m->last_instrs = instrs;
        m->stalls = 0;
    }
    {   // DEEPEEL_KDUMP=<file>: per-vblank state line, the same in both engines (timing comparison)
        static FILE *f; static int init; static unsigned n;
        if (!init) { init = 1; const char *e = getenv("DEEPEEL_KDUMP"); if (e) f = fopen(e, "w"); }
        if (f) {
            uint64_t h = 1469598103934665603ull;
            for (int k = 0; k < 0x2000; k++) h = (h ^ m->api->wram[k]) * 1099511628211ull;
            fprintf(f, "%u %016llx pc=%04x ime=%u if=%02x LY=%02x\n", n++, (unsigned long long)h, m->api->gbr->pc, m->api->gbr->ime, m->api->io[0x0F], m->api->io[0x44]);
            fflush(f);
            const char *w = getenv("DEEPEEL_KWRAM");   // <n>:<file>: WRAM at vblank n
            if (w && (unsigned)atoi(w) == n - 1) { const char *c = strchr(w, ':'); FILE *g = c ? fopen(c + 1, "wb") : NULL; if (g) { fwrite(m->api->wram, 1, 0x2000, g); fclose(g); } }
        }
    }
    m->in_vblank = 1;
    if (m->on_vblank) m->on_vblank(m);
    m->in_vblank = 0;
    if (dp_dbg_trace && dp_dbg_trace_f) fprintf(dp_dbg_trace_f, "VBLANK-END pc=%04x\n", m->api->gbr->pc);
}

void dp_gbl_hook_safe(int v, int i) {
    DpMach *m = mach_at[v][i];
    /* The Gambatte HALT wait has saved its continuation and settled due events. */
    if (m && *m->api->sync_vba_off_clock == 4)
        dp_mach_cut(m, DP_CUT_FRAME);
}

/* Savestate-anchored BK2 movies: load the gambatte newstate the movie's frame
 * 0 applies to (gbl.h gbl_bizstate_load), on a machine at power-on with its
 * cartridge loaded.  0 on success, nonzero on a clean refusal. */
int dp_gbl_bizstate(DpMach *m, const uint8_t *st, uint32_t n) {
    if (!m->api->bizstate_load) return -1;
    int rc = (int)m->api->bizstate_load(st, n);
    if (!rc) { m->last_instrs = *m->api->interp_instrs; m->cgb_bios_mapped = 0; }
    return rc;
}
