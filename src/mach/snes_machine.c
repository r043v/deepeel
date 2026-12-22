#include "../core/dpmachine.h"
#include "../core/desync.h"
#include "../core/domain_map.h"
#include "../core/timing_trace.h"
#include "../core/dpmovie.h"
#include "../platform/platform.h"
#include "snes.h"
#include "snes_header.h"

static const DpIoReg snes_regs[] = {
    {0x2100, 0x2103, "PPU_DISPLAY_OAM", "video", 2, DP_IMPL_MODELLED},
    {0x2104, 0x2104, "OAMDATA", "video", 2, DP_IMPL_MODELLED},
    {0x2105, 0x2115, "PPU_BG_VRAM", "video", 2, DP_IMPL_MODELLED},
    {0x2116, 0x2119, "VRAM_ADDRESS_DATA", "video", 2, DP_IMPL_MODELLED},
    {0x211a, 0x2120, "MODE7", "video", 2, DP_IMPL_MODELLED},
    {0x2121, 0x2122, "CGRAM", "video", 2, DP_IMPL_MODELLED},
    {0x2123, 0x2133, "PPU_WINDOW_COMPOSITION", "video", 2, DP_IMPL_MODELLED},
    {0x2134, 0x213f, "PPU_READ", "video", 1, DP_IMPL_MODELLED},
    {0x2140, 0x217f, "APUIO", "sound", 3, DP_IMPL_MODELLED},
    {0x2180, 0x2183, "WRAM_PORT", "system", 3, DP_IMPL_MODELLED},
    {0x2200, 0x221f, "SA1_CONTROL", "coprocessor", 2, DP_IMPL_MODELLED},
    {0x2220, 0x2223, "SA1_ROM_MAP", "mapper", 2, DP_IMPL_MODELLED},
    {0x2224, 0x222a, "SA1_RAM_MAP", "mapper", 2, DP_IMPL_MODELLED},
    {0x2230, 0x2239, "SA1_DMA", "dma", 2, DP_IMPL_MODELLED},
    {0x223f, 0x223f, "SA1_BITMAP_FORMAT", "coprocessor", 2, DP_IMPL_MODELLED},
    {0x2240, 0x224f, "SA1_BITMAP_REGS", "dma", 2, DP_IMPL_MODELLED},
    {0x2250, 0x225b, "SA1_MATH_BITSTREAM", "coprocessor", 2, DP_IMPL_MODELLED},
    {0x2300, 0x230f, "SA1_STATUS_RESULT", "coprocessor", 1, DP_IMPL_MODELLED},
    {0x3000, 0x32ff, "SUPERFX_REGISTERS", "coprocessor", 3, DP_IMPL_MODELLED},
    {0x4016, 0x4017, "JOYPAD_SERIAL", "input", 3, DP_IMPL_MODELLED},
    {0x4200, 0x4200, "NMITIMEN", "interrupt", 2, DP_IMPL_MODELLED | DP_IMPL_IRQ},
    {0x4201, 0x4206, "CPU_IO_MATH", "system", 2, DP_IMPL_MODELLED},
    {0x4207, 0x420a, "IRQ_COMPARE", "interrupt", 2, DP_IMPL_MODELLED | DP_IMPL_IRQ},
    {0x420b, 0x420c, "DMA_ENABLE", "dma", 2, DP_IMPL_MODELLED},
    {0x420d, 0x420d, "MEMSEL", "system", 2, DP_IMPL_MODELLED},
    {0x4210, 0x4212, "IRQ_VIDEO_STATUS", "interrupt", 1, DP_IMPL_MODELLED},
    {0x4213, 0x4217, "CPU_IO_MATH_RESULT", "system", 1, DP_IMPL_MODELLED},
    {0x4218, 0x421f, "JOYPAD_AUTO", "input", 1, DP_IMPL_MODELLED},
    {0x4300, 0x437f, "DMA_CHANNELS", "dma", 3, DP_IMPL_MODELLED},
    {0x4800, 0x4801, "SDD1_DMA_ENABLE", "coprocessor", 2, DP_IMPL_MODELLED},
    {0x4804, 0x4807, "SDD1_MMC", "mapper", 2, DP_IMPL_MODELLED},
};

static const DpPlatform snes_platform = {
    .name = "SNES (65C816)",
    .io_regs = snes_regs, .io_reg_count = sizeof snes_regs / sizeof *snes_regs,
};

