// sega_machine.c: the SG-1000/SMS/GG/MSX m0boy runtime as a DpMachine
// (spec §7.2).  The explorer still drives DpSegaBackend directly; this
// wrapper is the kernel-facing view, built on the same singleton instance so
// both see the same state.  There is no single-step entry in the backend, so
// run() executes one instruction through the same service/decode/execute path
// the explorer's play_step uses (one z80_decoded_t cache per wrapper).
#include <stdlib.h>
#include <string.h>

#include "../core/dpmachine.h"
#include "../explore/core.h"
#include "../cpu/z80/z80.h"
#include "../platform/sega/backend.h"

typedef struct {
    const DpSegaBackend *b;
    z80_decoded_t d;
    const DpObservers *obs;
    void *user;
    // the callbacks observe() wrapped, called through after reporting
    uint8_t (*prev_in)(void *, uint16_t);
    void (*prev_out)(void *, uint16_t, uint8_t);
    uint8_t (*prev_read)(void *, uint16_t);
    void (*prev_write)(void *, uint16_t, uint8_t);
    void *prev_user;
    const uint8_t *rom; size_t rom_size; const void *(*pick)(unsigned);
    // this instance's own bus callbacks: a state saved by another instance
    // (a worker clone) carries that instance's pointers, which must not survive a load
    uint8_t (*base_read)(void *, uint16_t);
    void (*base_write)(void *, uint16_t, uint8_t);
    uint8_t (*base_in)(void *, uint16_t);
    void (*base_out)(void *, uint16_t, uint8_t);
    void *base_user;
    int attached;            // the runtime is built (a clone is a shell until its worker thread attaches)
    int wrapped, fetching;   // fetching: opcode reads are not data accesses
    int msx;                 // MSX cartridge machine (init_arg is then the mapper)
    int init_arg;            // backend init's last argument: SMS flag, or the MSX mapper
    unsigned mapper;         // explicit SMS/GG mapper (DP_SEGA_MAPPER_*), 0: auto
    int sys_key;             // movie bit 6: 1 = Start (GG, MSX), 0 = Pause NMI (SG, SMS)
    int gg;                  // Game Gear: the memory-control port is $3E (SMS/SG: the even ports under $40)
} SegaMach;

static unsigned sega_domains(DpMachine *m, DpDomain *out, unsigned max) {
    const DpSegaBackend *b = ((SegaMach *)m->impl)->b;
    unsigned n = 0; const uint8_t *d; uint32_t l; const char *nm;
    if (!b->domain) return 0;
    while (n < max && (nm = b->domain(n, &d, &l))) { out[n].name = nm; out[n].data = d; out[n].len = l; n++; }
    return n;
}
static uint32_t sega_state_bytes(DpMachine *m) { return (uint32_t)((SegaMach *)m->impl)->b->state_size; }
static void sega_save(DpMachine *m, uint8_t *buf) { ((SegaMach *)m->impl)->b->save(buf); }
static uint8_t sega_obs_in(void *u, uint16_t a) {
    SegaMach *s = u;
    uint8_t v = s->prev_in(s->prev_user, a);
    if (s->obs && s->obs->on_io) s->obs->on_io(s->user, a & 0xFF, v, 0);
    return v;
}
static void sega_obs_out(void *u, uint16_t a, uint8_t v) {
    SegaMach *s = u;
    if (s->obs && s->obs->on_io) s->obs->on_io(s->user, a & 0xFF, v, 1);
    s->prev_out(s->prev_user, a, v);
}

static void sega_reinstall(SegaMach *s);
static void sega_capture(SegaMach *s);
static void sega_load(DpMachine *m, const uint8_t *buf) {
    SegaMach *s = m->impl;
    s->b->load(buf);
    sega_reinstall(s);   // a restored state carries the original bus callbacks
}
static uint8_t sega_fetch(DpMachine *m, uint32_t a) { return ((SegaMach *)m->impl)->b->read((uint16_t)a); }
static int64_t sega_rom_index(DpMachine *m, uint32_t a) { return ((SegaMach *)m->impl)->b->rom_index((uint16_t)a); }

