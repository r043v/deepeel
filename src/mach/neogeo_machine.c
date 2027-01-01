#include "neogeo_internal.h"
#include "dsy4/domain_map.h"
#include "neogeo_rom.h"
#include "neogeo_bios_hle.h"
#include "../core/coverage.h"
#include "../core/machine.h"
#include "../explore/core.h"
#include "../explore/core_internal.h"
#include "../explore/static_walk.h"

#define R(lo, hi, name, category, rw, impl) {lo, hi, name, category, rw, DP_IMPL_MODELLED | (impl)}
static const DpIoReg regs[] = {
    R(0x2ffff0, 0x2fffff, "P_BANK", "mapper", 2, DP_IMPL_BANK_LO),
    R(0x300000, 0x300001, "P1_WATCHDOG", "input", 3, 0),
    R(0x300080, 0x300081, "TEST", "input", 1, 0),
    R(0x320000, 0x320001, "SOUND_RTC_COIN", "sound", 3, DP_IMPL_EVENT),
    R(0x340000, 0x340001, "P2", "input", 1, 0),
    R(0x380000, 0x380001, "STATUS_A", "input", 1, 0),
    R(0x380010, 0x380011, "OUTPUT_LATCH", "sys", 2, 0),
    R(0x380020, 0x380021, "SLOT", "sys", 2, 0),
    R(0x380030, 0x380031, "LED_LATCH", "sys", 2, 0),
    R(0x380040, 0x380041, "LED_DATA", "sys", 2, 0),
    R(0x380050, 0x380051, "RTC", "serial", 2, DP_IMPL_EVENT),
    R(0x380060, 0x380067, "COIN_COUNTER_LOCKOUT", "sys", 2, 0),
    R(0x3a0000, 0x3a001f, "SYSTEM_LATCH", "sys", 2, DP_IMPL_WINDOW),
    R(0x3c0000, 0x3c0001, "LSPC_ADDR", "video", 3, 0),
    R(0x3c0002, 0x3c0003, "LSPC_DATA", "video", 3, 0),
    R(0x3c0004, 0x3c0005, "LSPC_MOD", "video", 3, 0),
    R(0x3c0006, 0x3c0007, "LSPC_MODE", "video", 3, DP_IMPL_EVENT),
    R(0x3c0008, 0x3c000b, "LSPC_TIMER", "timer", 2, DP_IMPL_EVENT),
    R(0x3c000c, 0x3c000d, "LSPC_IRQ_ACK", "interrupt", 2, DP_IMPL_IRQ),
    R(0x400000, 0x401fff, "PALETTE", "video", 3, DP_IMPL_WINDOW),
    R(NG_DP_PORT, NG_DP_PORT, "Z80_COMMAND", "sound", 3, 0),
    R(NG_DP_PORT + 4, NG_DP_PORT + 7, "YM2610", "sound", 3, DP_IMPL_EVENT),
    R(NG_DP_PORT + 8, NG_DP_PORT + 11, "Z80_BANK_NMI_ON", "mapper", 3, DP_IMPL_BANK_LO),
    R(NG_DP_PORT + 12, NG_DP_PORT + 12, "Z80_REPLY", "sound", 2, 0),
    R(NG_DP_PORT + 0x18, NG_DP_PORT + 0x18, "Z80_NMI_OFF", "interrupt", 2, DP_IMPL_IRQ)
};
#undef R

static uint32_t bus_address(DpNeoGeo *d, uint32_t a)
{
    if (!d->sound_cpu) return a;
    if (a <= 0xffff) return NG_DP_Z80 + a;
    if (a >= NG_DP_MAIN) return a - NG_DP_MAIN;
    return a;
}

static uint32_t io_address(uint32_t a)
{
    if (a >= NG_DP_MAIN) a -= NG_DP_MAIN;
    if (a >= NG_DP_PORT && a < NG_DP_PORT + 0x100) {
        unsigned port = a - NG_DP_PORT;
        if (port != 0x18 && (port & 0x8c) == 8) a = NG_DP_PORT + (port & 0x8f);
    } else if (a >= 0x400000 && a < 0x800000) a = 0x400000 | (a & 0x1fff);
    else switch (a & 0xfe0000) {
    case 0x300000: a &= 0xfe0081; break;
    case 0x320000: case 0x340000: a &= 0xfe0001; break;
    case 0x380000: a &= 0xfe00ff; break;
    case 0x3a0000: a &= 0xfe001f; break;
    case 0x3c0000: a &= 0xfe000f; break;
    }
    return a;
}

static int find_reg(uint32_t a)
{
    a = io_address(a);
    for (unsigned i = 0; i < sizeof regs / sizeof *regs; ++i)
        if (a >= regs[i].lo && a <= regs[i].hi) return (int)i;
    return -1;
}

