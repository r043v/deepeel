#include "../platform/saturn/saturn_platform.h"
#include "../core/coverage.h"
#include "../core/desync.h"
#include "saturn_vdp.h"
#include "saturn_devices.h"
#include "../explore/core.h"

#include <inttypes.h>
#include <stdatomic.h>
#include <stdlib.h>

#define RAM_SIZE (2 * SATURN_WRAM_SIZE)
#define ORIGINAL UINT32_C(0x80000000)

static _Atomic uint32_t g_cd_commands_max;   // the most CD commands any explored path issued
typedef struct SaturnSnapshot {
    SaturnState hardware;
    uint64_t source_hash;
    uint32_t source[RAM_SIZE];
} SaturnSnapshot;

typedef struct {
    DpMachine machine;
    Saturn runtime;
    uint64_t source_hash;
    uint32_t source[RAM_SIZE];
    const SaturnImage *image;
    const DpObservers *observers;
    void *user;
    int alternate;
    int tvstat_armed, tvstat_seen;   // event probe: did the next instruction read TVSTAT?
    _Atomic uint64_t stops[SATURN_ADDRESS_ERROR + 1];
    _Atomic uint64_t *shared_stops;
    _Atomic uint64_t dma_unsupported;
    _Atomic uint64_t *shared_dma_unsupported;
} DpSaturn;

static int64_t ram_index(DpMachine *m, uint32_t addr)
{
    (void)m;
    const uint32_t a = saturn_physical(addr);
    if (a - SATURN_WRAM_L < SATURN_WRAM_SIZE) return a - SATURN_WRAM_L;
    if (a - SATURN_WRAM_H < SATURN_WRAM_SIZE) return SATURN_WRAM_SIZE + (a - SATURN_WRAM_H);
    return -1;
}

static uint32_t ram_addr(DpMachine *m, uint32_t index)
{
    (void)m;
    return index < SATURN_WRAM_SIZE ? SATURN_WRAM_L + index : SATURN_WRAM_H + index - SATURN_WRAM_SIZE;
}

static const uint8_t *ram_view(DpMachine *m)
{
    return ((DpSaturn *)m->impl)->runtime.state.wram;
}

static uint32_t bytes(DpMachine *m)
{
    (void)m;
    return sizeof(SaturnSnapshot);
}

static void save(DpMachine *m, uint8_t *out)
{
    const DpSaturn *s = m->impl;
    memcpy(out + offsetof(SaturnSnapshot, hardware), &s->runtime.state, sizeof s->runtime.state);
    memcpy(out + offsetof(SaturnSnapshot, source_hash), &s->source_hash, sizeof s->source_hash);
    memcpy(out + offsetof(SaturnSnapshot, source), s->source, sizeof s->source);
}

static void load(DpMachine *m, const uint8_t *in)
{
    DpSaturn *s = m->impl;
    memcpy(&s->runtime.state, in + offsetof(SaturnSnapshot, hardware), sizeof s->runtime.state);
    memcpy(&s->source_hash, in + offsetof(SaturnSnapshot, source_hash), sizeof s->source_hash);
    memcpy(s->source, in + offsetof(SaturnSnapshot, source), sizeof s->source);
    s->alternate = 0;
}

static size_t disc_window(const SaturnImage *image)
{
    if (!image->disc || !image->sector_size) return 0;
    const size_t user = image->disc_size / image->sector_size * 2048u;
    return user < DP_SATURN_DISC_WINDOW ? user : DP_SATURN_DISC_WINDOW;
}

uint8_t *dp_saturn_rom_build(const SaturnImage *image, size_t *size)
{
    const size_t window = disc_window(image);
    uint8_t *rom = calloc(image->size + window ? image->size + window : 1, 1);
    if (!rom) return NULL;
    memcpy(rom, image->bytes, image->size);
    for (size_t off = 0; off < window; off++) {
        const uint64_t at = (uint64_t)(off / 2048u) * image->sector_size + image->sector_header + off % 2048u;
        if (at < image->disc_size) rom[image->size + off] = image->disc[at];
    }
    *size = image->size + window;
    return rom;
}

// Disc window addresses (observation only) map to ROM indices after the boot image.
static int64_t disc_rom_index(const DpSaturn *s, uint32_t addr)
{
    const uint32_t off = addr - SATURN_DISC_WINDOW;
    return addr >= SATURN_DISC_WINDOW && off < disc_window(s->image) ? (int64_t)s->image->size + off : -1;
}