// one instruction: service (IRQ/NMI), then decode from the live bus and
// execute — the explorer's play_step path, without its instrumentation
static int sega_run(DpMachine *m) {
    SegaMach *s = m->impl;
    z80_t *c = s->b->cpu();
    if (c->fault) return 0;
    unsigned cycles = s->b->service ? s->b->service() : z80_service(c);
    if (!cycles) {
        s->fetching = 1;
        if (!z80_decode(c, &s->d)) { s->fetching = 0; return 0; }
        uint8_t bytes[8] = { 0 };
        for (unsigned j = 0; j < s->d.length && j < sizeof bytes; j++) bytes[j] = s->b->read((uint16_t)(c->pc + j));
        s->fetching = 0;
        DpZ80Instruction in;
        if (!dp_z80_decode(bytes, s->d.length, c->pc, &in)) return 0;
        if (s->obs && s->obs->on_step) s->obs->on_step(s->user, c->pc, bytes[0], 0);
        cycles = z80_execute_decoded(c, &s->d);
        if (s->b->tas_instruction) cycles = s->b->tas_instruction(&s->d, cycles);
        z80_finish(c, cycles);
    }
    s->b->advance(cycles);
    return 1;
}

static uint64_t sega_ctx_reg_hash(DpMachine *m) {   // the Z80 registers (no R refresh counter, no clocks)
    const z80_t *c = ((SegaMach *)m->impl)->b->cpu();
    uint16_t w[] = { c->bc, c->de, c->hl, (uint16_t)(c->a << 8 | c->f), c->bc2, c->de2, c->hl2, c->af2, c->ix, c->iy, c->sp, c->pc,
                     (uint16_t)(c->i << 8 | c->im), (uint16_t)(c->iff1 | c->iff2 << 1 | c->halted << 2) };
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < sizeof w; i++) h = (h ^ ((const uint8_t *)w)[i]) * 0x100000001b3ull;
    return h;
}
// C3: the concrete Z80 registers (every byte known) for the static closure's
// bootstrapping; a halted or faulted CPU has no meaningful state
static int sega_get_regs(DpMachine *m, DpRegState *out) {
    const z80_t *c = ((SegaMach *)m->impl)->b->cpu();
    if (c->halted || c->fault) return 0;
    dp_regstate_clear(out);
    out->v[DP_Z80R_BC] = c->bc; out->v[DP_Z80R_DE] = c->de; out->v[DP_Z80R_HL] = c->hl;
    out->v[DP_Z80R_IX] = c->ix; out->v[DP_Z80R_IY] = c->iy; out->v[DP_Z80R_SP] = c->sp;
    out->v[DP_Z80R_BC2] = c->bc2; out->v[DP_Z80R_DE2] = c->de2; out->v[DP_Z80R_HL2] = c->hl2;
    out->v[DP_Z80R_AF2] = c->af2;
    out->v[DP_Z80R_A] = c->a; out->v[DP_Z80R_F] = c->f;
    out->v[DP_Z80R_B] = c->b; out->v[DP_Z80R_C] = c->c; out->v[DP_Z80R_D] = c->d;
    out->v[DP_Z80R_E] = c->e; out->v[DP_Z80R_H] = c->h; out->v[DP_Z80R_L] = c->l;
    for (unsigned i = 0; i < DP_Z80R_BC2; i++) out->known[i] = 3;   // the pairs, bytes 0-1
    for (unsigned i = DP_Z80R_BC2; i <= DP_Z80R_AF2; i++) out->known[i] = 3;
    for (unsigned i = DP_Z80R_A; i <= DP_Z80R_L; i++) out->known[i] = 1;
    return 1;
}
static uint32_t sega_pc(DpMachine *m) { return ((SegaMach *)m->impl)->b->cpu()->pc; }
static void sega_set_pc(DpMachine *m, uint32_t pc) { ((SegaMach *)m->impl)->b->cpu()->pc = (uint16_t)pc; }
static int sega_invert_condition(DpMachine *m, int condition) {
    if (condition < 0 || condition > 7) return 0;
    static const uint8_t flags[] = {0x40, 0x01, 0x04, 0x80};
    ((SegaMach *)m->impl)->b->cpu()->f ^= flags[condition >> 1];
    return 1;
}
// register seeds (music rips): the Z80 registers are directly writable through the backend
static int sega_seed_regs(DpMachine *m, uint8_t a, uint16_t sp) {
    z80_t *c = ((SegaMach *)m->impl)->b->cpu();
    if (a != 0xFF) c->a = a;
    if (sp != 0xFFFF) c->sp = sp;
    return 1;
}