const DpPlatform *dp_neogeo_platform(void)
{
    static const DpIrq irqs[] = {{2, 0x64, "VBlank"}, {1, 0x68, "raster"}, {0, 0x6c, "power-on"}};
    static const DpPlatform p = {
        .name = "Neo Geo MVS", .io_regs = regs, .io_reg_count = sizeof regs / sizeof *regs,
        .irqs = irqs, .irq_count = sizeof irqs / sizeof *irqs, .find = find_reg
    };
    return &p;
}

static size_t layout(const NgRoms *r, DpNgRegion *regions, uint8_t *image)
{
    const NgRom rom[NG_LO + 1] = {
        [NG_P] = r->p, [NG_BIOS] = r->bios, [NG_M] = r->m, [NG_SM1] = r->sm1,
        [NG_S] = r->s, [NG_SFIX] = r->sfix, [NG_C] = r->c, [NG_V] = r->v, [NG_LO] = r->lo
    };
    uint32_t bank = 0;
    for (unsigned i = 0; i <= NG_LO; ++i) {
        if (!rom[i].size) continue;
        uint32_t base = dp_rom_index(bank, 0);
        if (regions) regions[i] = (DpNgRegion){base, rom[i].size};
        if (image) memcpy(image + base, rom[i].bytes, rom[i].size);
        bank += (rom[i].size + 0x3fff) / 0x4000;
    }
    return dp_rom_index(bank, 0);
}

uint8_t *dp_neogeo_image(const NgRoms *roms, size_t *size)
{
    *size = layout(roms, NULL, NULL);
    uint8_t *image = calloc(*size, 1);
    if (image) layout(roms, NULL, image);
    return image;
}

static int64_t index_of(DpNeoGeo *d, NgDomain domain, uint32_t offset)
{
    const DpNgRegion *r = d->regions + domain;
    return offset < r->size ? (int64_t)r->base + offset : -1;
}

static int64_t rom_index(DpMachine *m, uint32_t a)
{
    DpNeoGeo *d = dp_ng(m);
    a = bus_address(d, a);
    uint32_t off;
    NgDomain region = a >= NG_DP_Z80 && a <= NG_DP_Z80 + 0xffff
        ? ng_sound_rom(d->ng, (uint16_t)a, &off) : ng_main_rom(d->ng, a, &off);
    return region == NG_NONE ? -1 : index_of(d, region, off);
}

static int64_t ram_index(DpMachine *m, uint32_t a)
{
    a = bus_address(dp_ng(m), a);
    if ((a >> 20) == 1) return a & 0xffff;
    if ((a >> 20) == 0xd) return 0x10000 + (a & 0xffff);
    if (a >= NG_DP_Z80 + 0xf800 && a <= NG_DP_Z80 + 0xffff)
        return 0x20000 + (a & 0x7ff);
    return -1;
}

static uint32_t ram_addr(DpMachine *m, uint32_t i)
{
    int sound = dp_ng(m)->sound_cpu;
    uint32_t main_base = sound ? NG_DP_MAIN : 0;
    if (i < 0x10000) return main_base + 0x100000 + i;
    if (i < 0x20000) return main_base + 0xd00000 + i - 0x10000;
    return (sound ? 0 : NG_DP_Z80) + 0xf800 + i - 0x20000;
}

static uint8_t fetch(DpMachine *m, uint32_t a)
{
    DpNeoGeo *d = dp_ng(m);
    a = bus_address(d, a);
    if (a >= NG_DP_Z80 && a <= NG_DP_Z80 + 0xffff) {
        uint32_t off;
        NgDomain domain = ng_sound_rom(d->ng, (uint16_t)a, &off);
        if (domain == NG_NONE) return ng_state(d->ng)->zram[a & 0x7ff];
        const NgRom r = domain == NG_M ? d->roms.m : d->roms.sm1;
        return off < r.size ? r.bytes[off] : 0xff;
    }
    uint16_t word = ng_peek16(d->ng, a & ~1u);
    return (uint8_t)(word >> ((a & 1) ? 0 : 8));
}

// The same bytes as n calls of fetch, one bus word at a time (the static table scans ask millions of times).
static void fetch_n(DpMachine *m, uint32_t a, uint8_t *o, unsigned n)
{
    DpNeoGeo *d = dp_ng(m);
    for (unsigned i = 0; i < n;) {
        const uint32_t x = bus_address(d, a + i);
        if (x >= NG_DP_Z80 && x <= NG_DP_Z80 + 0xffff) { o[i] = fetch(m, a + i); ++i; continue; }
        const uint16_t word = ng_peek16(d->ng, x & ~1u);
        if (!(x & 1)) {
            o[i++] = (uint8_t)(word >> 8);
            if (i < n) o[i++] = (uint8_t)word;
        } else
            o[i++] = (uint8_t)word;
    }
}