static int64_t rom_index(DpMachine *m, uint32_t addr)
{
    const DpSaturn *s = m->impl;
    const int64_t disc = disc_rom_index(s, addr);
    if (disc >= 0) return disc;
    const int64_t index = ram_index(m, addr);
    if (index < 0 || !(s->source[index] & ORIGINAL)) return -1;
    return (s->source[index] & ~ORIGINAL) - 1;
}

static uint32_t source_get(DpMachine *m, uint32_t index)
{
    const DpSaturn *s = m->impl;
    return s->source[index] & ~ORIGINAL;
}

static uint64_t mix(uint64_t value)
{
    value = (value ^ (value >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    value = (value ^ (value >> 27)) * UINT64_C(0x94d049bb133111eb);
    return value ^ (value >> 31);
}

static void source_set(DpMachine *m, uint32_t index, uint32_t origin)
{
    DpSaturn *s = m->impl;
    const uint64_t key = (uint64_t)index << 32;
    const uint32_t previous = s->source[index];
    if (previous != origin) {
        s->source_hash ^= mix(key | previous) ^ mix(key | origin);
        s->source[index] = origin;
    }
}

static uint8_t fetch(DpMachine *m, uint32_t addr)
{
    return saturn_peek(&((DpSaturn *)m->impl)->runtime, addr);
}

static void poke(DpMachine *m, uint32_t addr, uint8_t value)
{
    DpSaturn *s = m->impl;
    const int64_t index = ram_index(m, addr);
    if (index >= 0 && fetch(m, addr) != value) source_set(m, (uint32_t)index, 0);
    saturn_poke(&s->runtime, addr, value);
}

static uint32_t pc(DpMachine *m)
{
    return ((DpSaturn *)m->impl)->runtime.state.cpu.pc;
}

static void set_pc(DpMachine *m, uint32_t addr)
{
    SaturnCpu *cpu = &((DpSaturn *)m->impl)->runtime.state.cpu;
    cpu->pc = addr;
    cpu->stop = SATURN_RUNNING;
}

static int alternate(DpMachine *m, int cond)
{
    (void)cond;
    ((DpSaturn *)m->impl)->alternate = 1;
    return 1;
}

static _Atomic uint32_t g_last_stop_pc, g_last_fault_pc, g_last_pr, g_last_prev_pc;   // diagnostic: pc of the most recent stop (any worker)

static _Atomic int g_trace_armed;   // DP_SATURN_TRACE_AFTER_CD: instruction trace starts at the first CD "Change Dir" write

static int run(DpMachine *m)
{
    DpSaturn *s = m->impl;
    const uint32_t previous = s->runtime.state.dma_unsupported;
    const uint32_t before = s->runtime.state.cpu.pc;
    static int tr = -1; if (tr < 0) tr = getenv("DP_SATURN_TRACE") != NULL;
    if (tr && (!getenv("DP_SATURN_TRACE_AFTER_CD") || atomic_load_explicit(&g_trace_armed, memory_order_relaxed))) fprintf(stderr, "T %08x %04x r0=%08x r1=%08x pr=%08x sr=%08x pend=%x r3=%08x r14=%08x ims=%08x r2=%08x r4=%08x r5=%08x r12=%08x\n", before, (saturn_peek(&s->runtime, before) << 8) | saturn_peek(&s->runtime, before + 1), s->runtime.state.cpu.r[0], s->runtime.state.cpu.r[1], s->runtime.state.cpu.pr, s->runtime.state.cpu.sr, s->runtime.state.irq_pending, s->runtime.state.cpu.r[3], s->runtime.state.cpu.r[14], (saturn_peek(&s->runtime, 0x25fe00a0) << 24) | (saturn_peek(&s->runtime, 0x25fe00a1) << 16) | (saturn_peek(&s->runtime, 0x25fe00a2) << 8) | saturn_peek(&s->runtime, 0x25fe00a3), s->runtime.state.cpu.r[2], s->runtime.state.cpu.r[4], s->runtime.state.cpu.r[5], s->runtime.state.cpu.r[12]);
    static int64_t watchpc = -2; if (watchpc == -2) watchpc = getenv("DEEPEEL_SAT_WATCHPC") ? (int64_t)strtoul(getenv("DEEPEEL_SAT_WATCHPC"), NULL, 16) : -1;
    if (watchpc >= 0 && before == (uint32_t)watchpc) { const uint32_t *r = s->runtime.state.cpu.r; fprintf(stderr, "watch pc=%08x frame=%llu r0..r7=%08x %08x %08x %08x %08x %08x %08x %08x r8..r13=%08x %08x %08x %08x %08x %08x pr=%08x\n", before, (unsigned long long)s->runtime.state.frame, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10], r[11], r[12], r[13], (unsigned)s->runtime.state.cpu.pr); }
    {   // DEEPEEL_SAT_HIST=F: from frame F, count the master PCs (16-byte buckets); the top ones are printed every 100 frames (diagnostic)
        static long hf = -2; static uint32_t hb[1 << 16]; static uint64_t hn;
        if (hf == -2) hf = getenv("DEEPEEL_SAT_HIST") ? atol(getenv("DEEPEEL_SAT_HIST")) : -1;
        if (hf >= 0 && (long)s->runtime.state.frame >= hf && before >= 0x06000000u && before < 0x06100000u) {
            hb[(before >> 4) & 0xffff]++;
            if (++hn % 20000000u == 0) {
                for (int k = 0; k < 60; k++) { unsigned bi = 0; for (unsigned i = 1; i < (1u << 16); i++) if (hb[i] > hb[bi]) bi = i; fprintf(stderr, "hist %08x %u\n", 0x06000000u | (bi << 4), hb[bi]); hb[bi] = 0; }
                memset(hb, 0, sizeof hb);
            }
        }
    }
    const int ok = saturn_step_branch(&s->runtime, s->alternate);
    s->alternate = 0;
    if (s->runtime.state.dma_unsupported != previous)
        atomic_fetch_add_explicit(s->shared_dma_unsupported, s->runtime.state.dma_unsupported - previous, memory_order_relaxed);
    if (s->runtime.state.cdb.commands > atomic_load_explicit(&g_cd_commands_max, memory_order_relaxed))   // the report is path-independent
        atomic_store_explicit(&g_cd_commands_max, s->runtime.state.cdb.commands, memory_order_relaxed);
    if (!ok) {
        if (getenv("DEEPEEL_SAT_PC")) fprintf(stderr, "stop %d r2=%08x sp=%08x pc=%08x fault_pc=%08x prev=%08x pr=%08x\n", (int)s->runtime.state.cpu.stop, (unsigned)s->runtime.state.cpu.r[2], (unsigned)s->runtime.state.cpu.r[15], (unsigned)s->runtime.state.cpu.pc, (unsigned)s->runtime.state.cpu.fault_pc, (unsigned)before, (unsigned)s->runtime.state.cpu.pr);
        atomic_fetch_add_explicit(&s->shared_stops[s->runtime.state.cpu.stop], 1, memory_order_relaxed);
        atomic_store_explicit(&g_last_stop_pc, s->runtime.state.cpu.pc, memory_order_relaxed);
        atomic_store_explicit(&g_last_fault_pc, s->runtime.state.cpu.fault_pc, memory_order_relaxed);
        atomic_store_explicit(&g_last_prev_pc, before, memory_order_relaxed);
        atomic_store_explicit(&g_last_pr, s->runtime.state.cpu.pr, memory_order_relaxed);
    }
    return ok;
}

static uint64_t ctx_hash(DpMachine *m)
{
    const SaturnCpu *c = &((DpSaturn *)m->impl)->runtime.state.cpu;
    uint64_t h = 1469598103934665603ull;
    for (unsigned i = 0; i < 16; i++) h = (h ^ c->r[i]) * 1099511628211ull;
    return h ^ mix((uint64_t)c->sr << 32 | c->pr) ^
           mix((uint64_t)c->gbr << 32 | c->vbr) ^ mix((uint64_t)c->mach << 32 | c->macl);
}

static uint64_t state_hash(DpMachine *m)
{
    const DpSaturn *s = m->impl;
    const SaturnState *hw = &s->runtime.state;
    const uint64_t timing = (uint64_t)hw->video_phase << 32 | (uint32_t)hw->irq_pending << 8 | hw->irq_hold;
    uint64_t rtc = hw->smpc_time_set;
    for (unsigned i = 0; i < sizeof hw->smpc_rtc; i++) rtc = (rtc << 8) | hw->smpc_rtc[i];
    return ctx_hash(m) ^ mix(pc(m)) ^ hw->memory_hash ^ mix(s->source_hash) ^ mix(timing) ^
           mix(rtc) ^ mix(hw->smpc_rtc_next - hw->cycles) ^ mix(saturn_cd_signature(&hw->cdb));
}

static int get_regs(DpMachine *m, DpRegState *out)
{
    const SaturnCpu *c = &((DpSaturn *)m->impl)->runtime.state.cpu;
    dp_regstate_clear(out);
    for (unsigned i = 0; i < 16; i++) {
        out->v[i] = c->r[i];
        out->known[i] = 15;
    }
    return 1;
}

static uint8_t data_dest(DpMachine *m, uint32_t addr)
{
    (void)m;
    const uint32_t a = saturn_physical(addr);
    if (a - SATURN_VDP1 < 0xc0000 || a - SATURN_VDP2 < 0x80000) return DP_DEST_VRAM;
    if (a - 0x05f00000u < 0x1000) return DP_DEST_CRAM;
    if (a - 0x05a00000u < 0x80000) return DP_DEST_SAMPLE;
    if (a - 0x05b00000u < 0x1000) return DP_DEST_MUSIC;
    if (a - 0x00180000u < 0x10000) return DP_DEST_SRAM;
    return DP_DEST_NONE;
}

static void bus_access(void *context, SaturnAccess access, uint32_t addr, uint8_t value)
{
    DpSaturn *s = context;
    DpMachine *m = &s->machine;
    const DpObservers *o = s->observers;
    { static int ct = -1; if (ct < 0) ct = getenv("DP_SATURN_TRACE_CD") != NULL;
      if (access == SATURN_WRITE && saturn_physical(addr) == 0x05890018u && value == 0x70) atomic_store_explicit(&g_trace_armed, 1, memory_order_relaxed);
      if (ct && access != SATURN_FETCH && (saturn_physical(addr) >> 16) == 0x0589) fprintf(stderr, "C %c %08x %02x pc=%08x\n", access == SATURN_WRITE ? 'W' : 'R', saturn_physical(addr), value, s->runtime.state.cpu.pc); }
    if (s->tvstat_armed && access == SATURN_READ && (saturn_physical(addr) & ~1u) == SATURN_VDP2_REGS + 4) s->tvstat_seen = 1;
    if (access == SATURN_WRITE) {
        const int64_t i = ram_index(m, addr);
        if (i >= 0 && (s->source[i] & ORIGINAL) && fetch(m, addr) != value)
            source_set(m, (uint32_t)i, 0);
        if (o && o->on_write) o->on_write(s->user, addr, value);
        else if (i >= 0 && fetch(m, addr) != value) source_set(m, (uint32_t)i, 0);
    } else if (o && access == SATURN_READ && o->on_read) {
        o->on_read(s->user, addr, value);
    } else if (o && access == SATURN_FETCH) {
        if (!(addr & 1) && o->on_step) o->on_step(s->user, addr, value, 0);
        const int64_t index = rom_index(m, addr);
        if (index >= 0 && o->on_rom)
            o->on_rom(s->user, (uint32_t)index, addr & 1 ? DP_ROM_FETCH : DP_ROM_OPCODE);
    }
}

static void bus_copy(void *context, uint32_t src, uint32_t dst, unsigned width)
{
    DpSaturn *s = context;
    DpMachine *m = &s->machine;
    const DpObservers *o = s->observers;
    if (o && o->on_copy)
        o->on_copy(s->user, src, width, data_dest(m, dst) == DP_DEST_VRAM ? DP_COPY_GB_VRAM : DP_COPY_DMA);
    uint32_t source[4];
    for (unsigned i = 0; i < width; i++) {
        const int64_t index = ram_index(m, src + i);
        const int64_t disc = disc_rom_index(s, src + i);
        source[i] = disc >= 0 ? ORIGINAL | (uint32_t)(disc + 1) : index >= 0 ? source_get(m, (uint32_t)index) : 0;
    }
    for (unsigned i = 0; i < width; i++) {
        const int64_t index = ram_index(m, dst + i);
        if (index >= 0 && (disc_rom_index(s, src) >= 0 || fetch(m, src + i) != fetch(m, dst + i)))
            source_set(m, (uint32_t)index, source[i]);
        else if (index >= 0 && !(s->source[index] & ORIGINAL))
            source_set(m, (uint32_t)index, source[i]);
    }
}

static uint64_t irq_ready(void *user, DpMachine *m)
{
    (void)user;
    const int irq = saturn_irq_ready(&((DpSaturn *)m->impl)->runtime);
    return irq < 0 ? 0 : UINT64_C(1) << irq;
}

static int irq_alt(void *user, DpMachine *m, unsigned source, unsigned delay, uint8_t *snapshot)
{
    DpSaturn *s = m->impl;
    if (!(irq_ready(user, m) & (UINT64_C(1) << source))) return 0;
    s->runtime.state.irq_hold = delay;
    save(m, snapshot);
    s->runtime.state.irq_hold = 0;
    return 1;
}

// Technique 2 (event-register probes): an instruction that reads VDP2 TVSTAT forks on the statuses the video
// timing can present (idle, VBlank, HBlank, both).  The machine's own cadence needs ~400k cycles to reach VBlank,
// far past a path's loop cap, so a wait-for-VBlank loop would never see it.
static int event_probe(void *user, DpMachine *m, uint32_t pc, const uint8_t *bytes, unsigned k, uint8_t *snapshot)
{
    (void)user; (void)pc; (void)bytes;
    static const uint8_t status[] = {0x00, 0x08, 0x04, 0x0c, 0x01, 0x02};   // + PAL and ODD-field flags
    DpSaturn *s = m->impl;
    if (k >= sizeof status) return 0;
    uint8_t *pre = dp_mach_snapshot(m);
    if (!pre) return 0;
    const DpObservers *observers = s->observers;
    s->observers = NULL;
    s->tvstat_armed = 1; s->tvstat_seen = 0;
    run(m);
    s->tvstat_armed = 0;
    s->observers = observers;
    const int hit = s->tvstat_seen;
    if (hit && k == 0 && getenv("DP_SATURN_TRACE")) fprintf(stderr, "P tvstat read at %08x\n", pc);
    m->load(m, pre);
    if (hit) {
        saturn_poke(&s->runtime, SATURN_VDP2_REGS + 5, status[k]);
        m->save(m, snapshot);
        m->load(m, pre);
    }
    free(pre);
    return hit;
}

const DpPlatformHooks *dp_saturn_hooks(void)
{
    static const DpPlatformHooks hooks = {
        .event_probe = event_probe,
        .irq_source_count = SATURN_IRQ_COUNT, .irq_source_ready = irq_ready,
        .irq_source_alt = irq_alt,
    };
    return &hooks;
}

static uint64_t frame(DpMachine *m)
{
    return ((DpSaturn *)m->impl)->runtime.state.frame;
}

// DSY1 blocks the oracles (Yabause libretro, BizHawk Saturnus) also write: HWRAM, LWRAM, VDP2 VRAM and colour RAM.
static unsigned domains(DpMachine *m, DpDomain *out, unsigned max)
{
    const SaturnState *hw = &((DpSaturn *)m->impl)->runtime.state;
    static uint8_t cdlog[4112], irqlog[4112], irqlog68[4112];
    saturn_irqlog_export(&((DpSaturn *)m->impl)->runtime, 0, irqlog);
    saturn_irqlog_export(&((DpSaturn *)m->impl)->runtime, 1, irqlog68);   // interrupts taken by every CPU: clock, pc, vector, source, cpu, level
    saturn_cd_export_log(&((DpSaturn *)m->impl)->runtime, cdlog);   // CD block commands and responses, as the oracle patch exports them
    static uint8_t sh2[2][0x60];   // master and slave registers, bus order: r0-r15 pc pr sr gbr vbr mach macl
    for (int k = 0; k < 2; k++) {
        const SaturnCpu *c = k ? &hw->slave.cpu : &hw->cpu;
        uint32_t w[24] = { 0 };
        for (int i = 0; i < 16; i++) w[i] = c->r[i];
        w[16] = c->pc; w[17] = c->pr; w[18] = c->sr; w[19] = c->gbr; w[20] = c->vbr; w[21] = c->mach; w[22] = c->macl;
        for (int i = 0; i < 24; i++) for (int b = 0; b < 4; b++) sh2[k][i * 4 + b] = (uint8_t)(w[i] >> (24 - 8 * b));
    }
    static uint8_t image[320 * 224 * 3];   // the renderer's output cropped to 320x224, RGB888, as the oracle's "image"
    {
        static uint32_t argb[704 * 512];
        unsigned w = 0, h = 0;
        memset(image, 0, sizeof image);
        if (saturn_render(&((DpSaturn *)m->impl)->runtime, argb, &w, &h) == 0)   // 0 = drawn, -1 = display off (black)
            for (unsigned y = 0; y < 224 && y < h; y++) for (unsigned x = 0; x < 320 && x < w; x++) {
                const uint32_t p = argb[y * w + x]; uint8_t *o = image + (y * 320 + x) * 3;
                o[0] = (uint8_t)(p >> 16); o[1] = (uint8_t)(p >> 8); o[2] = (uint8_t)p;
            }
    }
    const DpDomain d[17] = { { "wram", hw->wram + SATURN_WRAM_SIZE, SATURN_WRAM_SIZE }, { "lram", hw->wram, SATURN_WRAM_SIZE },
                            { "vram", hw->vdp2, sizeof hw->vdp2 }, { "cram", hw->cram, sizeof hw->cram }, { "cdlog", cdlog, sizeof cdlog },
                            { "sound", (uint8_t *)hw->sound, sizeof hw->sound },
                            { "vdp2reg", (uint8_t *)hw->vdp2_regs, sizeof hw->vdp2_regs }, { "vdp1", hw->vdp1, sizeof hw->vdp1 }, { "vdp1reg", hw->vdp1_regs, sizeof hw->vdp1_regs },
                            { "sh2", sh2[0], sizeof sh2[0] }, { "sh2s", sh2[1], sizeof sh2[1] }, { "scu", hw->scu, sizeof hw->scu },
                            { "smpc", hw->smpc, sizeof hw->smpc }, { "scsp", hw->scsp, sizeof hw->scsp }, { "image", image, sizeof image }, { "irqlog", irqlog, sizeof irqlog }, { "irqlog68", irqlog68, sizeof irqlog68 } };
    unsigned n = max < 17 ? max : 17;
    for (unsigned i = 0; i < n; i++) out[i] = d[i];
    return n;
}

// one video frame: instructions until the frame counter advances (no pad is modelled yet, the input mask is ignored)
static int advance_frame(DpMachine *m, int draw)
{
    (void)draw;
    const uint64_t start = frame(m);
    while (frame(m) == start)
        if (!run(m)) return 0;
    {   // DEEPEEL_SAT_WRAMDUMP=FILE with DEEPEEL_SAT_WRAMDUMP_FRAME=N: raw work RAM (LWRAM then HWRAM) and slave pc at frame N (diagnostic)
        const char *wf = getenv("DEEPEEL_SAT_WRAMDUMP");
        if (wf && getenv("DEEPEEL_SAT_WRAMDUMP_FRAME") && frame(m) == (uint64_t)atol(getenv("DEEPEEL_SAT_WRAMDUMP_FRAME"))) {
            const SaturnState *hw = &((DpSaturn *)m->impl)->runtime.state;
            FILE *o = fopen(wf, "wb"); if (o) { fwrite(hw->wram, 1, sizeof hw->wram, o); fclose(o); }
            fprintf(stderr, "dump f%llu master pc=%08x pr=%08x slave pc=%08x pr=%08x stop=%d/%d\n", (unsigned long long)frame(m), (unsigned)hw->cpu.pc, (unsigned)hw->cpu.pr, (unsigned)hw->slave.cpu.pc, (unsigned)hw->slave.cpu.pr, (int)hw->cpu.stop, (int)hw->slave.cpu.stop);
        }
    }
    static int pc_trace = -1;   // DEEPEEL_SAT_PC=N: the master SH-2 PC at the end of every N-th frame (diagnostic)
    if (pc_trace < 0) pc_trace = getenv("DEEPEEL_SAT_PC") ? atoi(getenv("DEEPEEL_SAT_PC")) : 0;
    if (pc_trace > 0 && frame(m) % (unsigned)pc_trace == 0)
        { const SaturnCpu *c = &((DpSaturn *)m->impl)->runtime.state.cpu; { const SaturnCd *cb = &((DpSaturn *)m->impl)->runtime.state.cdb; fprintf(stderr, "cd hirq=%04x st=%02x buf=%u pend=%u pendfad=%x fad=%x ", cb->hirq, cb->status, (unsigned)cb->buf_count, (unsigned)cb->pend_count, (unsigned)cb->pend_fad, (unsigned)cb->fad); } fprintf(stderr, "frame %llu pc=%08x r4=%08x r5=%08x r14=%08x sp=%08x\n", (unsigned long long)frame(m), (unsigned)c->pc, (unsigned)c->r[4], (unsigned)c->r[5], (unsigned)c->r[14], (unsigned)c->r[15]); }
    return 1;
}

static unsigned events(DpMachine *m, DpEvent *out, unsigned max)
{
    SaturnState *hw = &((DpSaturn *)m->impl)->runtime.state;
    unsigned n = hw->ev_n < max ? hw->ev_n : max;
    for (unsigned i = 0; i < n; i++)
        out[i] = (DpEvent){ hw->ev[i][0], DP_EV_IRQ, (uint16_t)hw->ev[i][1], hw->ev[i][3], hw->ev[i][2] };
    hw->ev_n = 0;
    return n;
}

static void set_input(DpMachine *m, uint32_t mask) { DpSaturn *s = m->impl; s->runtime.state.pad[0] = (uint16_t)mask; }   // port 1; bit layout in saturn.h

// Generic watch picture: the on-demand VDP renderer reads the machine without changing it, so watch(on) needs no state.
static void watch_picture(DpMachine *m, int on) { (void)m; (void)on; }

static int render_picture(DpMachine *m, uint32_t *argb, unsigned cap, int *w, int *h)
{
    if (cap < SATURN_VDP_MAX_W * SATURN_VDP_MAX_H) return 0;
    unsigned uw, uh;
    saturn_render(&((DpSaturn *)m->impl)->runtime, argb, &uw, &uh);  // Display-off frames are valid black frames.
    *w = (int)uw; *h = (int)uh;
    return 1;
}

static void observe(DpMachine *m, const DpObservers *obs, void *user)
{
    DpSaturn *s = m->impl;
    s->observers = obs;
    s->user = user;
}

static void close_machine(DpMachine *m)
{
    free(m->impl);
}

static DpMachine *clone_machine(DpMachine *m, unsigned worker)
{
    (void)worker;
    const DpSaturn *root = m->impl;
    DpMachine *copy = dp_machine_saturn(root->image);
    if (copy) {
        DpSaturn *s = copy->impl;
        s->shared_stops = root->shared_stops;
        s->shared_dma_unsupported = root->shared_dma_unsupported;
    }
    return copy;
}

static void hle_write32(void *context, uint32_t address, uint32_t value)
{
    Saturn *r = context;
    for (unsigned i = 0; i < 4; i++) saturn_poke(r, address + i, (uint8_t)(value >> (24 - i * 8)));
}

static const uint8_t *g_bios;
static size_t g_bios_size;
void dp_saturn_set_bios(const uint8_t *bios, size_t size) { g_bios = bios; g_bios_size = size; }

// DP_SATURN_HWTRACE=file: every CPU/DMA access to a hardware register as 20-byte little-endian records {frame, pc, addr, value, info},
// info = write | width << 8 | cpu << 16 (the same layout the patched Yabause oracle writes with YB_HWTRACE): see src/core/desync_hw.c.
static FILE *g_hwtrace;
static int hw_region(uint32_t a)
{
    if (a >= 0xfffffe00u) return 1;
    if ((a >> 29) != 0 && (a >> 29) != 1 && (a >> 29) != 5) return 0;
    a &= 0x1fffffffu;
    return (a >= 0x00100000u && a < 0x00180000u) || (a >= 0x01000000u && a < 0x02000000u) || (a >= 0x05800000u && a < 0x05900000u) ||
           (a >= 0x05b00000u && a < 0x05c00000u) || (a >= 0x05d00000u && a < 0x05d00020u) || (a >= 0x05f80000u && a < 0x05fc0000u) ||
           (a >= 0x05fe0000u && a < 0x05ff0000u);
}
static void hw_probe(void *user, int write, uint32_t addr, unsigned width, uint32_t value, uint32_t pc, int slave)
{
    const DpSaturn *s = user;
    static uint32_t ww = 1;   // DEEPEEL_SAT_WATCHW=hex: log every write that overlaps the 4 bytes at this physical address (diagnostic)
    if (ww == 1) ww = getenv("DEEPEEL_SAT_WATCHW") ? (uint32_t)strtoul(getenv("DEEPEEL_SAT_WATCHW"), NULL, 16) : 0;
    if (ww && write && (addr & 0x1fffffffu) + width > ww && (addr & 0x1fffffffu) < ww + 4)
        fprintf(stderr, "wwatch frame=%llu pc=%08x W%u %08x <- %08x\n", (unsigned long long)s->runtime.state.frame, pc, width, addr, value);
    static int sr = -1; if (sr < 0) sr = getenv("DEEPEEL_SAT_WATCHSND") != NULL;   // log the distinct (pc, address) reads of sound RAM / SCSP after frame 950
    if (sr && !write && !slave && s->runtime.state.frame >= 950 && (addr & 0x1fe00000u) == 0x05a00000u) {
        static uint32_t seen[4096][2]; static unsigned ns; int hit = 0;
        for (unsigned i = 0; i < ns; i++) if (seen[i][0] == pc && seen[i][1] == addr) { hit = 1; break; }
        if (!hit && ns < 4096) { seen[ns][0] = pc; seen[ns++][1] = addr; fprintf(stderr, "sndread frame=%llu pc=%08x R%u %08x -> %08x\n", (unsigned long long)s->runtime.state.frame, pc, width, addr, value); }
    }
    if (!g_hwtrace || !hw_region(addr)) return;
    const uint32_t rec[5] = { (uint32_t)s->runtime.state.frame, pc, addr, value, (uint32_t)write | width << 8 | (slave ? 1u << 16 : 0u) };
    fwrite(rec, 4, 5, g_hwtrace);
}

DpMachine *dp_machine_saturn(const SaturnImage *image)
{
    DpSaturn *s = calloc(1, sizeof *s);
    if (s) { s->runtime.bios = g_bios; s->runtime.bios_size = g_bios_size; }
    if (!s || !saturn_boot(&s->runtime, image)) { free(s); return NULL; }
    if (!g_bios) {   // no BIOS image: HLE boot state
        dp_saturn_hle_seed(&s->runtime, hle_write32);
        s->runtime.state.cpu.vbr = 0x06000000u;   // the BIOS points VBR at its HWRAM vector table (the dumped work area)
        s->runtime.state.cpu.sr = 0;   // the BIOS hands over with interrupts enabled: IP.BIN saves and restores SR around its SCU mask updates and then waits for a V-Blank counter
    }
    s->image = image;
    s->shared_stops = s->stops;
    s->shared_dma_unsupported = &s->dma_unsupported;
    s->machine = (DpMachine){
        .name = "saturn", .plat = dp_saturn_platform(), .isa = dp_isa_sh2(),
        .code_base = image->base, .linear = 1, .impl = s, .observed_fetch = 1,
        .work_ram_base = SATURN_WRAM_H, .work_ram_len = SATURN_WRAM_SIZE,
        .ram_size = RAM_SIZE, .ram_view_len = RAM_SIZE, .ram_view = ram_view,
        .ram_index = ram_index, .ram_addr = ram_addr, .ram_source = source_get,
        .ram_source_set = source_set, .data_dest = data_dest,
        .state_bytes = bytes, .save = save, .load = load, .rom_index = rom_index,
        .fetch = fetch, .poke = poke, .pc = pc, .set_pc = set_pc,
        .run = run, .invert_condition = alternate, .get_regs = get_regs,
        .ctx_reg_hash = ctx_hash, .state_hash = state_hash, .observe = observe, .frame = frame, .watch = watch_picture, .render = render_picture,
        .input_bits = 0x1FFFu, .dump_dsy = NULL, .domains = domains, .events = events, .advance_frame = advance_frame, .set_input = set_input,
        .clone = clone_machine, .close = close_machine,
    };
    s->runtime.observe = bus_access;
    s->runtime.copy = bus_copy;
    s->runtime.user = s;
    if (!g_hwtrace && getenv("DP_SATURN_HWTRACE")) g_hwtrace = fopen(getenv("DP_SATURN_HWTRACE"), "wb");
    if (g_hwtrace || getenv("DEEPEEL_SAT_WATCHW") || getenv("DEEPEEL_SAT_WATCHSND")) s->runtime.probe = hw_probe;
    for (unsigned i = 0; i < image->count; i++) {
        const SaturnSegment *seg = &image->segments[i];
        const uint32_t start = (uint32_t)ram_index(&s->machine, seg->addr);
        for (uint32_t off = 0; off < seg->size; off++)
            source_set(&s->machine, start + off, ORIGINAL | (seg->addr - image->base + off + 1));
    }
    return &s->machine;
}

void dp_saturn_report(DpMachine *m, FILE *out)
{
    const DpSaturn *s = m->impl;
    const SaturnImage *image = s->image;
    fprintf(out, "Saturn boot image: base=%08" PRIx32 " entry=%08" PRIx32 " size=%zu\n",
            image->base, image->entry, image->size);
    for (unsigned i = 0; i < image->count; i++) {
        const SaturnSegment *seg = &image->segments[i];
        fprintf(out, "  area offset=0x%" PRIx32 " bytes=%" PRIu32 " file_offset=0x%" PRIx64
                " sector=%u header=%u\n", seg->addr - image->base, seg->size,
                seg->file_offset, image->sector_size, image->sector_header);
    }
    const uint64_t dma = atomic_load_explicit(s->shared_dma_unsupported, memory_order_relaxed);
    fprintf(out, "  unsupported SCU DMA requests: %" PRIu64 "\n", dma);
    fprintf(out, "  CD block: disc %s, %" PRIu32 " commands, %" PRIu32 " unhandled (last %02" PRIx32 ")\n",
            image->disc ? "present" : "absent", atomic_load_explicit(&g_cd_commands_max, memory_order_relaxed), s->runtime.state.cdb.unhandled,
            s->runtime.state.cdb.last_unhandled);
    for (unsigned i = SATURN_SLEEP; i <= SATURN_ADDRESS_ERROR; i++) {
        const uint64_t n = atomic_load_explicit(&s->shared_stops[i], memory_order_relaxed);
        if (n) fprintf(out, "  stop %s: %" PRIu64 "\n", saturn_stop_name(i), n);
    }
    fprintf(out, "  last stop pc: %08" PRIx32 " (fault pc %08" PRIx32 ", pr %08" PRIx32 ", previous pc %08" PRIx32 ")\n", atomic_load_explicit(&g_last_stop_pc, memory_order_relaxed),
            atomic_load_explicit(&g_last_fault_pc, memory_order_relaxed), atomic_load_explicit(&g_last_pr, memory_order_relaxed), atomic_load_explicit(&g_last_prev_pc, memory_order_relaxed));
}