static const DpObservers *observers;
static void *observer_user;
typedef struct { unsigned reset_delay; uint16_t pad; } MovieState;
static MovieState input;
static int instruction_executed;
static unsigned movie_boundary;
static unsigned reset_master_clocks;

static void bus_rom(void *user, uint32_t index, unsigned kind) {
    if (kind == SNES_ROM_SA1) return;
    observers->on_rom(user, index, kind == SNES_ROM_OPCODE ? DP_ROM_OPCODE :
                                   kind == SNES_ROM_FETCH ? DP_ROM_FETCH :
                                   kind == SNES_ROM_VRAM ? DP_ROM_VRAM : DP_ROM_READ);
}

static void sa1_access(void *user, snes_sa1_space_t space, uint32_t index,
                       snes_sa1_access_t kind, uint8_t value) {
    (void)value;
    if (space == SNES_SA1_ROM && kind != SNES_SA1_WRITE)
        observers->on_rom(user, index, kind == SNES_SA1_FETCH ? DP_ROM_FETCH : DP_ROM_READ);
}

static uint64_t frame(DpMachine *m) {
    (void)m;
    return machine.frames - (machine.frame_phase != 0 &&
           (!movie_boundary || machine.scanline < movie_boundary));
}

static DpTimingTrace timing;
static int trace_cpu_rows;
static uint32_t *timing_watch;
static size_t timing_watch_count;
static int timing_watch_all;   /* DEEPEEL_DSY_TIMING_WATCH=all: every observed bus access, as the cycle-level trace */

static void init_timing_watch(void) {
    const char *list = getenv("DEEPEEL_DSY_TIMING_WATCH");
    if (!timing.file || !list || timing_watch) return;
    if (!strcmp(list, "all")) { timing_watch_all = 1; return; }
    size_t count = 1;
    for (const char *p = list; *p; ++p)
        count += *p == ',';
    timing_watch = malloc(count * sizeof *timing_watch);
    if (!timing_watch) abort();
    while (*list) {
        char *end;
        unsigned long addr = strtoul(list, &end, 0);
        if (end == list || addr > 0xffffff || (*end && *end != ',')) break;
        timing_watch[timing_watch_count++] = (uint32_t)addr;
        list = *end ? end + 1 : end;
    }
}

static int32_t timing_cpu_clock(void) {
    return 6 * (int32_t)(machine.cpu.cycles + machine.dma_stolen -
                         machine.line_start) + (int32_t)machine.cpu.slow;
}

static void trace_bus(uint32_t addr, uint8_t value, int write) {
    int32_t clock = timing_cpu_clock();
    if (machine.s9x_idle_skip) clock += machine.cpu.s9x_rest_clock;
    dp_timing_write(&timing, (uint32_t)frame(NULL) + 1, machine.scanline, write ? "write" : "read",
                    clock, 0, addr, -1, value, 0, 0, 0, machine.smp.ports_out, "");
}

static void observe_bus(void *user, uint32_t addr, uint8_t value, int write) {
    if (!observers) return;
    if (write && observers->on_write) observers->on_write(user, addr, value);
    if (!write && observers->on_read) observers->on_read(user, addr, value);
}

static int timing_watches(uint32_t addr) {
    if (timing_watch_all) return 1;
    for (size_t i = 0; i < timing_watch_count; ++i)
        if (addr == timing_watch[i]) return 1;
    return 0;
}

static void bus_memory(void *user, uint32_t addr, uint8_t value, int write) {
    observe_bus(user, addr, value, write);
    if (timing_watches(addr)) trace_bus(addr, value, write);
}

static void hist_io(uint16_t addr, uint8_t value, int write);
static void hist_dma(unsigned channel, uint32_t abus, uint32_t bytes, unsigned mode);
static void bus_io(void *user, uint16_t addr, uint8_t value, int write) {
    hist_io(addr, value, write);
    observe_bus(user, addr, value, write);
    if (observers && observers->on_io) observers->on_io(user, addr, value, write);
    if ((!timing_watch_count && !timing_watch_all) || timing_watches(addr)) trace_bus(addr, value, write);
}

static void bus_dma(void *user, unsigned channel, uint32_t abus, uint8_t bbus, uint32_t bytes, unsigned mode) {
    hist_dma(channel, abus, bytes, mode);
    if (observers && observers->on_copy) {
        /* Pack channel (bits 0..2), DMAP/HDMA mode (bits 3..11), and B-bus register $21xx (bits 12..19). */
        const unsigned meta = (channel & 7u) | ((mode & 0x1FFu) << 3) | ((unsigned)bbus << 12);
        observers->on_copy(user, abus, bytes, meta);
    }
}