// per-bank seeding: the backend programs its mapper so 16 KiB block `bank`
// shows at the $4000 window (raw writes, unobserved like the kernel's other seed prep)
static int sega_bank_view(DpMachine *m, unsigned bank) {
    const DpSegaBackend *b = ((SegaMach *)m->impl)->b;
    return bank && b->seed_window ? b->seed_window(0x4000, bank) : 0;
}
// nonsense cuts (audit E2): the WRAM echo $E000-$FDFF never holds real code
// (the MSX has RAM there, not an echo); a stack below the WRAM pops garbage
// (MSX guarantees RAM only from $E000 up)
// the generic live watch: the backend captures the rows while watching (rendering sets sprite status, so it stays off otherwise)
static void sega_watch(DpMachine *m, int on) {
    const DpSegaBackend *b = ((SegaMach *)m->impl)->b;
    static __thread uint64_t sink;
    if (b->watch) b->watch(on ? ~0u : 0, &sink);
}
static int sega_render(DpMachine *m, uint32_t *argb, unsigned cap, int *w, int *h) {
    const DpSegaBackend *b = ((SegaMach *)m->impl)->b;
    const uint32_t *px; int pw, ph;
    if (!b->watch_view || !b->watch_view(&px, &pw, &ph)) return 0;
    const SegaMach *s = m->impl;
    if (!s->gg && !s->msx && pw == 160 && ph == 192 && 256u * 192u <= cap) {
        // the SMS shares the Game Gear backend, whose rows are box-filtered from the VDP's 256 columns to 160:
        // stretch them back so the picture has the console's 4:3 shape instead of 160x192
        for (int y = 0; y < ph; y++)
            for (int x = 0; x < 256; x++) {
                const unsigned f = (unsigned)x * 160u, i = f / 256u, r = f % 256u;
                const uint32_t a = px[y * pw + i], c = px[y * pw + (i + 1 < 160 ? i + 1 : i)];
                uint32_t o = 0xFF000000u;
                for (int sh = 0; sh < 24; sh += 8)
                    o |= (((a >> sh & 255u) * (256u - r) + (c >> sh & 255u) * r) >> 8) << sh;
                argb[y * 256 + x] = o;
            }
        *w = 256; *h = 192;
        return 1;
    }
    if ((unsigned)(pw * ph) > cap) return 0;
    memcpy(argb, px, (size_t)pw * ph * sizeof *argb);
    *w = pw; *h = ph;
    return 1;
}
static int sega_cut_pc(DpMachine *m, uint32_t pc) {
    return !((SegaMach *)m->impl)->msx && pc >= 0xE000 && pc < 0xFE00;
}
static int sega_cut_sp(DpMachine *m) {
    uint16_t sp = ((SegaMach *)m->impl)->b->cpu()->sp;
    return ((SegaMach *)m->impl)->msx ? sp < 0xE000 : sp < 0xC000;
}
// shared DP_DEST_* knowledge: the VDP and the sound chips are behind ports ($7E/$7F and their mirrors on the consoles;
// $A0/$A1 on MSX, whose PSG also carries the joysticks on registers 14 and 15)
static uint8_t sega_port_dest(DpMachine *m, uint32_t port) {
    SegaMach *s = m->impl;
    const uint8_t a = (uint8_t)port;
    if ((a & s->b->vdp_port_mask) == s->b->vdp_data_port)
        return s->b->vdp_target && s->b->vdp_target().space == DP_SEGA_CRAM ? DP_DEST_CRAM : DP_DEST_VRAM;
    if (s->msx) return a == 0xA1 ? DP_DEST_MUSIC : DP_DEST_NONE;
    if ((a & 0xC0) == 0x40 || a == 0xF0 || a == 0xF1) return DP_DEST_MUSIC;
    return DP_DEST_NONE;
}