static void report_rom(DpNeoGeo *d, NgDomain domain, uint32_t offset, unsigned access)
{
    int64_t i = index_of(d, domain, offset);
    if (i >= 0 && d->obs->on_rom) d->obs->on_rom(d->user, (uint32_t)i, access);
}


/* Debug switches read once: these run on every bus event / CPU step, and getenv()
 * is a linear scan of the environment (it was ~30% of a replay). */
static struct { int init; const char *bios_exit; int entrylog, ent_or_bios, biosog, debug; long watchw; } dbg;
static void dbg_init(void)
{
    dbg.bios_exit = getenv("DP_NG_BIOS_EXIT");
    dbg.entrylog = getenv("DP_NG_ENTRYLOG") != NULL;
    dbg.biosog = getenv("DP_NG_BIOSLOG") != NULL;
    dbg.ent_or_bios = dbg.entrylog || dbg.biosog;
    dbg.debug = getenv("DP_NG_DEBUG") != NULL;
    { const char *w = getenv("DP_NG_WATCHW"); dbg.watchw = w && *w ? strtol(w, NULL, 16) : -1; }
    dbg.init = 1;
}
#define DBG() (dbg.init ? (void)0 : dbg_init())

/* DP_NG_BIOS_EXIT=<stem>: capture the exact cycle and whole-machine state the
 * first time the BIOS hands control to the cartridge ($122).  The file layout
 * is the neogeo_host NGB3 freeze (magic, cycle, frame, frame_phase, NgSnapshot)
 * plus raw wram/sram for a byte diff against a reference.  The HLE hands off at
 * the same vector, so the same hook measures the synthetic boot. */
static void bios_exit_capture(DpNeoGeo *d, const NgEvent *e)
{
    DBG();
    const char *stem = dbg.bios_exit;
    if (!stem || !*stem || d->sound_cpu || d->bios_exit_count >= 8) return;
    if (e->kind != NG_EXEC || e->device != NG_MAIN) return;
    const uint32_t from_pc = d->last_main_pc;
    d->last_main_pc = e->address & 0xffffff;
    if ((e->address & 0xffffff) != 0x122) return;
    const unsigned nth = (unsigned)d->bios_exit_count++;
    const NgState *b = ng_state(d->ng);
    NgMainState st;
    ng_main_state(d->ng, &st);
    fprintf(stderr,
            "NGBIOSEXIT f=%llu cyc=%llu ins=%u pc=%06x sr=%04x usp=%08x "
            "d0=%08x d1=%08x d2=%08x d3=%08x d4=%08x d5=%08x d6=%08x d7=%08x "
            "a0=%08x a1=%08x a2=%08x a3=%08x a4=%08x a5=%08x a6=%08x a7=%08x "
            "bank=%06x sys=%02x phase=%llu from=%06x nth=%u\n",
            (unsigned long long)b->frame, (unsigned long long)b->cycle,
            (unsigned)st.instructions, (unsigned)st.pc, (unsigned)st.sr, (unsigned)st.usp,
            st.d[0], st.d[1], st.d[2], st.d[3], st.d[4], st.d[5], st.d[6], st.d[7],
            st.a[0], st.a[1], st.a[2], st.a[3], st.a[4], st.a[5], st.a[6], st.a[7],
            (unsigned)b->p_bank, (unsigned)b->sys, (unsigned long long)b->frame_phase,
            from_pc, nth);
    NgSnapshot snap;
    ng_save(d->ng, &snap);
    char path[4096];
    snprintf(path, sizeof path, "%s-f%llu.ngb3", stem, (unsigned long long)b->frame);
    FILE *f = fopen(path, "wb");
    if (f) {
        const uint64_t fields[3] = {b->cycle, b->frame, b->frame_phase};
        fwrite("NGB3", 1, 4, f);
        for (unsigned i = 0; i < 3; ++i) {   /* little-endian, as neogeo_host writes it */
            uint8_t le[8];
            for (unsigned k = 0; k < 8; ++k) le[k] = (uint8_t)(fields[i] >> (8 * k));
            fwrite(le, 1, 8, f);
        }
        fwrite(&snap, sizeof snap, 1, f);
        fclose(f);
    }
    snprintf(path, sizeof path, "%s-f%llu.wram", stem, (unsigned long long)b->frame);
    if ((f = fopen(path, "wb"))) { fwrite(b->wram, 1, sizeof b->wram, f); fclose(f); }
    snprintf(path, sizeof path, "%s-f%llu.sram", stem, (unsigned long long)b->frame);
    if ((f = fopen(path, "wb"))) { fwrite(b->sram, 1, sizeof b->sram, f); fclose(f); }
}

static void event(void *user, const NgEvent *e);

/* The core builds no bus event while nothing listens: the callback is installed only for
 * an explorer observer, --dsy-events or a DP_NG_* debug switch (a plain replay is ~2x faster). */