/* Always-on hardware history: the last instructions (with registers), register accesses and DMA
 * transfers, kept outside the machine state (diagnostic only) and dumped with every saved state
 * and every divergence.  DEEPEEL_HISTORY_EVENTS sets the ring size (power of two, 0 = off). */
typedef struct {
    uint32_t frame;
    uint16_t line;
    int16_t clock;
    uint8_t kind, val, p, dbr;
    uint32_t addr;
    uint16_t a, x, y, sp, dp;
    uint8_t emu, op;
    uint32_t aux;
} HistRec;
enum { HIST_CPU = 1, HIST_IO = 2, HIST_DMA = 3 };
static HistRec *hist;
static uint32_t hist_mask, hist_head;
static int hist_init_done;

static void hist_init(void) {
    if (hist_init_done) return;
    hist_init_done = 1;
    const char *e = getenv("DEEPEEL_HISTORY_EVENTS");
    unsigned long n = e ? strtoul(e, NULL, 0) : 1ul << 20;
    if (!n) return;
    while (n & (n - 1)) n &= n - 1;   /* round down to a power of two */
    hist = calloc(n, sizeof *hist);
    hist_mask = hist ? (uint32_t)n - 1 : 0;
}

static inline HistRec *hist_next(uint8_t kind, uint32_t addr, int32_t clock) {
    HistRec *r = &hist[hist_head++ & hist_mask];
    r->frame = (uint32_t)frame(NULL) + 1;
    r->line = machine.scanline;
    r->clock = (int16_t)clock;
    r->kind = kind;
    r->addr = addr;
    return r;
}

static void hist_cpu(void *user, uint32_t pc, uint8_t op, int32_t clock, uint16_t a, uint16_t x,
                     uint16_t y, uint16_t sp, uint8_t p, uint8_t dbr, uint16_t dp, uint8_t emu) {
    (void)user;
    HistRec *r = hist_next(HIST_CPU, pc, clock);
    r->op = op; r->a = a; r->x = x; r->y = y; r->sp = sp; r->p = p; r->dbr = dbr; r->dp = dp; r->emu = emu;
}

static void hist_io(uint16_t addr, uint8_t value, int write) {
    if (!hist) return;
    HistRec *r = hist_next(HIST_IO, addr, timing_cpu_clock());
    r->val = value; r->aux = (uint32_t)write;
}

static void hist_dma(unsigned channel, uint32_t abus, uint32_t bytes, unsigned mode) {
    if (!hist) return;
    HistRec *r = hist_next(HIST_DMA, abus, timing_cpu_clock());
    r->val = (uint8_t)channel; r->aux = bytes; r->dp = (uint16_t)mode;
}

static int history_dump(DpMachine *m, const char *path) {
    (void)m;
    if (!hist || !path) return 0;
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    const char *max = getenv("DEEPEEL_HISTORY_DUMP_MAX");
    uint32_t cap = hist_mask + 1, count = hist_head < cap ? hist_head : cap;
    const unsigned long limit = max ? strtoul(max, NULL, 0) : 200000ul;
    if (limit && count > limit) count = (uint32_t)limit;
    fprintf(f, "seq\tframe\tline\tclock\tunit\taddr\top_or_val\ta\tx\ty\tsp\tp\tdbr\tdp\temu\taux\n");
    for (uint32_t i = hist_head - count; i != hist_head; i++) {
        const HistRec *r = &hist[i & hist_mask];
        if (r->kind == HIST_CPU)
            fprintf(f, "%u\t%u\t%u\t%d\tcpu\t%06x\t%02x\t%04x\t%04x\t%04x\t%04x\t%02x\t%02x\t%04x\t%u\t\n",
                    i, r->frame, r->line, r->clock, r->addr, r->op, r->a, r->x, r->y, r->sp, r->p, r->dbr, r->dp, r->emu);
        else if (r->kind == HIST_IO)
            fprintf(f, "%u\t%u\t%u\t%d\t%s\t%04x\t%02x\t\t\t\t\t\t\t\t\t\n",
                    i, r->frame, r->line, r->clock, r->aux ? "io-w" : "io-r", r->addr, r->val);
        else
            fprintf(f, "%u\t%u\t%u\t%d\tdma\t%06x\tch%u\t\t\t\t\t\t\t%04x\t\t%u\n",
                    i, r->frame, r->line, r->clock, r->addr, r->val, r->dp, r->aux);
    }
    return fclose(f) == 0;
}