// the base write callback bypasses the observation wrapper: a poke is not a CPU access
static void sega_poke(DpMachine *m, uint32_t a, uint8_t v) {
    SegaMach *s = m->impl;
    if (s->base_write) s->base_write(s->base_user, (uint16_t)a, v);
}

static int sega_mapper_reg(DpMachine *m, uint32_t a) { return !((SegaMach *)m->impl)->msx && a >= 0xFFFC && a <= 0xFFFF; }
// C3: the Sega closure's port_effect — an OUT that can change what the CPU sees.  MSX: any
// port may decode a cartridge mapper, except a known store that misses the primary slot
// select $A8.  GG: $3E (MEMORY_CONTROL); SMS/SG: the even ports under $40.  A store whose
// port expression is not a known constant is always suspect.
static int sega_port_control(const DpMachine *m, uint16_t port, int port_known) {
    SegaMach *s = m->impl;
    if (s->msx) return !port_known || port == 0xa8;
    return !port_known || (s->gg ? port == 0x3e : (port < 0x40 && !(port & 1)));
}
static uint64_t sega_frame(DpMachine *m) { const DpSegaBackend *b = ((SegaMach *)m->impl)->b; return b->frame_count ? b->frame_count() : 0; }
static void sega_set_input(DpMachine *m, uint32_t mask) {
    DpSegaInput in;
    memset(&in, 0, sizeof in);
    in.pad[0] = (uint8_t)(mask & 0x3F);
    SegaMach *s = m->impl;
    if ((mask >> 6) & 1) { if (s->sys_key) in.start = 1; else in.pause = 1; }
    in.reset = (uint8_t)((mask >> 7) & 1);
    s->b->set_input(in);
}

static uint8_t sega_obs_read(void *u, uint16_t a) {
    SegaMach *s = u;
    uint8_t v = s->prev_read(s->prev_user, a);
    if (!s->fetching && s->obs && s->obs->on_read) s->obs->on_read(s->user, a, v);
    return v;
}
static void sega_obs_write(void *u, uint16_t a, uint8_t v) {
    SegaMach *s = u;
    if (s->obs && s->obs->on_write) s->obs->on_write(s->user, a, v);
    s->prev_write(s->prev_user, a, v);
}

static void sega_reinstall(SegaMach *s) {
    z80_t *c = s->b->cpu();
    c->read = s->base_read; c->write = s->base_write; c->in = s->base_in; c->out = s->base_out;
    c->user = s->base_user;
    if (!s->wrapped) return;
    s->prev_read = c->read; s->prev_write = c->write; s->prev_user = c->user;
    c->read = sega_obs_read; c->write = sega_obs_write; c->user = s;
    if (c->in && c->out) { s->prev_in = c->in; s->prev_out = c->out; c->in = sega_obs_in; c->out = sega_obs_out; }
}

static void sega_observe(DpMachine *m, const DpObservers *o, void *user) {
    SegaMach *s = m->impl;
    s->obs = o; s->user = user;
    // data accesses: interpose on the CPU bus callbacks once (instruction
    // fetches go through z80_decode's own path and are not reported)
    z80_t *c = s->b->cpu();
    if (o && c->read != sega_obs_read && c->read && c->write) {
        s->prev_read = c->read; s->prev_write = c->write; s->prev_user = c->user;
        c->read = sega_obs_read; c->write = sega_obs_write; c->user = s;
        if (c->in && c->out) { s->prev_in = c->in; s->prev_out = c->out; c->in = sega_obs_in; c->out = sega_obs_out; }
        s->wrapped = 1;
    }
}