void dp_ng_sync_events(DpNeoGeo *d)
{
    DBG();
    const int need = d->obs || d->raw_events || dbg.bios_exit || dbg.ent_or_bios || dbg.debug;
    ng_observe(d->ng, need ? event : NULL, d);
}

static void event(void *user, const NgEvent *e)
{
    DpNeoGeo *d = user;
    if (d->raw_events) dp_ng_trace(d, e);
    bios_exit_capture(d, e);
    const DpObservers *o = d->obs;
    if (!o) return;
    if (e->kind == NG_EXEC) {
        uint32_t a = e->address;
        if (o->on_step && e->device == (d->sound_cpu ? NG_SOUND : NG_MAIN)) {
            const unsigned shift = d->sound_cpu ? 0 : 8;
            o->on_step(d->user, a, (uint8_t)(e->value >> shift), 0);
        }
        for (unsigned i = 0; i < e->size; ++i) {
            NgDomain domain = e->domain;
            uint32_t offset = e->offset + i;
            if (e->device == NG_SOUND && i)
                domain = ng_sound_rom(d->ng, (uint16_t)(a + i), &offset);
            report_rom(d, domain, offset, i ? DP_ROM_FETCH : DP_ROM_OPCODE);
        }
        return;
    }
    if (e->kind != NG_READ && e->kind != NG_WRITE) return;
    if (e->device == NG_VIDEO) {
        if (e->kind == NG_READ)
            for (unsigned i = 0; i < e->size; ++i)
                report_rom(d, e->domain, e->offset + i, DP_ROM_VRAM);
        return;
    }
    if (e->domain == NG_V) {
        report_rom(d, NG_V, e->offset, DP_ROM_SAMPLE);   // ADPCM: only the sound chip reads it
        return;
    }
    if (e->device == NG_SOUND && e->kind == NG_READ && e->domain == NG_M)
        for (unsigned i = 0; i < e->size; ++i) report_rom(d, NG_M, e->offset + i, DP_ROM_SOUND);
    uint32_t a = e->address;
    if (dbg.watchw >= 0 && e->kind == NG_WRITE && e->device == NG_MAIN) {
        const uint32_t w = (uint32_t)dbg.watchw;
        for (unsigned k = 0; k < e->size; k++)
            if ((a + k) == w || ((a + k) & 0xffffffu) == w || ((a + k) & 0xffffu) == (w & 0xffffu)) {
                NgMainState st; ng_main_state(d->ng, &st);
                const unsigned sh = (e->size - k - 1) * 8;
                fprintf(stderr, "NGWATCHW f=%llu a=%06x+%u v=%02x pc=%06x d0=%08x d1=%08x a0=%08x a1=%08x\n",
                        (unsigned long long)ng_state(d->ng)->frame, a, k, (unsigned)((e->value >> sh) & 0xff), st.pc,
                        st.d[0], st.d[1], st.a[0], st.a[1]);
            }
    }
    if (e->device == NG_SOUND) {
        if (e->domain == NG_ZPORT) a = NG_DP_PORT + (a & 0xff);
        else if (!d->sound_cpu) a += NG_DP_Z80;
    } else if (d->sound_cpu) a += NG_DP_MAIN;
    for (unsigned i = 0; i < e->size; ++i) {
        uint8_t v = (uint8_t)(e->value >> ((e->size - i - 1) * 8));
        if (e->kind == NG_READ && o->on_read) o->on_read(d->user, a + i, v);
        if (e->kind == NG_WRITE && o->on_write) o->on_write(d->user, a + i, v);
    }
}

static void observe(DpMachine *m, const DpObservers *o, void *u)
{
    DpNeoGeo *d = dp_ng(m);
    d->obs = o;
    d->user = u;
    dp_ng_sync_events(d);
    ng_scanout(d->ng, d->picture || d->watch || (o && o->on_rom));
}

static uint32_t state_bytes(DpMachine *m)
{
    (void)m;
    return sizeof(NgSnapshot) + sizeof(((DpNeoGeo *)0)->source);
}

static void save(DpMachine *m, uint8_t *buf)
{
    DpNeoGeo *d = dp_ng(m);
    NgSnapshot snapshot;
    ng_save(d->ng, &snapshot);
    memcpy(buf, &snapshot, sizeof snapshot);
    memcpy(buf + sizeof snapshot, d->source, sizeof d->source);
}

static void load(DpMachine *m, const uint8_t *buf)
{
    DpNeoGeo *d = dp_ng(m);
    NgSnapshot snapshot;
    memcpy(&snapshot, buf, sizeof snapshot);
    ng_load(d->ng, &snapshot);
    memcpy(d->source, buf + sizeof snapshot, sizeof d->source);
}