static void cpu_timing(void *user, uint32_t pc, uint8_t op, int32_t clock,
                       uint16_t a, uint16_t x, uint16_t y, uint16_t sp) {
    (void)user;
    const uint32_t movie_frame = (uint32_t)frame(NULL) + 1;
    if (movie_frame < timing.first || movie_frame > timing.last) return;
    char state[96];
    snprintf(state, sizeof state, "wait_counter=%u wait_marked=%d nmi=%u irq=%u",
             machine.cpu_wait_counter, machine.cpu_wait_addr != 0,
             (unsigned)machine.cpu.nmi_pending, (unsigned)machine.cpu.irq_line);
    dp_timing_write(&timing, movie_frame, machine.scanline, "cpu", clock, 0,
                    pc, op, a, x, y, sp, machine.smp.ports_out, state);
}

static void smp_timing(void *user, int op, int32_t credit) {
    (void)user;
    const uint32_t movie_frame = (uint32_t)frame(NULL) + 1;
    if (movie_frame < timing.first || movie_frame > timing.last) return;
    const snes_smp_t *s = &machine.smp;
    const uint16_t *stage = machine.s9x_idle_skip ? s->wip_phase : s->timer_phase;
    const uint8_t *output = machine.s9x_idle_skip ? s->ram + 0xfd : s->timer_out;
    char state[128];
    snprintf(state, sizeof state,
             "timer_stage=%u/%u/%u timer_output=%u/%u/%u timer_enable=%u wait_counter=%u",
             stage[0], stage[1], stage[2], output[0], output[1], output[2],
             s->control & 7u, machine.smp_wait_counter);
    dp_timing_write(&timing, movie_frame, machine.scanline, "smp", timing_cpu_clock(), credit,
                    s->pc, op, s->a, s->x, s->y, s->sp, s->ports_out, state);
}

static void cpu_sink(void *user, uint32_t pc, uint8_t op, int32_t clock, uint16_t a, uint16_t x,
                     uint16_t y, uint16_t sp) {
    // the m0boy sink no longer carries P/DBR/DP/E: read them from the CPU state at the same instant
    if (hist) hist_cpu(user, pc, op, clock, a, x, y, sp, machine.cpu.p, machine.cpu.dbr, machine.cpu.d, machine.cpu.e);
    if (trace_cpu_rows) cpu_timing(user, pc, op, clock, a, x, y, sp);
}

static void observe(DpMachine *m, const DpObservers *hooks, void *user) {
    (void)m;
    hist_init();
    dp_timing_init(&timing);
    init_timing_watch();
    const int trace_instructions = timing.file && !getenv("DEEPEEL_DSY_TIMING_WATCH_ONLY");
    trace_cpu_rows = trace_instructions;
    observers = hooks;
    observer_user = user;
    snes_sinks = (snes_sinks_t){.ctx = user, .rom = hooks && hooks->on_rom ? bus_rom : NULL,
                               .wram = hooks || timing_watch_count || timing_watch_all ? bus_memory : NULL, .io = bus_io,
                               .dma = bus_dma,
                               .cpu_timing = hist || trace_instructions ? cpu_sink : NULL,
                               .smp_timing = trace_instructions ? smp_timing : NULL};
    snes_sa1_sinks = (snes_sa1_sinks_t){.ctx = user, .access = hooks && hooks->on_rom ? sa1_access : NULL};
}

void snes_trace_step(const snes_cpu_t *cpu, uint32_t pc, uint64_t context) {
    (void)context;
    instruction_executed = 1;
    if (observers && observers->on_step) {
        uint8_t op = cpu == &machine.cpu && machine.mdma_prefetched
                   ? machine.mdma_prefetch : snes_peek(pc);
        observers->on_step(observer_user, pc, op, 0);
    }
}

void snes_trace_dyn(const snes_cpu_t *cpu, uint32_t pc) { (void)cpu; (void)pc; }