static void sega_close(DpMachine *m) {
    free(m->impl);
    free(m);
}

DpMachine *dp_machine_sega(const void *backend);
// A clone is a shell: the backend is thread-local, so its runtime is built by the worker thread
// that will own it (attach), on demand and for any number of workers.
static int sega_attach(DpMachine *m) {
    SegaMach *s = m->impl;
    if (s->attached) return 1;
    if (s->b->init(s->rom, s->rom_size, NULL, s->init_arg) != 1) return 0;
    if (s->mapper && (!s->b->select_mapper || !s->b->select_mapper(s->mapper))) return 0;
    sega_capture(s);
    s->attached = 1;
    return 1;
}
static DpMachine *sega_clone(DpMachine *m, unsigned worker) {
    SegaMach *s = m->impl;
    if (!s->pick || !s->rom || !worker) return NULL;
    const DpSegaBackend *b = s->pick(worker);
    if (!b) return NULL;
    DpMachine *c = dp_machine_sega(b);   // reads the calling thread's runtime only to capture callbacks
    if (!c) return NULL;
    SegaMach *cs = c->impl;
    cs->attached = 0;                     // those callbacks are not this clone's: attach rebuilds them
    dp_machine_sega_source(c, s->rom, s->rom_size, s->pick);
    cs->init_arg = s->init_arg; cs->msx = s->msx; cs->mapper = s->mapper; cs->gg = s->gg; cs->sys_key = s->sys_key;
    c->attach = sega_attach;
    c->play_pads = m->play_pads; c->n_play_pads = m->n_play_pads;
    return c;
}
void dp_machine_sega_source(DpMachine *m, const uint8_t *rom, size_t size, const void *(*pick)(unsigned worker)) {
    SegaMach *s = m->impl;
    s->rom = rom; s->rom_size = size; s->pick = pick;
    m->clone = sega_clone;
}

void dp_machine_sega_tas(DpMachine *m, int sys_key, int profile) {
    SegaMach *s = m->impl; s->sys_key = sys_key;
    if (s->b->tas_compat) s->b->tas_compat(profile);
}
void dp_machine_sega_init_arg(DpMachine *m, int arg) { ((SegaMach *)m->impl)->init_arg = arg; }
void dp_machine_sega_mapper(DpMachine *m, unsigned mapper) { ((SegaMach *)m->impl)->mapper = mapper; }
// Bit 6 of the input mask is Start where the console has one (GG, MSX), with or without a movie.
// No Select nor C on these consoles; bit 7 is the Master System Reset key, which throws a session's progress away.
static const uint32_t sega_pads[] = {0, DP_IN_B1, DP_IN_START, DP_IN_B2, DP_IN_UP, DP_IN_DOWN, DP_IN_LEFT, DP_IN_RIGHT};
void dp_machine_sega_gg(DpMachine *m, int gg) {
    SegaMach *s = m->impl; s->gg = gg; s->sys_key = gg || s->msx;
    m->play_pads = sega_pads; m->n_play_pads = sizeof sega_pads / sizeof *sega_pads;
}
void dp_machine_sega_set_msx(DpMachine *m, int msx) { ((SegaMach *)m->impl)->msx = msx; }

static void sega_capture(SegaMach *s) {
    z80_t *c0 = s->b->cpu();
    if (!c0) return;   // thread-local backend not built in this thread yet (clone shell)
    s->base_read = c0->read; s->base_write = c0->write; s->base_in = c0->in; s->base_out = c0->out; s->base_user = c0->user;
}