static uint32_t source_get(DpMachine *m, uint32_t i) { return dp_ng(m)->source[i]; }
static void source_set(DpMachine *m, uint32_t i, uint32_t src) { dp_ng(m)->source[i] = src; }
static int run(DpMachine *m)
{
    DpNeoGeo *d = dp_ng(m);
    int r = d->sound_cpu ? ng_step_sound(d->ng) : ng_step(d->ng);
    DBG();
    if (dbg.ent_or_bios && !d->sound_cpu) {
        static uint64_t lastf = ~0ull;
        const NgState *b = ng_state(d->ng);
        if (b->frame != lastf) {
            lastf = b->frame;
            NgMainState st; ng_main_state(d->ng, &st);
            if (st.pc < 0x100000 || dbg.biosog)
                fprintf(stderr, "NGENTRY f=%llu pc=%06x d0=%x d1=%x fd80=%02x fd81=%02x fdae=%02x fdaf=%02x d34=%02x%02x d1c=%02x\n",
                        (unsigned long long)b->frame, st.pc, st.d[0] & 0xff, st.d[1] & 0xff,
                        b->wram[0xFD80], b->wram[0xFD81], b->wram[0xFDAE], b->wram[0xFDAF],
                        b->sram[0x34], b->sram[0x35], b->sram[0x1C]);
        }
    }
    if (!r && dbg.debug) {
        const z80_t *z = ng_sound_state(d->ng);
        NgMainState c;
        ng_main_state(d->ng, &c);
        fprintf(stderr, "dp_neogeo: run returned 0 frame %llu main pc %06x sr %04x fault %d | z80 pc %04x fault %d halted %d\n",
                (unsigned long long)ng_state(d->ng)->frame, c.pc & 0xffffff, c.sr, c.fault,
                z->pc, z->fault, z->halted);
    }
    return r;
}
static uint64_t frame(DpMachine *m) { return ng_state(dp_ng(m)->ng)->frame; }
static uint32_t pc(DpMachine *m)
{
    DpNeoGeo *d = dp_ng(m);
    if (d->sound_cpu) return ng_sound_state(d->ng)->pc;
    NgMainState c;
    ng_main_state(d->ng, &c);
    return c.pc & 0xffffff;
}
static void set_pc(DpMachine *m, uint32_t a)
{
    DpNeoGeo *d = dp_ng(m);
    if (d->sound_cpu) ng_set_sound_pc(d->ng, (uint16_t)a);
    else ng_set_pc(d->ng, a);
}

// A forced path that left the code: the 68000 runs from the program ROMs, work RAM or the BIOS, and keeps its
// stack in work RAM.  The sound Z80 gets none: its whole address space can hold code or stack.
static int cut_pc(DpMachine *m, uint32_t a) { (void)m; return (a >= 0x300000 && a < 0xc00000) || a >= 0xd00000; }
static int cut_sp(DpMachine *m)
{
    NgMainState c;
    ng_main_state(dp_ng(m)->ng, &c);
    return c.a[7] < 0x100000 || c.a[7] > 0x200000;
}

static int invert(DpMachine *m, int condition)
{
    DpNeoGeo *d = dp_ng(m);
    return d->sound_cpu ? ng_invert_sound_condition(d->ng, condition) : ng_invert_condition(d->ng, condition);
}

static int seed_sound(DpMachine *m, uint8_t a, uint16_t sp)
{
    ng_seed_sound(dp_ng(m)->ng, a, sp);
    return 1;
}
static void poke(DpMachine *m, uint32_t a, uint8_t value)
{
    DpNeoGeo *d = dp_ng(m);
    a = bus_address(d, a);
    if (a >= NG_DP_Z80 + 0xf800 && a <= NG_DP_Z80 + 0xffff)
        ng_state(d->ng)->zram[a & 0x7ff] = value;
    else if (a < NG_DP_PORT) ng_poke(d->ng, a, value);
}

// BIOS soft-DIP settings ($10FD84..$10FD93, one nibble each, set by the Service Mode / the cartridge title): the
// BIOS reads them from RAM and branches on every value, so a read forks over 0..F
static unsigned option_domain(DpMachine *m, uint32_t a, uint8_t *vals, unsigned max)
{
    static const DpOptionRange dom[] = { { 0x10fd84, 0x10fd93, 0, NULL } };
    return dp_option_lookup(dom, 1, bus_address(dp_ng(m), a), vals, max);
}

static uint8_t data_dest(DpMachine *m, uint32_t a)
{
    (void)m;
    a = io_address(a) & ~1u;
    if (a == 0x3c0002) return DP_DEST_VRAM;
    if (a >= 0x400000 && a <= 0x401fff) return DP_DEST_CRAM;
    if ((a >> 20) == 0xd) return DP_DEST_SRAM;
    if (a == 0x320000 || a == NG_DP_PORT + 4 || a == NG_DP_PORT + 6) return DP_DEST_MUSIC;
    return DP_DEST_NONE;
}