static uint32_t state_bytes(DpMachine *m) { (void)m; return sizeof machine + sizeof input; }
static void save(DpMachine *m, uint8_t *buf) {
    (void)m;
    memcpy(buf, &machine, sizeof machine);
    memcpy(buf + sizeof machine, &input, sizeof input);
    memset(buf + offsetof(snes_t, cpu) + offsetof(snes_cpu_t, rom), 0, sizeof machine.cpu.rom);
    memset(buf + offsetof(snes_t, cpu) + offsetof(snes_cpu_t, wram), 0, sizeof machine.cpu.wram);
    memset(buf + offsetof(snes_t, sa1) + offsetof(snes_sa1_t, cpu) + offsetof(snes_cpu_t, rom), 0, sizeof machine.sa1.cpu.rom);
    memset(buf + offsetof(snes_t, sa1) + offsetof(snes_sa1_t, cpu) + offsetof(snes_cpu_t, wram), 0, sizeof machine.sa1.cpu.wram);
}
static void load(DpMachine *m, const uint8_t *buf) {
    (void)m;
    const uint8_t *rom = machine.cpu.rom, *sa1_rom = machine.sa1.cpu.rom;
    uint8_t *wram = machine.cpu.wram, *sa1_wram = machine.sa1.cpu.wram;
    memcpy(&machine, buf, sizeof machine);
    memcpy(&input, buf + sizeof machine, sizeof input);
    machine.cpu.rom = rom;
    machine.cpu.wram = wram;
    machine.sa1.cpu.rom = sa1_rom;
    machine.sa1.cpu.wram = sa1_wram;
}
static int64_t rom_index(DpMachine *m, uint32_t addr) { (void)m; return snes_rom_index(addr & 0xffffff); }
/* DSY captures keep the S-CPU's bus-visible PC. The explorer operates on
 * instruction addresses, including the opcode waiting behind MDMA. */
static uint32_t pc(DpMachine *m) {
    (void)m;
    return (uint32_t)machine.cpu.k << 16 | (uint16_t)(machine.cpu.pc - machine.mdma_prefetched);
}
static uint8_t fetch(DpMachine *m, uint32_t addr) {
    if (machine.mdma_prefetched && addr == pc(m)) return machine.mdma_prefetch;
    return snes_peek(addr & 0xffffff);
}
static void fetch_n(DpMachine *m, uint32_t addr, uint8_t *out, unsigned n) {
    /* A plain LoROM window is linear up to the end of its 32 KiB half-bank. */
    const snes_cpu_t *cpu = &machine.cpu;
    if (!machine.mdma_prefetched && !cpu->hirom && !cpu->exhirom &&
        !machine.sa1_attached && !machine.fx_attached && !machine.dsp1_attached &&
        !machine.sdd1_attached && n <= 0x8000u - (addr & 0x7fffu)) {
        const int32_t index = snes_rom_index(addr & 0xffffff);
        if (index >= 0 && n <= cpu->rom_bytes - (uint32_t)index) {
            memcpy(out, cpu->rom + index, n);
            return;
        }
    }
    for (unsigned i = 0; i < n; i++) out[i] = fetch(m, (addr & 0xff0000) | (uint16_t)(addr + i));
}
static void set_pc(DpMachine *m, uint32_t addr) {
    if (machine.mdma_prefetched && addr == pc(m)) return;
    machine.mdma_prefetch = machine.mdma_prefetched = 0;
    machine.cpu.k = addr >> 16;
    machine.cpu.pc = (uint16_t)addr;
}

static void movie_reset(void) {
    uint32_t frames = (uint32_t)frame(NULL);
    snes_reset();
    machine.cpu.slow += reset_master_clocks;
    machine.frames = frames;
    snes_set_joypad(input.pad);
}

static int render_steps;

static int step_with_render(DpMachine *m, int draw) {
    (void)m;
    instruction_executed = 0;
    snes_step_to_scanline_render(movie_boundary, draw);
    if (instruction_executed && input.reset_delay && !--input.reset_delay) movie_reset();
    machine.dsp.ring_r = machine.dsp.ring_w;
    return 1;
}

static int step(DpMachine *m) { return step_with_render(m, render_steps); }

static int advance_frame(DpMachine *m, int draw) {
    const uint64_t start = frame(m);
    while (frame(m) == start) {
        if (input.reset_delay) step_with_render(m, draw);
        else snes_run_to_scanline(movie_boundary, draw);
    }
    machine.dsp.ring_r = machine.dsp.ring_w;
    return 1;
}

static void set_input(DpMachine *m, uint32_t mask) {
    static const uint32_t keys[] = {
        DP_IN_B2, DP_IN_Y, DP_IN_SELECT, DP_IN_START, DP_IN_UP, DP_IN_DOWN,
        DP_IN_LEFT, DP_IN_RIGHT, DP_IN_B1, DP_IN_X, DP_IN_C, DP_IN_Z
    };
    uint16_t pad = 0;
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; i++)
        if (mask & keys[i]) pad |= 0x8000u >> i;
    input.pad = pad;
    if (mask & DP_MOVIE_RESET) {
        input.reset_delay = mask >> DP_MOVIE_RESET_DELAY_SHIFT;
        if (!input.reset_delay) movie_reset();
    }
    snes_set_joypad(pad);
}