// ctx_components: the Z80 state a section can depend on (registers, interrupt state, mapper) and the RAM pages
static const DpCtxComp sega_ctx[] = {
    { "a", DP_CC_REG, 0, 1 }, { "f", DP_CC_REG, 1, 1 }, { "b", DP_CC_REG, 2, 1 }, { "c", DP_CC_REG, 3, 1 }, { "d", DP_CC_REG, 4, 1 }, { "e", DP_CC_REG, 5, 1 }, { "h", DP_CC_REG, 6, 1 }, { "l", DP_CC_REG, 7, 1 }, { "ix", DP_CC_REG, 8, 2 }, { "iy", DP_CC_REG, 9, 2 }, { "sp", DP_CC_REG, 10, 2 }, { "iff1", DP_CC_REG, 11, 1 }, { "im", DP_CC_REG, 12, 1 }, { "rom bank", DP_CC_REG, 13, 2 },
    { "ram", DP_CC_PAGES, -1, 0x2000 }, { "vram", DP_CC_PAGES, -1, 0x4000 },
};
static int sega_ctx_components(DpMachine *m, const DpCtxComp **out) {
    (void)m;
    *out = sega_ctx;
    return (int)(sizeof sega_ctx / sizeof *sega_ctx);
}

DpMachine *dp_machine_sega(const void *backend) {
    const DpSegaBackend *b = backend;
    SegaMach *s = calloc(1, sizeof *s);
    DpMachine *m = calloc(1, sizeof *m);
    if (!s || !m) { free(s); free(m); return NULL; }
    s->b = b;
    s->init_arg = 1;
    s->attached = 1;
    sega_capture(s);
    m->name = "sega";
    m->domains = sega_domains;
    m->work_ram_base = 0xC000u; m->work_ram_len = 0x2000u;
    m->isa = dp_isa_z80();
    m->ctx_components = sega_ctx_components;
    m->ctx_reg_hash = sega_ctx_reg_hash;
    m->get_regs = sega_get_regs;
    m->impl = s;
    m->state_bytes = sega_state_bytes;
    m->save = sega_save;
    m->watch = sega_watch; m->render = sega_render;
    m->load = sega_load;
    m->fetch = sega_fetch;
    m->rom_index = sega_rom_index;
    m->run = sega_run;
    m->pc = sega_pc;
    m->set_pc = sega_set_pc;
    m->invert_condition = sega_invert_condition;
    m->bank_shift = 14;    // the Z80's 16 KiB pointer-table window (the static closure's geometry, E5)
    m->cov_windows = 1;    // a paged bank may show through several slots: the coverage says which
    m->rom_top_win = 3; m->bank_window = 0x4000u;   // P10: the switchable window maps its bank at $4000   // SMS/GG/SG/MSX: ROM fills windows $0000/$4000/$8000 ($C000-$FFFF is RAM on every profile)
    m->seed_regs = sega_seed_regs;
    m->bank_view = sega_bank_view;
    m->mapper_reg = sega_mapper_reg;
    m->port_control = sega_port_control;
    m->cut_pc = sega_cut_pc;
    m->cut_sp = sega_cut_sp;
    m->port_dest = sega_port_dest;
    m->poke = sega_poke;
    m->set_input = sega_set_input;
    m->frame_ns = 16688154;
    if (b->frame_count) m->frame = sega_frame;
    m->observe = sega_observe;
    m->close = sega_close;
    return m;
}