static int sound_regs(DpMachine *m, DpRegState *r)
{
    const z80_t *c = ng_sound_state(dp_ng(m)->ng);
    if (c->fault) return 0;
    dp_regstate_clear(r);
    const uint16_t regs[DP_Z80R_NREGS] = {
        [DP_Z80R_BC] = c->bc, [DP_Z80R_DE] = c->de, [DP_Z80R_HL] = c->hl,
        [DP_Z80R_IX] = c->ix, [DP_Z80R_IY] = c->iy, [DP_Z80R_SP] = c->sp,
        [DP_Z80R_A] = c->a, [DP_Z80R_F] = c->f,
        [DP_Z80R_B] = c->b, [DP_Z80R_C] = c->c, [DP_Z80R_D] = c->d, [DP_Z80R_E] = c->e,
        [DP_Z80R_H] = c->h, [DP_Z80R_L] = c->l, [DP_Z80R_BC2] = c->bc2,
        [DP_Z80R_DE2] = c->de2, [DP_Z80R_HL2] = c->hl2, [DP_Z80R_AF2] = c->af2
    };
    for (unsigned i = 0; i < DP_Z80R_NREGS; ++i) {
        r->v[i] = regs[i];
        r->known[i] = i >= DP_Z80R_A && i <= DP_Z80R_L ? 1 : 3;
    }
    return 1;
}

static int get_regs(DpMachine *m, DpRegState *r)
{
    NgMainState c;
    ng_main_state(dp_ng(m)->ng, &c);
    dp_regstate_clear(r);
    for (unsigned i = 0; i < 8; i++) {
        r->v[DP_M68KR_D0 + i] = c.d[i];
        r->v[DP_M68KR_A0 + i] = c.a[i];
    }
    memset(r->known, 15, DP_M68KR_NREGS);
    return !c.fault;
}

static unsigned vector_seeds(DpMachine *m, uint32_t *pcs, unsigned max)
{
    unsigned n = 0;
    for (unsigned i = 1; i < 48 && n < max; ++i) {
        uint32_t a = 0xc00000 + i * 4, p = 0;
        for (unsigned j = 0; j < 4; ++j) p = (p << 8) | fetch(m, a + j);
        if (!(p & 1) && p && rom_index(m, p) >= 0) pcs[n++] = p;
    }
    return n;
}

// The Z80 sound CPU's fixed vectors: reset at $0000, the RST blocks
// $0008..$0038 (IM 1 uses $0038 too) and NMI at $0066.  The handlers live in
// the M1/SM1 sound ROM; those that no run takes are still code roots.
static unsigned sound_vector_seeds(DpMachine *m, uint32_t *pcs, unsigned max)
{
    static const uint16_t fixed[] = { 0x0000, 0x0008, 0x0010, 0x0018, 0x0020, 0x0028, 0x0030, 0x0038, 0x0066 };
    unsigned n = 0;
    for (unsigned i = 0; i < sizeof fixed / sizeof *fixed && n < max; i++) {
        const uint32_t a = fixed[i];
        if (rom_index(m, a) < 0) continue;
        unsigned pad = 1;
        for (unsigned k = 0; k < 8 && pad; k++) {
            const uint8_t b = fetch(m, a + k);
            pad = b == 0x00 || b == 0xff;
        }
        if (pad) continue;
        unsigned dup = 0;
        for (unsigned j = 0; j < n; j++) dup |= pcs[j] == a;
        if (!dup) pcs[n++] = a;
    }
    return n;
}

static uint8_t pad(uint32_t b)
{
    return (uint8_t)((b & 0x3f) | ((b & (DP_IN_C | DP_IN_X)) >> 2));
}
static void input(DpMachine *m, uint32_t bits)
{
    NgInputs *in = &ng_state(dp_ng(m)->ng)->input;
    in->p1 = pad(bits);
    in->p2 = pad(bits >> DP_IN_PORT2);
    in->starts = ((bits & DP_IN_START) ? 1 : 0) | ((bits & (DP_IN_START << DP_IN_PORT2)) ? 4 : 0);
    in->coins = ((bits & NG_DP_COIN1) ? 1 : 0) | ((bits & NG_DP_COIN2) ? 2 : 0) |
                ((bits & NG_DP_SERVICE) ? 4 : 0);
    in->test = !!(bits & NG_DP_TEST);
}

static void watch(DpMachine *m, int on)
{
    DpNeoGeo *d = dp_ng(m);
    d->watch = on;
    ng_scanout(d->ng, d->picture || d->watch || (d->obs && d->obs->on_rom));
}
static int render(DpMachine *m, uint32_t *argb, unsigned cap, int *w, int *h)
{
    if (cap < NG_WIDTH * NG_HEIGHT) return 0;
    DpNeoGeo *d = dp_ng(m);
    const uint32_t *picture = ng_picture(d->ng);
    if (picture) memcpy(argb, picture, sizeof d->pixels);
    else ng_render(d->ng, argb);
    *w = NG_WIDTH;
    *h = NG_HEIGHT;
    return 1;
}