static int render(DpMachine *m, uint32_t *argb, unsigned cap, int *w, int *h) {
    (void)m;
    if (cap < 256u * 224u) return 0;
    *w = 256; *h = 224;
    for (unsigned i = 0; i < 256u * 224u; i++) {
        const uint8_t *rgb = machine.screen + i * 3;
        argb[i] = 0xff000000u | (uint32_t)rgb[0] << 16 | (uint32_t)rgb[1] << 8 | rgb[2];
    }
    return 1;
}

static int length(uint8_t op) { return (int)snes_instruction_length(op, SNES_P_M | SNES_P_X); }
static int flow(const uint8_t *b, uint32_t addr, DpFlowInfo *out) {
    unsigned op = b[0];
    out->length = snes_instruction_length(op, machine.cpu.p);
    out->cond = -1;
    int irq = !machine.mdma_prefetched &&
              (machine.cpu.nmi_pending || (machine.cpu.irq_line && !(machine.cpu.p & SNES_P_I)));
    if ((op & 0x1f) == 0x10 && !irq && !machine.cpu.waiting && !machine.cpu.halted) {
        out->kind = DP_FLOW_COND;
        out->fall = 1;
        out->cond = op >> 5;
        out->target = (addr & 0xff0000) | (uint16_t)(addr + 2 + (int8_t)b[1]);
    }
    if (op == 0x40 || op == 0x60 || op == 0x6b) out->kind = DP_FLOW_RET;   // RTI, RTS, RTL
    return 1;
}

static int trap(const uint8_t *b) { return b[0] == 0x00 || b[0] == 0xdb; }   // BRK, STP (COP is a call games use)
// nonsense cuts: the I/O window of the system banks never holds code, and the stack lives in the low work RAM
static int cut_pc(DpMachine *m, uint32_t pc) { (void)m; return !(pc & 0x400000) && (pc & 0xffff) >= 0x2000 && (pc & 0xffff) < 0x6000; }
static int cut_sp(DpMachine *m) { (void)m; return machine.cpu.s >= 0x2000; }

static int invert(DpMachine *m, int cond) {
    (void)m;
    static const uint8_t flags[] = {SNES_P_N, SNES_P_V, SNES_P_C, SNES_P_Z};
    if ((unsigned)cond >= 8) return 0;
    machine.cpu.p ^= flags[(unsigned)cond / 2];
    return 1;
}

static int64_t ram_index(DpMachine *m, uint32_t addr) {
    (void)m;
    unsigned bank = addr >> 16, off = addr & 0xffff;
    if (bank == 0x7e || bank == 0x7f) return addr & 0x1ffff;
    return !(bank & 0x40) && off < 0x2000 ? (int64_t)off : -1;
}
static uint32_t ram_addr(DpMachine *m, uint32_t index) { (void)m; return 0x7e0000 + index; }
static const uint8_t *ram_view(DpMachine *m) { (void)m; return machine.wram; }