// technique 2 on SMS/GG/SG: `in a,(n)` of the VDP status ($BF mirrors), the V counter
// ($7E) or the H counter ($7F) forks one state per plausible value.  The IN runs on the
// live machine, A is overwritten with the alternative, the state is saved, then the live
// state is restored: the saved state sits just after the IN.  No probe while an
// interrupt line is pending (a planted status must not hide it).  `in a,($DC)` forks
// one pad-1 line low per alternative (input probes, one button at a time).
static int sega_event_probe(void *user, DpMachine *m, uint32_t pc, const uint8_t *bytes, unsigned k, uint8_t *save) {
    (void)user; (void)pc;
    static const uint8_t st[] = {0x00, 0x20, 0x40, 0x80, 0xC0, 0xE0, 0xFF};   // collision|overflow|vblank|line, combos
    static const uint8_t vc[] = {0x00, 0x7F, 0x80, 0xC0, 0xFF};
    static const uint8_t hc[] = {0x00, 0x20, 0x40, 0x80, 0xE0, 0xFF};
    static const uint8_t pad[] = {0xFE, 0xFD, 0xFB, 0xF7, 0xEF, 0xDF};   // pad 1: one line low (up, down, left, right, 1, 2)
    SegaMach *s = m->impl;
    z80_t *c = s->b->cpu();
    if (bytes[0] == 0x76) {
        // HALT on an SMS: the Pause button raises an NMI that wakes it (handler at $66)
        if (s->msx || s->init_arg != 1 || k > 0 || c->nmi) return 0;
        uint8_t *tmp = dp_mach_snapshot(m);
        if (!tmp) return 0;
        c->nmi = 1;
        m->save(m, save);
        dp_mach_snapshot_restore(m, tmp);
        return 1;
    }
    if (bytes[0] != 0xDB) return 0;                       // in a,(n)
    if (c->irq || c->nmi) return 0;
    static const uint8_t start[] = {0x40};   // GG port $00: bit 7 low = Start held, export region
    const uint8_t *vals; unsigned n;
    if (s->msx) {
        // MSX keyboard matrix: PPI port B ($A9) forks one key down (active low) per alternative
        static const uint8_t kb[] = {0xFE, 0xFD, 0xFB, 0xF7, 0xEF, 0xDF, 0xBF, 0x7F};
        if (bytes[1] != 0xA9 || k >= sizeof kb) return 0;
        uint8_t *tmp = dp_mach_snapshot(m);
        if (!tmp) return 0;
        int ok = m->run(m);
        if (ok) { c->a = kb[k]; m->save(m, save); }
        dp_mach_snapshot_restore(m, tmp);
        return ok;
    }
    if (s->gg && !bytes[1]) { vals = start; n = sizeof start; }
    else switch (bytes[1] & 0xC1) {
    case 0x81: vals = st; n = sizeof st; break;
    case 0x40: vals = vc; n = sizeof vc; break;
    case 0x41: vals = hc; n = sizeof hc; break;
    case 0xC0: vals = pad; n = sizeof pad; break;   // $DC/$C0 joypad port A
    default: return 0;
    }
    if (k >= n) return 0;
    uint8_t *tmp = dp_mach_snapshot(m);
    if (!tmp) return 0;
    int ok = m->run(m);
    if (ok) {
        c->a = vals[k];
        // joypad port A probe: the alternative also holds that button from now on (as the old engine's input fork)
        if ((bytes[1] & 0xC1) == 0xC0) m->set_input(m, (~vals[k]) & 0x3F);
        m->save(m, save);
    }
    dp_mach_snapshot_restore(m, tmp);
    return ok;
}
// IRQ fork: the alternative to servicing a pending interrupt is to run the next
// instruction with the line masked, then re-arm it (the old engine's skip_irq).
static int sega_irq_alt(void *user, DpMachine *m, unsigned delay, uint8_t *save) {
    (void)user;
    SegaMach *s = m->impl;
    z80_t *c = s->b->cpu();
    if (!(c->nmi || (c->irq && c->iff1 && !c->ei_delay))) return 0;
    uint8_t irq = c->irq, nmi = c->nmi;
    uint8_t *tmp = dp_mach_snapshot(m);
    if (!tmp) return 0;
    c->irq = c->nmi = 0;
    int ok = 1;
    for (unsigned i = 0; i < delay && ok; i++) ok = m->run(m);
    if (ok) { c->irq = irq; c->nmi = nmi; m->save(m, save); }
    dp_mach_snapshot_restore(m, tmp);
    return ok;
}
const DpPlatformHooks *dp_machine_sega_hooks(void) {
    static const DpPlatformHooks h = { .event_probe = sega_event_probe, .irq_alt = sega_irq_alt };
    return &h;
}