static int advance(DpMachine *m, int draw)
{
    DpNeoGeo *d = dp_ng(m);
    if (draw) ng_scanout(d->ng, 1);
    int ok = ng_frame(d->ng);
    DBG();
    if (dbg.ent_or_bios) {
        NgMainState st; ng_main_state(d->ng, &st);
        const NgState *b = ng_state(d->ng);
        if (st.pc < 0x100000 || dbg.biosog)
            fprintf(stderr, "NGENTRY f=%llu pc=%06x d0=%x d1=%x fd80=%02x fd81=%02x fdae=%02x fdaf=%02x d34=%02x%02x d1c=%02x\n",
                    (unsigned long long)b->frame, st.pc, st.d[0] & 0xff, st.d[1] & 0xff,
                    b->wram[0xFD80], b->wram[0xFD81], b->wram[0xFDAE], b->wram[0xFDAF],
                    b->sram[0x34], b->sram[0x35], b->sram[0x1C]);
    }
    return ok;
}
static int mapper_reg(DpMachine *m, uint32_t a)
{
    (void)m;
    a = io_address(a);
    return (a >= 0x2ffff0 && a <= 0x2fffff) || (a >= 0x3a0000 && a <= 0x3a001f) ||
           (a >= NG_DP_PORT + 8 && a <= NG_DP_PORT + 11);
}
static const uint8_t *ram_view(DpMachine *m) { return ng_state(dp_ng(m)->ng)->wram; }
static DpMachine *clone(DpMachine *m, unsigned worker)
{
    (void)worker;
    DpNeoGeo *d = dp_ng(m);
    return dp_machine_neogeo(&d->roms, d->sound_cpu);
}
static void close_machine(DpMachine *m)
{
    DpNeoGeo *d = dp_ng(m);
    ng_destroy(d->ng);
    dp_dm_free(d->dp.dmap);
    free(d->trace);
    free(d);
}

static int arm_read(DpMachine *m, uint32_t addr, uint8_t value)
{
    DpNeoGeo *d = dp_ng(m);
    addr = bus_address(d, addr);
    return ng_arm_read(d->ng, addr, value);
}

static uint64_t irq_ready(void *user, DpMachine *m)
{
    (void)user;
    DpNeoGeo *d = dp_ng(m);
    return d->sound_cpu ? 0 : ng_irq_ready(d->ng);
}

static int irq_alt(void *user, DpMachine *m, unsigned source, unsigned delay, uint8_t *buf)
{
    if (!(irq_ready(user, m) & (1u << source))) return 0;
    NgMachine *ng = dp_ng(m)->ng;
    ng_irq_delay(ng, source, delay);
    m->save(m, buf);
    ng_irq_delay(ng, source, 0);
    return 1;
}

int dp_neogeo_boot_profile(DpMachine *m, const char *path, uint32_t *frame)
{
    return ng_boot_profile(dp_ng(m)->ng, path, frame);
}

int dp_neogeo_enable_hle(DpMachine *m, const char *variant, const char **chosen, int wait_start)
{
    DpNeoGeo *d = dp_ng(m);
    const NgBiosVariant *v = ng_bios_variant(variant);
    if (!v || !ng_bios_hle_enable(d->ng, v)) return 0;
    ng_bios_hle_wait_start(d->ng, wait_start && !getenv("NG_HLE_NO_WAIT"));
    if (!ng_bios_hle_boot(d->ng)) return 0;
    if (chosen) *chosen = ng_bios_hle_variant_name(d->ng);
    return 1;
}

void dp_neogeo_set_rtc(DpMachine *m, uint32_t epoch)
{
    ng_set_rtc_epoch(dp_ng(m)->ng, epoch);
}

// Static walk of the sound Z80's fixed vectors in the M1 and SM1 ROMs, at the end of every Neo Geo exploration:
// speculative code with its Z80 address and the sound CPU context.  Only the fixed low 32 KiB window is walked:
// the banks mapped above $8000 are not known statically.
typedef struct { DpCoreResult *r; size_t base; } NgSoundStatic;

static void ng_sound_emit(void *u, uint32_t pc, const uint8_t *b, unsigned len)
{
    (void)b;
    const NgSoundStatic *w = u;
    DpCoreResult *r = w->r;
    for (unsigned i = 0; i < len; i++) {
        const size_t idx = w->base + pc + i;
        if (idx >= r->rom_size) return;
        const uint8_t old = r->flags[idx];
        if (!(old & DP_CORE_STATIC)) {
            r->flags[idx] = (uint8_t)(old | DP_CORE_STATIC);
            if (!(old & (DP_CORE_NATURAL | DP_CORE_FORCED))) r->closure_bytes++;
        }
        if (i == 0 && r->starts) r->starts[idx] = 1;
    }
    if (!(r->flags[w->base + pc] & (DP_CORE_NATURAL | DP_CORE_FORCED)))
        dp_cov_token_add(r, (uint32_t)(w->base + pc), pc, 1, 0);
}