// Capture declaration (the machine is a singleton): everything lives in place in `machine`, the registers are packed by the map.
static void snes_declare(DpMachine *m, int boundary) {
    dp_dm_free(m->dmap);
    DpDomainMap *map = dp_dm_new();
    if (!map) { m->dmap = NULL; return; }
    const snes_cpu_t *c = &machine.cpu; const snes_smp_t *smp = &machine.smp;
    DpDm *z;
    dp_dm_bytes(dp_dm_domain(map, "wram"), "wram", machine.wram, sizeof machine.wram);
    dp_dm_bytes(dp_dm_domain(map, "vram"), "vram", machine.vram, sizeof machine.vram);
    dp_dm_bytes(dp_dm_domain(map, "aram"), "aram", smp->ram, sizeof smp->ram);
    dp_dm_bytes(dp_dm_domain(map, "oam"), "oam", machine.oam, sizeof machine.oam);
    dp_dm_bytes(dp_dm_domain(map, "cgram"), "cgram", machine.cgram, sizeof machine.cgram);
    z = dp_dm_domain(map, "scpu_regs");
    dp_dm_field(z, "pc", &c->pc, sizeof c->pc, 2); dp_dm_field(z, "k", &c->k, sizeof c->k, 1); dp_dm_field(z, "s", &c->s, sizeof c->s, 2);
    dp_dm_field(z, "p", &c->p, sizeof c->p, 1); dp_dm_field(z, "e", &c->e, sizeof c->e, 1); dp_dm_field(z, "a", &c->a, sizeof c->a, 2);
    dp_dm_field(z, "x", &c->x, sizeof c->x, 2); dp_dm_field(z, "y", &c->y, sizeof c->y, 2); dp_dm_field(z, "d", &c->d, sizeof c->d, 2);
    dp_dm_field(z, "dbr", &c->dbr, sizeof c->dbr, 1);
    z = dp_dm_domain(map, "smp_regs");
    dp_dm_field(z, "pc", &smp->pc, sizeof smp->pc, 2); dp_dm_field(z, "a", &smp->a, 1, 1); dp_dm_field(z, "x", &smp->x, 1, 1);
    dp_dm_field(z, "y", &smp->y, 1, 1); dp_dm_field(z, "sp", &smp->sp, 1, 1); dp_dm_field(z, "psw", &smp->psw, 1, 1);
    dp_dm_bytes(dp_dm_domain(map, "ppu_regs"), "ppu_regs", machine.ppu_regs, sizeof machine.ppu_regs);
    dp_dm_bytes(dp_dm_domain(map, "dsp_regs"), "dsp_regs", machine.dsp.regs, sizeof machine.dsp.regs);
    dp_dm_bytes(dp_dm_domain(map, "dma_regs"), "dma_regs", &machine.dma[0][0], sizeof machine.dma);
    dp_dm_bytes(dp_dm_domain(map, "apu_in"), "ports", smp->ports_in, sizeof smp->ports_in);
    dp_dm_bytes(dp_dm_domain(map, "apu_out"), "ports", smp->ports_out, sizeof smp->ports_out);
    if (boundary) dp_dm_field(dp_dm_domain(map, "vcounter"), "scanline", &machine.scanline, sizeof machine.scanline, 2);
    /* the cumulative billed S-CPU cycles: the timing drift observable */
    dp_dm_field(dp_dm_domain(map, "billed"), "cycles", &snes_billed_total, sizeof snes_billed_total, 4);
    if (machine.sram_bytes) dp_dm_bytes(dp_dm_domain(map, "sram"), "sram", machine.sram, machine.sram_bytes);
    if (machine.sa1_attached) {
        dp_dm_bytes(dp_dm_domain(map, "sa1_iram"), "iram", machine.sa1.iram, sizeof machine.sa1.iram);
        dp_dm_bytes(dp_dm_domain(map, "sa1_bwram"), "bwram", machine.sa1.bwram, sizeof machine.sa1.bwram);
    }
    m->dmap = map;
}