static void sound_static_finish(void *user, DpCoreResult *r)
{
    if (!user || !r) return;
    const DpNeoGeo *d = dp_ng((DpMachine *)user);
    static const uint16_t roots[] = { 0x00, 0x08, 0x10, 0x18, 0x20, 0x28, 0x30, 0x38, 0x66 };
    const struct { unsigned region; const NgRom *rom; } image[] = { { NG_M, &d->roms.m }, { NG_SM1, &d->roms.sm1 } };
    for (unsigned i = 0; i < 2; i++) {
        if (!d->regions[image[i].region].size) continue;
        NgSoundStatic w = { r, d->regions[image[i].region].base };
        const size_t n = image[i].rom->size < 0x8000 ? image[i].rom->size : 0x8000;
        dp_static_walk(dp_isa_z80(), image[i].rom->bytes, n, roots, sizeof roots / sizeof *roots, ng_sound_emit, &w);
    }
}

const DpPlatformHooks *dp_neogeo_hooks(void)
{
    static const DpPlatformHooks hooks = {
        .irq_source_count = 3, .irq_source_alt = irq_alt, .irq_source_ready = irq_ready,
        .finish = sound_static_finish
    };
    return &hooks;
}

// Coverage context token: which CPU reached the byte (0 68000, 1 sound Z80),
// so the v1 reader can pair each instruction address with its CPU.
static uint64_t neogeo_cov_context(DpMachine *m) { return dp_ng(m)->sound_cpu ? 1u : 0u; }

DpMachine *dp_machine_neogeo(const NgRoms *roms, int sound_cpu)
{
    DpNeoGeo *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->ng = ng_create(roms);
    if (!d->ng) { free(d); return NULL; }
    d->roms = *roms;
    d->sound_cpu = sound_cpu;
    layout(roms, d->regions, NULL);
    static const uint32_t pads[] = {0, NG_DP_COIN1 | DP_IN_START, NG_DP_COIN1, DP_IN_START,
        DP_IN_B1, DP_IN_B2, DP_IN_UP, DP_IN_DOWN, DP_IN_LEFT, DP_IN_RIGHT, DP_IN_C, DP_IN_X};
    d->dp = (DpMachine){
        .name = "neogeo", .impl = d, .plat = dp_neogeo_platform(), .isa = sound_cpu ? dp_isa_z80() : dp_isa_68000(),
        .work_ram_base = sound_cpu ? 0xf800 : 0x100000, .work_ram_len = sound_cpu ? 0x800 : 0x10000,
        .save_ram_base = sound_cpu ? NG_DP_MAIN + 0xd00000 : 0xd00000, .save_ram_len = 0x10000,
        .save_ram_en = 1, .save_ram_en_addr = sound_cpu ? NG_DP_MAIN + 0x3a001d : 0x3a001d,
        .ram_size = NG_DP_RAM, .ram_view_len = 0x10000, .ram_view = ram_view, .ram_index = ram_index,
        .ram_addr = ram_addr, .ram_source = source_get, .ram_source_set = source_set,
        .state_bytes = state_bytes, .save = save, .load = load, .rom_index = rom_index, .fetch = fetch, .fetch_n = fetch_n,
        .vector_seeds = sound_cpu ? sound_vector_seeds : vector_seeds, .seed_regs = sound_cpu ? seed_sound : NULL, .run = run, .pc = pc, .set_pc = set_pc, .invert_condition = invert,
        .data_dest = data_dest, .poke = poke, .option_domain = option_domain, .arm_read = arm_read, .mapper_reg = mapper_reg, .get_regs = sound_cpu ? sound_regs : get_regs,
        .port2 = 1, .input_bits = 0x37f, .input_bits_ext = NG_DP_COIN1 | NG_DP_COIN2 | NG_DP_SERVICE | NG_DP_TEST,
        .play_pads = pads, .n_play_pads = sizeof pads / sizeof *pads, .set_input = input, .frame_ns = 16896000,
        .frame = frame, .advance_frame = advance, .watch = watch, .render = render,
        .observe = observe, .observed_fetch = 1, .clone = clone, .close = close_machine,
        .state_hash = dp_ng_state_hash, .ctx_reg_hash = dp_ng_context_hash,
        .cov_context = neogeo_cov_context, .cov_ctx_digits = 1,
        .cut_pc = sound_cpu ? NULL : cut_pc, .cut_sp = sound_cpu ? NULL : cut_sp,
        .domains = NULL
    };
    dp_ng_declare(d);
    dp_ng_sync_events(d);
    return &d->dp;
}