DpMachine *dp_machine_snes(const uint8_t *rom, uint32_t size, const DpMovie *movie,
                           unsigned boundary, int wram_fill, unsigned reset_clocks,
                           uint32_t spc_clock_hz, int sram_fill, int s9x_poweron,
                           int bsnes_v087_poweron, int draw_steps) {
    render_steps = draw_steps;
    static const DpIsa isa = {.name = "65c816", .ptr_width = 3, .length = length, .flow = flow, .trap = trap};
    static DpMachine m = {
        .name = "snes", .plat = &snes_platform, .isa = &isa, .state_bytes = state_bytes, .save = save, .load = load,
        .rom_index = rom_index, .fetch = fetch, .fetch_n = fetch_n, .run = step,
        .pc = pc, .set_pc = set_pc, .invert_condition = invert,
        .set_input = set_input, .frame = frame, .advance_frame = advance_frame, .render = render, .observe = observe, .observed_fetch = 1,
        .input_bits = 0xff, .input_bits_ext = DP_IN_C | DP_IN_X | DP_IN_Y | DP_IN_Z,
        .ram_index = ram_index, .ram_addr = ram_addr, .ram_view = ram_view, .ram_view_len = 0x20000,
        .history_dump = history_dump, .cut_pc = cut_pc, .cut_sp = cut_sp, .ram_size = 0x20000, .work_ram_base = 0x7e0000, .work_ram_len = 0x20000
    };
    const int map = snes_header_map(rom, size);
    const uint32_t sram_bytes = snes_header_sram_size(snes_header_byte(rom, size, map, 0x18));
    snes_init(rom, size, map, sram_bytes,
              snes_header_dsp1(rom, size, map), snes_header_sa1(rom, size, map),
              snes_header_fx(rom, size, map), snes_header_sdd1(rom, size, map));
    if (bsnes_v087_poweron) snes_power_ram_bsnes087();
    machine.spc_clock_hz = spc_clock_hz;
    /* snes9x keys this game fix on the extended-header ROMId "JG" (0xFFB2 in
     * this dump) or the cartridge title; the title covers both the USA dump
     * and the JPN one snes9x also lists (memmap.cpp).  This dump's title
     * sits at 0xFFC0, not the LoROM 0x7FC0 slot snes_header_byte reads, so
     * test the standard header slots directly. */
    static const char jg_titles[][18] = {"ILLUSION OF GAIA ", "GAIA GENSOUKI 1 "};
    static const uint32_t jg_slots[] = {0x7fc0, 0xffc0, 0x1ffc0, 0x40ffc0};
    int is_jg = 0;
    for (unsigned s = 0; s < 4 && !is_jg; s++)
        for (unsigned t = 0; t < 2 && !is_jg; t++) {
            is_jg = jg_slots[s] + 16 <= size;
            for (unsigned i = 0; i < 16 && is_jg; i++)
                if ((char)rom[jg_slots[s] + i] != jg_titles[t][i]) is_jg = 0;
        }
    is_jg = is_jg && s9x_poweron && !spc_clock_hz;
    if (is_jg) {
        /* snes9x paces the SPC700 at OneCycle master clocks per SPC cycle and
         * its game-fix table runs Illusion of Gaia / Gaia Gensouki (ROMId
         * "JG") at 13 instead of the default 21 (memmap.cpp, "APU timing
         * hacks"); the boot SPC program upload flows through that faster
         * APU, so the whole intro timing follows it. */
        machine.spc_clock_hz = 21477272u / 13u;
    }
    reset_master_clocks = reset_clocks;
    /* snes9x transfers a whole general-DMA channel at the $420B write and
     * charges the S-CPU once (dma.cpp S9xDoDMA); pacing the channel byte by
     * byte delays the boot WRAM clear by about a frame and a half. */
    machine.mdma_bulk = s9x_poweron;
    /* the SPC700's port writes stay in the A-RAM except under the snes9x
     * power-on profile (apumem.h S9xAPUSetByte writes OutPorts only);
     * bsnes v085, lsnes's core, keeps the ports in RAM there. */
    machine.spc_ports_in_ram = !s9x_poweron;
    /* snes9x's idle detection (CPU_SHUTDOWN / SPC700_SHUTDOWN, the harness
     * runs Settings.Shutdown): RAM reads and port reads mark the opcode's
     * PC, and a taken branch back to it fast-forwards the clocks once the
     * spin counter has run out. */
    machine.s9x_idle_skip = s9x_poweron;
    machine.cpu.slow += reset_master_clocks;
    if (wram_fill >= 0) memset(machine.wram, wram_fill, sizeof machine.wram);
    if (s9x_poweron) {
        /* snes9x power-on state, beyond the WRAM fill above: the ARAM page
         * template (apu.cpp S9xSoftResetAPU: zero/alternate-$FF $20-byte
         * blocks, one page copied to all 256), the 64-byte SPC IPL ROM
         * copied under its mapping window, $F1 = $80, and the CGRAM
         * gradient (ppu.cpp S9xResetPPUCommon). */
        uint8_t *aram = machine.smp.ram;
        for (unsigned page = 0; page < 256; page++)
            for (unsigned block = 0; block < 8; block++)
                memset(aram + page * 0x100 + block * 0x20, block & 1 ? 0xff : 0x00, 0x20);
        memcpy(aram + 0xffc0, snes_smp_ipl_rom, sizeof snes_smp_ipl_rom);
        aram[0xf1] = 0x80;
        /* ports_out keep the reset's $AA/$BB ready signature: snes9x's real
         * IPL ROM answers it within its first instructions, the simulated
         * handshake must answer from reset or the game's boot wait never
         * ends. */
        for (unsigned c = 0; c < 256; c++) {
            uint16_t color = (uint16_t)(((c & 7) << 2) | (((c >> 3) & 7) << 7) |
                                        ((c & 0x80) ? 0x4000 : 0));
            machine.cgram[c * 2] = (uint8_t)color;
            machine.cgram[c * 2 + 1] = (uint8_t)(color >> 8);
        }
    }
    input = (MovieState){0};
    movie_boundary = boundary;
    if (sram_fill >= 0) memset(machine.sram, sram_fill, machine.sram_bytes);
    if (movie && movie->sram_size && machine.sram_bytes) {
        size_t n = movie->sram_size < machine.sram_bytes ? movie->sram_size : machine.sram_bytes;
        memcpy(machine.sram, movie->sram, n);
    }
    snes_declare(&m, (int)movie_boundary);
    return &m;
}
