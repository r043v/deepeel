#include "../core/dpmachine.h"
#include "../core/coverage.h"
#include "../core/dsy_capture.h"
#include "dsy4/domain_map.h"
#include "dsy4/select.h"
#include "../core/timing_trace.h"
#include "../core/dpmovie.h"
#include "../platform/platform.h"
#include "snes.h"
#include "snes_header.h"
#include "../host/snes_firmware.h"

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
    {0x4802, 0x4803, "SPC7110_DCU", "coprocessor", 2, DP_IMPL_MODELLED},
    {0x4808, 0x483f, "SPC7110_IO", "coprocessor", 2, DP_IMPL_MODELLED},
    {0x4840, 0x4842, "SPC7110_RTC", "coprocessor", 2, DP_IMPL_MODELLED},
    {0x2800, 0x2801, "SRTC", "coprocessor", 2, DP_IMPL_MODELLED},
    {0x7f40, 0x7f5f, "CX4", "coprocessor", 2, DP_IMPL_MODELLED},
    {0x7ff0, 0x7ff7, "OBC1", "coprocessor", 2, DP_IMPL_MODELLED},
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
/* SPC700 driver discovery (defined below, fed from bus_rom/bus_io) */
static int spx_discovering;
static uint32_t spx_last_rom;            /* the last ROM data byte the S-CPU side obtained */
static int spx_last_rom_valid;
static void spx_port_write(uint8_t v);
static void spx_rom_read(uint32_t idx);

static void bus_rom(void *user, uint32_t index, unsigned kind) {
    if (kind == SNES_ROM_SA1) return;
    /* the driver discovery follows the ROM bytes the S-CPU side obtains as data */
    if (kind == SNES_ROM_DATA || kind == SNES_ROM_DMA) {
        spx_last_rom = index;
        spx_last_rom_valid = 1;
        spx_rom_read(index);
    }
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
    if (spx_discovering && write && addr >= 0x2140 && addr <= 0x2147) spx_port_write(value);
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

/* The sound instruments (docs/platform/snes/PLAN-PORTAGE-SON.fr.md, step 0): the frame the S-DSP rendered
 * ("audio", the ring's 32 kHz stereo) and the S-SMP's register writes ("events", desync's 16-byte rows,
 * kind 4, the register in the argument half, clock and pc zero) — what `desync audible` and the m0boy
 * hosts' DRP1 traces carry.  No timing is touched: the frame_flip sink only marks the ring's write
 * cursor at the boundary, and the PCM is collected at capture time (the frame's tail samples land in
 * the ring with the new frame's first slice, before the record is written). */
static uint8_t *snd_events;
static size_t snd_events_len, snd_events_cap;
static int16_t *snd_audio;
static size_t snd_audio_len, snd_audio_cap;
static uint16_t snd_mark;   /* the ring's write cursor at the last frame boundary */
static int snd_marked;

static void *snd_grow(void *p, size_t *cap, size_t need, size_t size) {
    if (need <= *cap) return p;
    size_t c = *cap ? *cap * 2 : 4096;
    while (c < need) c *= 2;
    p = realloc(p, c * size);
    if (!p) abort();
    *cap = c;
    return p;
}

static void snd_dsp_write(void *user, uint8_t reg, uint8_t value) {
    (void)user;
    snd_events = snd_grow(snd_events, &snd_events_cap, snd_events_len + 16, 1);
    uint8_t *row = snd_events + snd_events_len;
    memset(row, 0, 16);
    row[4] = 4;          /* kind 4 = a register write */
    row[6] = reg;        /* the argument half */
    row[12] = value;
    snd_events_len += 16;
}

static void snd_flip(void *user) {
    (void)user;
    snd_events_len = 0;
    snd_mark = machine.dsp.ring_w;
    snd_marked = 1;
}

/* dp_dm_view: the frame's samples, from the last boundary's mark */
static const void *snd_pcm_view(void *ctx, size_t *len) {
    (void)ctx;
    if (!snd_marked) { *len = 0; return NULL; }
    if (((unsigned)(snd_mark - machine.dsp.ring_r) & 8191) > 4096)
        machine.dsp.ring_r = snd_mark;   /* a state reload or a lost consumer: resync */
    if (machine.dsp.ring_r != snd_mark) {
        snd_audio_len = 0;
        unsigned guard = 8192;
        while (machine.dsp.ring_r != snd_mark && guard--) {
            snd_audio = snd_grow(snd_audio, &snd_audio_cap, snd_audio_len + sizeof *snd_audio, 1);
            snd_audio[snd_audio_len / sizeof *snd_audio] = machine.dsp.ring[machine.dsp.ring_r];
            snd_audio_len += sizeof *snd_audio;   /* the capture reads a byte length */
            machine.dsp.ring_r = (machine.dsp.ring_r + 1) & 8191;
        }
    }
    *len = snd_audio_len;
    return snd_audio_len ? (const void *)snd_audio : NULL;
}

/* ---- SPC700 driver discovery (docs/platform/snes/PLAN-PORTAGE-SON.fr.md, step 1) ----
 * Where the A-RAM bytes come from and which of them run.  The S-CPU's writes to
 * $2140-$2147 carry every uploaded byte; a write's origin is the ROM data read
 * just before (SNES_ROM_DATA / SNES_ROM_DMA).  An A-RAM store then takes its
 * provenance from the oldest unconsumed port write with the same value (the
 * upload protocol is a FIFO), and every executed address whose byte came from
 * ROM reports an opcode hit at that ROM address — the exec_wram_rom pattern:
 * copied code is ROM code.  The state is diagnostic, outside the machine (a
 * rewound state does not unsee it) and only the explore flows wire it; the
 * fidèle captures never see the sinks. */
enum { SPX_NONE = 0, SPX_ROM, SPX_SMP, SPX_PORT };
static uint8_t spx_bytes[0x10000];   /* each store as the S-SMP saw it: the translation reads these,
                                        not the report-time RAM (the explorer forks, its final state moved) */
static uint8_t spx_kind[0x10000];        /* per-byte provenance of the A-RAM */
static uint32_t spx_src[0x10000];        /* the ROM index when kind == SPX_ROM */
static uint8_t spx_exec[0x10000];
/* the bytes as first executed: later uploads and forced paths rewrite the shadow */
static uint8_t spx_code[0x10000], spx_code_set[0x10000];
static unsigned spx_exec_total;
static int spx_discovering;
enum { SPX_PORT_RING = 128, SPX_ROM_RING = 64 };
typedef struct { uint32_t rom; uint8_t val, used; } SpxPort;
static SpxPort spx_ports[SPX_PORT_RING]; /* the S-CPU's $2140-$2147 writes, oldest at the head */
static unsigned spx_port_head;
typedef struct { uint32_t idx; uint8_t val, used; } SpxRom;
static SpxRom spx_roms[SPX_ROM_RING];    /* the S-CPU side's recent ROM data reads, same FIFO order */
static unsigned spx_rom_head;
typedef struct { uint16_t pc; uint8_t via_ipl; } SpxEntry;
#define SPX_MAX_ENTRIES 32
static SpxEntry spx_entry[SPX_MAX_ENTRIES];
static unsigned spx_entry_n, spx_entry_lost;
typedef struct { uint16_t table, target; } SpxInd;
#define SPX_MAX_IND 64
static SpxInd spx_ind[SPX_MAX_IND];
static unsigned spx_ind_n, spx_ind_lost;
typedef struct { uint16_t at; uint8_t old, val; } SpxRewrite;
#define SPX_MAX_REWRITE 64
static SpxRewrite spx_rewrite[SPX_MAX_REWRITE];
static unsigned spx_rewrite_n, spx_rewrite_lost;
static uint16_t spx_prev_pc;
static int spx_prev_valid;

static void spx_reset(void) {
    memset(spx_kind, 0, sizeof spx_kind);
    memset(spx_src, 0, sizeof spx_src);
    memset(spx_exec, 0, sizeof spx_exec);
    memset(spx_code_set, 0, sizeof spx_code_set);
    memset(spx_bytes, 0, sizeof spx_bytes);   /* A-RAM starts zeroed; $FFC0+ is never exported */
    memset(spx_ports, 0xff, sizeof spx_ports);   /* consumed: virgin slots never match */
    memset(spx_roms, 0xff, sizeof spx_roms);
    spx_exec_total = spx_port_head = spx_rom_head = 0;
    spx_last_rom_valid = 0;
    spx_entry_n = spx_entry_lost = spx_ind_n = spx_ind_lost = 0;
    spx_rewrite_n = spx_rewrite_lost = 0;
    spx_prev_valid = 0;
}

static void spx_port_write(uint8_t v) {
    const int from_rom = spx_last_rom_valid && spx_last_rom < machine.cpu.rom_bytes &&
                         machine.cpu.rom[spx_last_rom] == v;
    SpxPort *e = &spx_ports[spx_port_head++ % SPX_PORT_RING];
    e->val = v;
    e->used = 0;
    e->rom = from_rom ? spx_last_rom : UINT32_MAX;
}

static void spx_rom_read(uint32_t idx) {
    if (idx >= machine.cpu.rom_bytes) return;
    SpxRom *r = &spx_roms[spx_rom_head++ % SPX_ROM_RING];
    r->idx = idx;
    r->val = machine.cpu.rom[idx];
    r->used = 0;
}

static void spx_store(void *user, uint16_t at, uint8_t v) {
    spx_bytes[at] = v;
    (void)user;
    const uint8_t old = machine.smp.ram[at];
    if (spx_exec[at] && old != v) {
        if (spx_rewrite_n < SPX_MAX_REWRITE) spx_rewrite[spx_rewrite_n++] = (SpxRewrite){at, old, v};
        else spx_rewrite_lost++;
    }
    if (at >= 0xF4 && at <= 0xF7) return;   /* the comm-port shadow, not driver data */
    for (unsigned k = 0; k < SPX_PORT_RING; k++) {
        SpxPort *e = &spx_ports[(spx_port_head + k) % SPX_PORT_RING];
        if (!e->used && e->val == v) {   /* the oldest unconsumed write wins (the upload is a FIFO) */
            e->used = 1;
            spx_kind[at] = e->rom != UINT32_MAX ? SPX_ROM : SPX_PORT;
            spx_src[at] = e->rom;
            return;
        }
    }
    /* the counter protocols push the byte through $2140 as data<<n | counter,
     * so the port write never equals the byte: fall back to the reads, the
     * most recent first (an upload reads its byte right before sending it) */
    for (unsigned k = 0; k < SPX_ROM_RING; k++) {
        SpxRom *r = &spx_roms[(spx_rom_head + SPX_ROM_RING - 1 - k) % SPX_ROM_RING];
        if (!r->used && r->val == v) {
            r->used = 1;
            spx_kind[at] = SPX_ROM;
            spx_src[at] = r->idx;
            return;
        }
    }
    spx_kind[at] = SPX_SMP;
}

static void spx_exec_sink(void *user, uint16_t pc, uint8_t op) {
    (void)op;
    if (!spx_exec[pc]) {
        spx_exec[pc] = 1;
        spx_exec_total++;
        for (unsigned i = 0; i < 4 && pc + i < 0x10000u; i++)
            if (!spx_code_set[pc + i]) spx_code[pc + i] = machine.smp.ram[pc + i], spx_code_set[pc + i] = 1;
    }
    if (spx_prev_valid && spx_prev_pc >= 0xFFC0 && pc < 0xFFC0) {
        unsigned i;
        for (i = 0; i < spx_entry_n; i++)
            if (spx_entry[i].pc == pc) break;
        if (i == spx_entry_n) {
            if (spx_entry_n < SPX_MAX_ENTRIES) spx_entry[spx_entry_n++] = (SpxEntry){pc, 1};
            else spx_entry_lost++;
        }
    }
    spx_prev_pc = pc;
    spx_prev_valid = 1;
    /* copied code is ROM code: the explorer sees the opcode where the byte lives */
    if (spx_kind[pc] == SPX_ROM) bus_rom(user, spx_src[pc], SNES_ROM_OPCODE);
}

static void spx_ind_sink(void *user, uint16_t table, uint16_t target) {
    (void)user;
    unsigned i;
    for (i = 0; i < spx_ind_n; i++)
        if (spx_ind[i].table == table && spx_ind[i].target == target) break;
    if (i == spx_ind_n) {
        if (spx_ind_n < SPX_MAX_IND) spx_ind[spx_ind_n++] = (SpxInd){table, target};
        else spx_ind_lost++;
    }
    if (target >= 0xFFC0) return;
    for (i = 0; i < spx_entry_n; i++)
        if (spx_entry[i].pc == target && !spx_entry[i].via_ipl) return;
    if (spx_entry_n < SPX_MAX_ENTRIES) spx_entry[spx_entry_n++] = (SpxEntry){target, 0};
    else spx_entry_lost++;
}

/* the plain-LoROM bus address of a ROM index (the inverse of snes_lorom_offset); 0: unknown */
static uint32_t spx_rom_addr(uint32_t idx) {
    const snes_cpu_t *c = &machine.cpu;
    if (c->hirom || c->exhirom || machine.sa1_attached || machine.fx_attached ||
        machine.dsp1_attached || machine.sdd1_attached || machine.spc7110_attached ||
        machine.srtc_attached || machine.obc1_attached || machine.cx4_attached ||
        machine.upd_attached || machine.st018_attached)
        return 0;
    return ((idx >> 15) << 16) | 0x8000u | (idx & 0x7FFFu);
}

/* executed ranges of one provenance kind (or the IPL page), compacted */
static void spx_ranges(FILE *out, int kind, int ipl) {
    unsigned runs = 0, shown = 0, addrs = 0;
    for (unsigned a = 0; a < 0x10000; a++) {
        /* the IPL page keeps only bytes no block covers: a cartridge may
         * upload its own boot there (Terranigma), and those are attached */
        const int hit = spx_exec[a] && (ipl ? a >= 0xFFC0 && spx_kind[a] != SPX_ROM
                                            : a < 0xFFC0 && spx_kind[a] == kind);
        if (!hit) continue;
        unsigned end = a;
        while (end + 1 < 0x10000 && spx_exec[end + 1] &&
               (ipl ? end + 1 >= 0xFFC0 && spx_kind[end + 1] != SPX_ROM
                    : end + 1 < 0xFFC0 && spx_kind[end + 1] == kind))
            end++;
        addrs += end - a + 1;
        runs++;
        if (shown < 12) {
            fprintf(out, " %04x", a);
            if (end != a) fprintf(out, "-%04x", end);
            shown++;
        }
        a = end;
    }
    fprintf(out, " (%u address%s, %u run%s)", addrs, addrs == 1 ? "" : "es",
            runs, runs == 1 ? "" : "s");
    if (runs > shown) fprintf(out, " + %u runs not shown", runs - shown);
    fputc('\n', out);
}

static void spx_report(const DpMachine *m, FILE *out) {
    (void)m;
    if (!spx_exec_total) return;
    unsigned blocks = 0, block_bytes = 0, exec_in_blocks = 0;
    fprintf(out, "spc700: %u A-RAM addresses executed\n", spx_exec_total);
    fprintf(out, "  blocks uploaded from the ROM:");
    for (unsigned a = 0; a < 0x10000; a++) {
        if (spx_kind[a] != SPX_ROM) continue;
        unsigned end = a;
        while (end + 1 < 0x10000 && spx_kind[end + 1] == SPX_ROM) end++;
        unsigned ran = 0;
        for (unsigned x = a; x <= end; x++) ran += spx_exec[x];
        blocks++;
        block_bytes += end - a + 1;
        exec_in_blocks += ran;
        if (blocks <= 24) {
            const uint32_t bus = spx_rom_addr(spx_src[a]);
            fprintf(out, "\n    %04x-%04x (%u B) <- rom ", a, end, end - a + 1);
            if (bus) fprintf(out, "%06lx", (unsigned long)bus);
            else fprintf(out, "index %07lx", (unsigned long)spx_src[a]);
            fprintf(out, ", exec %u", ran);
        }
        a = end;
    }
    if (!blocks) fprintf(out, " none");
    fputc('\n', out);
    if (blocks > 24) fprintf(out, "    (+ %u blocks not shown)\n", blocks - 24);
    fprintf(out, "  attached: %u of %u executed addresses in %u block%s\n",
            exec_in_blocks, spx_exec_total, blocks, blocks == 1 ? "" : "s");
    /* identity: the driver's code fingerprint.  The plan asks for the hash of
     * the code blocks, not of every uploaded byte (samples would separate two
     * cartridges sharing a driver): the executed bytes' ROM origins merge into
     * ranges (origins closer than 1 KiB belong to the same blob, a range caps
     * at 16 KiB), and the ROM image bytes of those ranges are hashed.  Only
     * the bytes enter the mix — not their position in the ROM — so two
     * cartridges sharing the driver share the fingerprint whatever ran and
     * wherever the blob sits, and the range split cannot change it. */
    uint64_t fp = 0xcbf29ce484222325ull;
    unsigned fp_bytes = 0, fp_runs = 0;
    {
        int have = 0;
        uint32_t lo = 0, hi = 0;
        for (unsigned a = 0; a <= 0x10000; a++) {
            const int code = a < 0x10000 && spx_exec[a] && spx_kind[a] == SPX_ROM &&
                             spx_src[a] < machine.cpu.rom_bytes;
            if (code) {
                const uint32_t at = spx_src[a];
                const uint32_t gap = at < lo ? lo - at : at > hi ? at - hi : 0;
                if (!have) { lo = hi = at; have = 1; }
                else if (gap > 1024 || hi - lo >= 0x4000) {
                    for (uint32_t r = lo; r <= hi; r++)
                        fp = (fp ^ machine.cpu.rom[r]) * 0x100000001b3ull;
                    fp_bytes += hi - lo + 1;
                    fp_runs++;
                    lo = hi = at;
                } else {
                    if (at < lo) lo = at;
                    if (at > hi) hi = at;
                }
            } else if (have && a == 0x10000) {
                for (uint32_t r = lo; r <= hi; r++)
                    fp = (fp ^ machine.cpu.rom[r]) * 0x100000001b3ull;
                fp_bytes += hi - lo + 1;
                fp_runs++;
            }
        }
    }
    fprintf(out, "  code fingerprint fnv1a64 %016llx (ROM bytes, %u B in %u range%s)\n",
            (unsigned long long)fp, fp_bytes, fp_runs, fp_runs == 1 ? "" : "s");
    /* the hash of every uploaded byte as it was last stored (the report-time
     * RAM belongs to the explorer's last fork, not to the driver): separates
     * two uploads of the same driver with different samples */
    uint64_t fp_up = 0xcbf29ce484222325ull;
    unsigned fp_up_bytes = 0;
    for (unsigned a = 0; a < 0x10000; a++)
        if (spx_kind[a] == SPX_ROM) {
            fp_up = (fp_up ^ ((uint64_t)a << 8 | spx_bytes[a])) * 0x100000001b3ull;
            fp_up_bytes++;
        }
    fprintf(out, "  upload fingerprint fnv1a64 %016llx (%u B in blocks)\n",
            (unsigned long long)fp_up, fp_up_bytes);
    if (spx_entry_n) {
        fprintf(out, "  entry points:");
        for (unsigned i = 0; i < spx_entry_n; i++)
            fprintf(out, " %04x%s", spx_entry[i].pc, spx_entry[i].via_ipl ? " (ipl)" : " (indirect)");
        fputc('\n', out);
    }
    if (spx_ind_n) {
        fprintf(out, "  indirect jumps (table -> target):");
        for (unsigned i = 0; i < spx_ind_n; i++) {
            fprintf(out, " %04x->%04x", spx_ind[i].table, spx_ind[i].target);
            if (spx_kind[spx_ind[i].target] == SPX_ROM) {
                const uint32_t bus = spx_rom_addr(spx_src[spx_ind[i].target]);
                if (bus) fprintf(out, "@%06lx", (unsigned long)bus);
            }
        }
        fputc('\n', out);
    }
    if (spx_rewrite_n) {
        fprintf(out, "  code bytes rewritten:");
        for (unsigned i = 0; i < spx_rewrite_n; i++)
            fprintf(out, " %04x %02x->%02x", spx_rewrite[i].at, spx_rewrite[i].old, spx_rewrite[i].val);
        fputc('\n', out);
    }
    fprintf(out, "  not attached:");
    fprintf(out, "\n    ipl (the hardware's ROM):");
    spx_ranges(out, SPX_NONE, 1);
    fprintf(out, "    written by the S-SMP (echo, stack, self-modification):");
    spx_ranges(out, SPX_SMP, 0);
    fprintf(out, "    port transfer, origin not in the ROM (protocol bytes):");
    spx_ranges(out, SPX_PORT, 0);
    fprintf(out, "    no provenance (initial RAM):");
    spx_ranges(out, SPX_NONE, 0);
    if (spx_entry_lost || spx_ind_lost || spx_rewrite_lost)
        fprintf(out, "  saturated: %u entries, %u indirect, %u rewrites not kept\n",
                spx_entry_lost, spx_ind_lost, spx_rewrite_lost);
}

/* the driver export (--spx): the machine-readable counterpart of the report,
 * what the recompiler reads to translate the driver.  One code span per
 * executed run, padded by three bytes so the run's last instruction is whole
 * (operand bytes carry no execution mark); the span's bytes are the A-RAM's
 * at report time and their fnv1a64 is the guard the translated code checks. */
static void spx_export(const DpMachine *m, FILE *out) {
    (void)m;
    if (!spx_exec_total) return;
    fprintf(out, "spx-driver v1\n");
    /* the fingerprints again, exactly as the report holds them */
    uint64_t fp = 0xcbf29ce484222325ull;
    unsigned fp_bytes = 0;
    {
        int have = 0;
        uint32_t lo = 0, hi = 0;
        for (unsigned a = 0; a <= 0x10000; a++) {
            const int code = a < 0x10000 && spx_exec[a] && spx_kind[a] == SPX_ROM &&
                             spx_src[a] < machine.cpu.rom_bytes;
            if (code) {
                const uint32_t at = spx_src[a];
                const uint32_t gap = at < lo ? lo - at : at > hi ? at - hi : 0;
                if (!have) { lo = hi = at; have = 1; }
                else if (gap > 1024 || hi - lo >= 0x4000) {
                    for (uint32_t r = lo; r <= hi; r++)
                        fp = (fp ^ machine.cpu.rom[r]) * 0x100000001b3ull;
                    fp_bytes += hi - lo + 1;
                    lo = hi = at;
                } else {
                    if (at < lo) lo = at;
                    if (at > hi) hi = at;
                }
            } else if (have && a == 0x10000) {
                for (uint32_t r = lo; r <= hi; r++)
                    fp = (fp ^ machine.cpu.rom[r]) * 0x100000001b3ull;
                fp_bytes += hi - lo + 1;
            }
        }
    }
    fprintf(out, "fingerprint %016llx %u\n", (unsigned long long)fp, fp_bytes);
    for (unsigned i = 0; i < spx_entry_n; i++)
        fprintf(out, "entry %04x %s\n", spx_entry[i].pc, spx_entry[i].via_ipl ? "ipl" : "ind");
    for (unsigned i = 0; i < spx_ind_n; i++)
        fprintf(out, "indirect %04x %04x\n", spx_ind[i].table, spx_ind[i].target);
    for (unsigned a = 0; a < 0x10000; a++) {
        if (!spx_exec[a] || a >= 0xFFC0) continue;
        unsigned end = a;
        while (end + 1 < 0xFFC0 && spx_exec[end + 1]) end++;
        unsigned last = end + 3 < 0x10000 ? end + 3 : 0xFFFF;   /* the tail instruction whole */
        uint64_t ck = 0xcbf29ce484222325ull;
        for (unsigned x = a; x <= last; x++)
            ck = (ck ^ (spx_code_set[x] ? spx_code[x] : spx_bytes[x])) * 0x100000001b3ull;
        fprintf(out, "code %04x %04x %016llx ", a, last, (unsigned long long)ck);
        for (unsigned x = a; x <= last; x++) fprintf(out, "%02x", (spx_code_set[x] ? spx_code[x] : spx_bytes[x]));
        fputc('\n', out);
        a = end;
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
    /* the driver discovery rides the explore flows only (it reports opcode
     * hits to the core); the fidèle capture paths never wire it */
    const int discover = hooks && hooks->on_rom;
    spx_discovering = discover;
    if (discover) spx_reset();
    snes_sinks = (snes_sinks_t){.ctx = user, .rom = hooks && hooks->on_rom ? bus_rom : NULL,
                               .wram = hooks || timing_watch_count || timing_watch_all ? bus_memory : NULL, .io = bus_io,
                               .dma = bus_dma,
                               .dsp_write = snd_dsp_write,
                               .frame_flip = snd_flip,
                               .smp_exec = discover ? spx_exec_sink : NULL,
                               .smp_store = discover ? spx_store : NULL,
                               .smp_ind = discover ? spx_ind_sink : NULL,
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
        !machine.sdd1_attached && !machine.spc7110_attached && !machine.srtc_attached &&
        !machine.obc1_attached && !machine.cx4_attached && !machine.upd_attached &&
        !machine.st018_attached && n <= 0x8000u - (addr & 0x7fffu)) {
        const int32_t index = snes_rom_index(addr & 0xffffff);
        if (index >= 0 && n <= cpu->rom_bytes - (uint32_t)index) {
            memcpy(out, cpu->rom + index, n);
            return;
        }
    }
    for (unsigned i = 0; i < n; i++) out[i] = fetch(m, (addr & 0xff0000) | (uint16_t)(addr + i));
}
// A forced start of a native-mode vector: bit 24 of the seed address (pc() never returns it).
#define SNES_SEED_NATIVE 0x01000000u

static void set_pc(DpMachine *m, uint32_t addr) {
    if (machine.mdma_prefetched && addr == pc(m)) return;
    machine.mdma_prefetch = machine.mdma_prefetched = 0;
    // A native handler starts with E=0, I set, D clear.  M and X are those of the interrupted code, unknown
    // here: they stay at 1 until the handler's own REP/SEP.
    if (addr & SNES_SEED_NATIVE) { machine.cpu.e = 0; machine.cpu.p |= 0x04; machine.cpu.p &= (uint8_t)~0x08; }
    machine.cpu.k = (addr >> 16) & 0xff;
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
    return 1;
}

static int step(DpMachine *m) { return step_with_render(m, render_steps); }

static int advance_frame(DpMachine *m, int draw) {
    const uint64_t start = frame(m);
    while (frame(m) == start) {
        if (input.reset_delay) step_with_render(m, draw);
        else snes_run_to_scanline(movie_boundary, draw);
    }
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
// The domains keep the names the Snes9x/lsnes reference drivers already produce (wram..scpu_regs,
// sram, vcounter, billed) and add the complete SNES runtime and mapper/coprocessor state.
static const DpDmTag g_snes_tags[] = {
    { "wram", "mem,cpu", DP_LV_WARN }, { "vram", "mem,video", DP_LV_NOTICE },
    { "aram", "mem,sound", DP_LV_NOTICE }, { "oam", "mem,video", DP_LV_NOTICE },
    { "cgram", "mem,video", DP_LV_NOTICE }, { "sram", "mem,cart", DP_LV_NOTICE },
    { "scpu_regs", "cpu,reg", DP_LV_INFO }, { "smp_regs", "sound,cpu,reg", DP_LV_DEBUG },
    { "ppu_regs", "video,reg", DP_LV_DEBUG }, { "dsp_regs", "sound,reg", DP_LV_DEBUG },
    { "dma_regs", "dma,reg", DP_LV_DEBUG }, { "apu_in", "sound,io", DP_LV_DEBUG },
    { "apu_out", "sound,io", DP_LV_DEBUG }, { "audio", "sound,pcm", DP_LV_INFO },
    { "events", "sound,reg,time", DP_LV_DEBUG },
    { "vcounter", "video,time", DP_LV_DEBUG },
    { "billed", "cpu,time", DP_LV_DEBUG }, { "scpu_state", "cpu", DP_LV_DEBUG },
    { "smp_state", "sound,cpu", DP_LV_DEBUG }, { "dsp_state", "sound", DP_LV_DEBUG },
    { "ppu_state", "video", DP_LV_DEBUG }, { "dma_state", "dma", DP_LV_DEBUG },
    { "io_state", "io,cpu", DP_LV_DEBUG }, { "mapper_state", "mapper,cart", DP_LV_DEBUG },
    { "sa1_iram", "mem,cpustate,cart", DP_LV_NOTICE }, { "sa1_bwram", "mem,cart", DP_LV_NOTICE },
    { "sa1_state", "coprocessor,cart", DP_LV_DEBUG }, { "sa1_cpu_regs", "cpu,coprocessor", DP_LV_DEBUG },
    { "sa1_cpu_state", "cpu,coprocessor", DP_LV_DEBUG },
    { "dsp1", "coprocessor,cart", DP_LV_DEBUG }, { "fx", "coprocessor,cart", DP_LV_DEBUG },
    { "fx_ram", "mem,cart", DP_LV_NOTICE }, { "sdd1", "coprocessor,cart", DP_LV_DEBUG },
    { "spc7110", "coprocessor,cart", DP_LV_DEBUG }, { "spc7110_ram", "mem,cart", DP_LV_NOTICE },
    { "cx4", "coprocessor,cart", DP_LV_DEBUG },
    { "obc1", "coprocessor,cart", DP_LV_DEBUG }, { "upd", "coprocessor,cart", DP_LV_DEBUG },
    { "upd_ram", "mem,cart", DP_LV_NOTICE },
    { "epsonrtc", "coprocessor,time", DP_LV_DEBUG }, { "srtc", "coprocessor,time", DP_LV_DEBUG },
};

#define SNS_FIELD(z, name, field, w) dp_dm_field((z), (name), &(field), sizeof(field), (w))
static void snes_declare_cpu(DpDomainMap *map, const char *name, const snes_cpu_t *c) {
    DpDm *z = dp_dm_domain(map, name);
    SNS_FIELD(z, "pc", c->pc, 2); SNS_FIELD(z, "k", c->k, 1); SNS_FIELD(z, "s", c->s, 2);
    SNS_FIELD(z, "p", c->p, 1); SNS_FIELD(z, "e", c->e, 1); SNS_FIELD(z, "a", c->a, 2);
    SNS_FIELD(z, "x", c->x, 2); SNS_FIELD(z, "y", c->y, 2); SNS_FIELD(z, "d", c->d, 2);
    SNS_FIELD(z, "dbr", c->dbr, 1);
}
static void snes_declare_cpu_state(DpDomainMap *map, const char *name, const snes_cpu_t *c) {
    DpDm *z = dp_dm_domain(map, name);
    SNS_FIELD(z, "cycles", c->cycles, 4); SNS_FIELD(z, "until", c->until, 4);
    SNS_FIELD(z, "mdr", c->mdr, 1); SNS_FIELD(z, "rom_bytes", c->rom_bytes, 4);
    SNS_FIELD(z, "hirom", c->hirom, 4); SNS_FIELD(z, "exhirom", c->exhirom, 4);
    SNS_FIELD(z, "nmi_enable", c->nmi_enable, 4); SNS_FIELD(z, "vblank_flag", c->vblank_flag, 4);
    SNS_FIELD(z, "nmi_pending", c->nmi_pending, 4); SNS_FIELD(z, "nmi_delay", c->nmi_delay, 4);
    SNS_FIELD(z, "reserved_nmi_anchor", c->reserved_nmi_anchor, 4);
    SNS_FIELD(z, "irq_line", c->irq_line, 4); SNS_FIELD(z, "s9x_cur_op", c->s9x_cur_op, 1);
    SNS_FIELD(z, "s9x_rest_clock", c->s9x_rest_clock, 4); SNS_FIELD(z, "irq_pending", c->irq_pending, 4);
    SNS_FIELD(z, "irq_count", c->irq_count, 4); SNS_FIELD(z, "halted", c->halted, 4);
    SNS_FIELD(z, "waiting", c->waiting, 4); SNS_FIELD(z, "wram_addr", c->wram_addr, 4);
    SNS_FIELD(z, "vec_custom", c->vec_custom, 1); SNS_FIELD(z, "vec_reset", c->vec_reset, 2);
    SNS_FIELD(z, "vec_nmi", c->vec_nmi, 2); SNS_FIELD(z, "vec_irq", c->vec_irq, 2);
    SNS_FIELD(z, "slow", c->slow, 4);
}
static void snes_declare_dsp1(DpDomainMap *map, const snes_dsp1_t *d) {
    dp_dm_bytes(dp_dm_domain(map, "dsp1"), "dsp1", d, sizeof *d);
}
static void snes_declare_fx(DpDomainMap *map, const snes_fx_t *f) {
    DpDm *z = dp_dm_domain(map, "fx");
    dp_dm_array(z, "r", f->r, 2, 16); SNS_FIELD(z, "r_mod", f->r_mod, 2); SNS_FIELD(z, "sfr", f->sfr, 2);
    SNS_FIELD(z, "pbr", f->pbr, 1); SNS_FIELD(z, "rombr", f->rombr, 1); SNS_FIELD(z, "rambr", f->rambr, 1);
    SNS_FIELD(z, "scbr", f->scbr, 1); SNS_FIELD(z, "cfgr", f->cfgr, 1); SNS_FIELD(z, "scmr", f->scmr, 1);
    SNS_FIELD(z, "cbr", f->cbr, 2); SNS_FIELD(z, "colr", f->colr, 1); SNS_FIELD(z, "por", f->por, 1);
    SNS_FIELD(z, "bramr", f->bramr, 1); SNS_FIELD(z, "clsr", f->clsr, 1);
    SNS_FIELD(z, "pipeline", f->pipeline, 1); SNS_FIELD(z, "ramaddr", f->ramaddr, 2);
    SNS_FIELD(z, "sreg", f->sreg, 1); SNS_FIELD(z, "dreg", f->dreg, 1);
    dp_dm_bytes(z, "cache", f->cache, sizeof f->cache);
    dp_dm_bytes(z, "cache_valid", f->cache_valid, sizeof f->cache_valid);
    dp_dm_bytes(z, "pix_data", f->pix_data, sizeof f->pix_data);
    dp_dm_bytes(z, "pix_offset", f->pix_offset, sizeof f->pix_offset);
    dp_dm_bytes(z, "pix_pend", f->pix_pend, sizeof f->pix_pend);
    SNS_FIELD(z, "romcl", f->romcl, 4); SNS_FIELD(z, "romdr", f->romdr, 1);
    SNS_FIELD(z, "ramcl", f->ramcl, 4); SNS_FIELD(z, "ramar", f->ramar, 2); SNS_FIELD(z, "ramdr", f->ramdr, 1);
    SNS_FIELD(z, "bank", f->bank, 4); SNS_FIELD(z, "last_master", f->last_master, 8);
    SNS_FIELD(z, "irq", f->irq, 1); SNS_FIELD(z, "pending", f->pending, 1); SNS_FIELD(z, "pending_op", f->pending_op, 1);
}
static void snes_declare_sa1_state(DpDomainMap *map, const snes_sa1_t *s) {
    DpDm *z = dp_dm_domain(map, "sa1_state");
    SNS_FIELD(z, "active", s->active, 4); SNS_FIELD(z, "last_cpu", s->last_cpu, 4);
    SNS_FIELD(z, "smeg", s->smeg, 1); SNS_FIELD(z, "cmeg", s->cmeg, 1);
    SNS_FIELD(z, "sa1_irq", s->sa1_irq, 1); SNS_FIELD(z, "sa1_rdyb", s->sa1_rdyb, 1);
    SNS_FIELD(z, "sa1_resb", s->sa1_resb, 1); SNS_FIELD(z, "sa1_nmi", s->sa1_nmi, 1);
    SNS_FIELD(z, "cpu_irq", s->cpu_irq, 1); SNS_FIELD(z, "cpu_ivsw", s->cpu_ivsw, 1); SNS_FIELD(z, "cpu_nvsw", s->cpu_nvsw, 1);
    SNS_FIELD(z, "crv", s->crv, 2); SNS_FIELD(z, "cnv", s->cnv, 2); SNS_FIELD(z, "civ", s->civ, 2);
    SNS_FIELD(z, "snv", s->snv, 2); SNS_FIELD(z, "siv", s->siv, 2);
    SNS_FIELD(z, "sa1_irqfl", s->sa1_irqfl, 1); SNS_FIELD(z, "sa1_irqen", s->sa1_irqen, 1); SNS_FIELD(z, "sa1_irqcl", s->sa1_irqcl, 1);
    SNS_FIELD(z, "cpu_irqfl", s->cpu_irqfl, 1); SNS_FIELD(z, "cpu_irqen", s->cpu_irqen, 1); SNS_FIELD(z, "cpu_irqcl", s->cpu_irqcl, 1);
    SNS_FIELD(z, "timer_irqfl", s->timer_irqfl, 1); SNS_FIELD(z, "timer_irqen", s->timer_irqen, 1); SNS_FIELD(z, "timer_irqcl", s->timer_irqcl, 1);
    SNS_FIELD(z, "dma_irqfl", s->dma_irqfl, 1); SNS_FIELD(z, "dma_irqen", s->dma_irqen, 1); SNS_FIELD(z, "dma_irqcl", s->dma_irqcl, 1);
    SNS_FIELD(z, "sa1_nmifl", s->sa1_nmifl, 1); SNS_FIELD(z, "sa1_nmien", s->sa1_nmien, 1); SNS_FIELD(z, "sa1_nmicl", s->sa1_nmicl, 1);
    SNS_FIELD(z, "nmi_latched", s->nmi_latched, 1);
    SNS_FIELD(z, "swen", s->swen, 1); SNS_FIELD(z, "cwen", s->cwen, 1); SNS_FIELD(z, "siwp", s->siwp, 1);
    SNS_FIELD(z, "ciwp", s->ciwp, 1); SNS_FIELD(z, "bwp", s->bwp, 1); SNS_FIELD(z, "sbm", s->sbm, 1);
    SNS_FIELD(z, "cbm", s->cbm, 1); SNS_FIELD(z, "sw46", s->sw46, 1); SNS_FIELD(z, "cbmode", s->cbmode, 1);
    SNS_FIELD(z, "dbmode", s->dbmode, 1); SNS_FIELD(z, "ebmode", s->ebmode, 1); SNS_FIELD(z, "fbmode", s->fbmode, 1);
    SNS_FIELD(z, "cb", s->cb, 1); SNS_FIELD(z, "db", s->db, 1); SNS_FIELD(z, "eb", s->eb, 1); SNS_FIELD(z, "fb", s->fb, 1);
    SNS_FIELD(z, "dma_source", s->dma_source, 4); SNS_FIELD(z, "dma_target", s->dma_target, 4);
    SNS_FIELD(z, "dma_count", s->dma_count, 2); SNS_FIELD(z, "dma_control", s->dma_control, 1);
    SNS_FIELD(z, "char_depth", s->char_depth, 1); SNS_FIELD(z, "char_width", s->char_width, 1);
    SNS_FIELD(z, "char_active", s->char_active, 1); SNS_FIELD(z, "char_line", s->char_line, 1);
    SNS_FIELD(z, "char_irqfl", s->char_irqfl, 1); SNS_FIELD(z, "char_irqen", s->char_irqen, 1);
    SNS_FIELD(z, "bitmap_2bpp", s->bitmap_2bpp, 1);
    dp_dm_bytes(z, "bitmap_registers", s->bitmap_registers, sizeof s->bitmap_registers);
    SNS_FIELD(z, "ma", s->ma, 2); SNS_FIELD(z, "mb", s->mb, 2); SNS_FIELD(z, "mr", s->mr, 8);
    SNS_FIELD(z, "md", s->md, 1); SNS_FIELD(z, "acm", s->acm, 1); SNS_FIELD(z, "overflow", s->overflow, 1);
    SNS_FIELD(z, "hcnt", s->hcnt, 2); SNS_FIELD(z, "vcnt", s->vcnt, 2); SNS_FIELD(z, "hcr", s->hcr, 2);
    SNS_FIELD(z, "vcr", s->vcr, 2); SNS_FIELD(z, "va", s->va, 4); SNS_FIELD(z, "vbit", s->vbit, 1);
    SNS_FIELD(z, "vb", s->vb, 1); SNS_FIELD(z, "hl", s->hl, 1);
}
static void snes_declare_sdd1(DpDomainMap *map, const snes_sdd1_t *d) {
    DpDm *z = dp_dm_domain(map, "sdd1");
    SNS_FIELD(z, "r4800", d->r4800, 1); SNS_FIELD(z, "r4801", d->r4801, 1);
    dp_dm_bytes(z, "bank", d->bank, sizeof d->bank);
    SNS_FIELD(z, "source", d->source, 4); SNS_FIELD(z, "window", d->window, 2); SNS_FIELD(z, "ready", d->ready, 1);
    SNS_FIELD(z, "planes", d->planes, 1); SNS_FIELD(z, "above", d->above, 2); SNS_FIELD(z, "before", d->before, 2);
    SNS_FIELD(z, "plane", d->plane, 1); SNS_FIELD(z, "row", d->row, 1); SNS_FIELD(z, "active", d->active, 1);
    dp_dm_bytes(z, "run", d->run, sizeof d->run);
    dp_dm_bytes(z, "past", d->past, sizeof d->past);
    dp_dm_bytes(z, "context", d->context, sizeof d->context);
}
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
    snes_declare_cpu(map, "scpu_regs", c);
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

    /* Complete runtime state beyond the reference-compared domains. */
    snes_declare_cpu_state(map, "scpu_state", c);
    z = dp_dm_domain(map, "smp_state");
    SNS_FIELD(z, "control", smp->control, 1); SNS_FIELD(z, "dsp_addr", smp->dsp_addr, 1);
    SNS_FIELD(z, "halted", smp->halted, 1);
    dp_dm_bytes(z, "timer_phase", smp->timer_phase, sizeof smp->timer_phase);
    dp_dm_bytes(z, "timer_out", smp->timer_out, sizeof smp->timer_out);
    dp_dm_bytes(z, "wip_phase", smp->wip_phase, sizeof smp->wip_phase);
    SNS_FIELD(z, "tick8k", smp->tick8k, 1); SNS_FIELD(z, "tick64k", smp->tick64k, 1);
    SNS_FIELD(z, "compat_clock", smp->compat_clock, 4); SNS_FIELD(z, "credit", smp->credit, 2);
    SNS_FIELD(z, "acc", smp->acc, 8); SNS_FIELD(z, "dsp_acc", smp->dsp_acc, 8);
    SNS_FIELD(z, "spc_cycles", smp->spc_cycles, 8);
    SNS_FIELD(z, "debt", smp->debt, 8);
    SNS_FIELD(z, "pout_pending_mask", smp->pout_pending_mask, 1);
    SNS_FIELD(z, "pause2", smp->pause2, 2);
    dp_dm_bytes(z, "pout_pending", smp->pout_pending, sizeof smp->pout_pending);
    z = dp_dm_domain(map, "dsp_state");
    SNS_FIELD(z, "due", machine.dsp.due, 4); SNS_FIELD(z, "count1", machine.dsp.count1, 2);
    SNS_FIELD(z, "count3", machine.dsp.count3, 2); SNS_FIELD(z, "count5", machine.dsp.count5, 2);
    SNS_FIELD(z, "noise", machine.dsp.noise, 2); SNS_FIELD(z, "echo_at", machine.dsp.echo_at, 2);
    SNS_FIELD(z, "echo_size", machine.dsp.echo_size, 2); SNS_FIELD(z, "echo_address", machine.dsp.echo_address, 2);
    SNS_FIELD(z, "pitch", machine.dsp.pitch, 2); SNS_FIELD(z, "step", machine.dsp.step, 2);
    SNS_FIELD(z, "entry", machine.dsp.entry, 2); SNS_FIELD(z, "next_block", machine.dsp.next_block, 2);
    SNS_FIELD(z, "output", machine.dsp.output, 2); SNS_FIELD(z, "adsr1", machine.dsp.adsr1, 1);
    SNS_FIELD(z, "header", machine.dsp.header, 1); SNS_FIELD(z, "data", machine.dsp.data, 1);
    SNS_FIELD(z, "srcn", machine.dsp.srcn, 1); SNS_FIELD(z, "ended", machine.dsp.ended, 1);
    SNS_FIELD(z, "endx", machine.dsp.endx, 1); SNS_FIELD(z, "envx", machine.dsp.envx, 1);
    SNS_FIELD(z, "outx", machine.dsp.outx, 1); SNS_FIELD(z, "pmon", machine.dsp.pmon, 1);
    SNS_FIELD(z, "non", machine.dsp.non, 1); SNS_FIELD(z, "eon", machine.dsp.eon, 1);
    SNS_FIELD(z, "dir", machine.dsp.dir, 1); SNS_FIELD(z, "esa", machine.dsp.esa, 1);
    SNS_FIELD(z, "echo_off", machine.dsp.echo_off, 1); SNS_FIELD(z, "kon", machine.dsp.kon, 1);
    SNS_FIELD(z, "koff", machine.dsp.koff, 1); SNS_FIELD(z, "kon_written", machine.dsp.kon_written, 1);
    SNS_FIELD(z, "key_poll", machine.dsp.key_poll, 1); SNS_FIELD(z, "history_at", machine.dsp.history_at, 1);
    SNS_FIELD(z, "clock", machine.dsp.clock, 1); SNS_FIELD(z, "ring_r", machine.dsp.ring_r, 2);
    SNS_FIELD(z, "ring_w", machine.dsp.ring_w, 2);
    dp_dm_bytes(z, "voice", machine.dsp.voice, sizeof machine.dsp.voice);
    dp_dm_bytes(z, "history", machine.dsp.history, sizeof machine.dsp.history);
    dp_dm_bytes(z, "mix", machine.dsp.mix, sizeof machine.dsp.mix);
    dp_dm_bytes(z, "echo_mix", machine.dsp.echo_mix, sizeof machine.dsp.echo_mix);
    dp_dm_bytes(z, "fir", machine.dsp.fir, sizeof machine.dsp.fir);
    dp_dm_bytes(z, "out", machine.dsp.out, sizeof machine.dsp.out);
    dp_dm_bytes(z, "ring", machine.dsp.ring, sizeof machine.dsp.ring);
    z = dp_dm_domain(map, "ppu_state");
    SNS_FIELD(z, "frame_start", machine.frame_start, 4); SNS_FIELD(z, "slice_end", machine.slice_end, 4);
    SNS_FIELD(z, "scanline", machine.scanline, 2); SNS_FIELD(z, "vblank_line", machine.vblank_line, 2);
    SNS_FIELD(z, "frame_phase", machine.frame_phase, 1); SNS_FIELD(z, "h_match", machine.h_match, 1);
    SNS_FIELD(z, "wip_pending", machine.wip_pending, 4); SNS_FIELD(z, "wip_pending_vc", machine.wip_pending_vc, 2);
    SNS_FIELD(z, "video_fraction", machine.video_fraction, 1); SNS_FIELD(z, "video_flags", machine.video_flags, 1);
    SNS_FIELD(z, "hdma_enable", machine.hdma_enable, 1);
    dp_dm_bytes(z, "hdma_run", machine.hdma_run, sizeof machine.hdma_run);
    dp_dm_bytes(z, "hdma_done", machine.hdma_done, sizeof machine.hdma_done);
    dp_dm_bytes(z, "hdma_count", machine.hdma_count, sizeof machine.hdma_count);
    dp_dm_bytes(z, "hdma_len", machine.hdma_len, sizeof machine.hdma_len);
    dp_dm_bytes(z, "hdma_rep", machine.hdma_rep, sizeof machine.hdma_rep);
    SNS_FIELD(z, "vmaddr", machine.vmaddr, 2); SNS_FIELD(z, "cgaddr", machine.cgaddr, 2);
    SNS_FIELD(z, "oamaddr", machine.oamaddr, 2);
    dp_dm_array(z, "scroll", machine.scroll, 2, 8);
    SNS_FIELD(z, "cg_latch", machine.cg_latch, 1); SNS_FIELD(z, "oam_latch", machine.oam_latch, 1);
    SNS_FIELD(z, "scroll_latch", machine.scroll_latch, 1); SNS_FIELD(z, "scroll_latch2", machine.scroll_latch2, 1);
    dp_dm_bytes(z, "m7", machine.m7, sizeof machine.m7); SNS_FIELD(z, "m7_latch", machine.m7_latch, 1);
    SNS_FIELD(z, "m7_hofs", machine.m7_hofs, 2); SNS_FIELD(z, "m7_vofs", machine.m7_vofs, 2);
    SNS_FIELD(z, "vram_prefetch", machine.vram_prefetch, 2); SNS_FIELD(z, "ophct", machine.ophct, 2);
    SNS_FIELD(z, "opvct", machine.opvct, 2); SNS_FIELD(z, "counters_latched", machine.counters_latched, 1);
    SNS_FIELD(z, "counter_toggle", machine.counter_toggle, 1); SNS_FIELD(z, "wrio", machine.wrio, 1);
    SNS_FIELD(z, "vline", machine.vline, 2); SNS_FIELD(z, "line_start", machine.line_start, 4);
    SNS_FIELD(z, "fixed_color", machine.fixed_color, 2); SNS_FIELD(z, "pal", machine.pal, 1);
    SNS_FIELD(z, "obj_range_over", machine.obj_range_over, 1); SNS_FIELD(z, "obj_time_over", machine.obj_time_over, 1);
    z = dp_dm_domain(map, "dma_state");
    SNS_FIELD(z, "mdma_prefetch", machine.mdma_prefetch, 1); SNS_FIELD(z, "mdma_prefetched", machine.mdma_prefetched, 1);
    SNS_FIELD(z, "mdma_fetch_pending", machine.mdma_fetch_pending, 1); SNS_FIELD(z, "mdma_mask", machine.mdma_mask, 1);
    SNS_FIELD(z, "mdma_phase", machine.mdma_phase, 1); SNS_FIELD(z, "mdma_left", machine.mdma_left, 4);
    SNS_FIELD(z, "mdma_clocks", machine.mdma_clocks, 4);
    SNS_FIELD(z, "mdma_sp", machine.mdma_sp, 1);
    SNS_FIELD(z, "dma_frac", machine.dma_frac, 1); SNS_FIELD(z, "dma_d", machine.dma_d, 1);
    SNS_FIELD(z, "dram_done", machine.dram_done, 1);
    SNS_FIELD(z, "dma_stolen", machine.dma_stolen, 4);
    z = dp_dm_domain(map, "io_state");
    SNS_FIELD(z, "memsel", machine.memsel, 1); SNS_FIELD(z, "vblank", machine.vblank, 1);
    SNS_FIELD(z, "hblank", machine.hblank, 1); SNS_FIELD(z, "joypad", machine.joypad, 2);
    SNS_FIELD(z, "joy_auto", machine.joy_auto, 2); SNS_FIELD(z, "joy_shift", machine.joy_shift, 2);
    SNS_FIELD(z, "joypad2", machine.joypad2, 2); SNS_FIELD(z, "joy2_auto", machine.joy2_auto, 2);
    SNS_FIELD(z, "joy2_shift", machine.joy2_shift, 2); SNS_FIELD(z, "joy2_present", machine.joy2_present, 1);
    SNS_FIELD(z, "joy2_count", machine.joy2_count, 1); SNS_FIELD(z, "joy_strobe", machine.joy_strobe, 1);
    SNS_FIELD(z, "joy_count", machine.joy_count, 1); SNS_FIELD(z, "joy_auto_enable", machine.joy_auto_enable, 1);
    SNS_FIELD(z, "joy_busy", machine.joy_busy, 1);
    SNS_FIELD(z, "mpy_a", machine.mpy_a, 1); SNS_FIELD(z, "div_l", machine.div_l, 1); SNS_FIELD(z, "div_h", machine.div_h, 1);
    SNS_FIELD(z, "rd_div", machine.rd_div, 2); SNS_FIELD(z, "rd_mpy", machine.rd_mpy, 2);
    SNS_FIELD(z, "htime", machine.htime, 2); SNS_FIELD(z, "vtime", machine.vtime, 2);
    SNS_FIELD(z, "timeup", machine.timeup, 1); SNS_FIELD(z, "h_irq_en", machine.h_irq_en, 1);
    SNS_FIELD(z, "v_irq_en", machine.v_irq_en, 1);
    SNS_FIELD(z, "spc_clock_hz", machine.spc_clock_hz, 4);
    SNS_FIELD(z, "mdma_bulk", machine.mdma_bulk, 1); SNS_FIELD(z, "spc_ports_in_ram", machine.spc_ports_in_ram, 1);
    SNS_FIELD(z, "s9x_idle_skip", machine.s9x_idle_skip, 1); SNS_FIELD(z, "s9x_apu_onecycle", machine.s9x_apu_onecycle, 1);
    SNS_FIELD(z, "cpu_wait_addr", machine.cpu_wait_addr, 4); SNS_FIELD(z, "cpu_wait_counter", machine.cpu_wait_counter, 4);
    SNS_FIELD(z, "smp_wait_addr1", machine.smp_wait_addr1, 2); SNS_FIELD(z, "smp_wait_addr2", machine.smp_wait_addr2, 2);
    SNS_FIELD(z, "smp_wait_counter", machine.smp_wait_counter, 4); SNS_FIELD(z, "smp_idle", machine.smp_idle, 1);
    SNS_FIELD(z, "smp_frozen", machine.smp_frozen, 1); SNS_FIELD(z, "smp_skip_sync", machine.smp_skip_sync, 1);
    SNS_FIELD(z, "pal", machine.pal, 1);
    SNS_FIELD(z, "frames", machine.frames, 4); SNS_FIELD(z, "apu_at", machine.apu_at, 4);
    SNS_FIELD(z, "rtc_at", machine.rtc_at, 4); SNS_FIELD(z, "rtc_fraction", machine.rtc_fraction, 8);
    z = dp_dm_domain(map, "mapper_state");
    SNS_FIELD(z, "sram_bytes", machine.sram_bytes, 4); SNS_FIELD(z, "sram_dirty", machine.sram_dirty, 1);
    SNS_FIELD(z, "dsp1_attached", machine.dsp1_attached, 1); SNS_FIELD(z, "fx_attached", machine.fx_attached, 1);
    SNS_FIELD(z, "fx_irq", machine.fx_irq, 1); SNS_FIELD(z, "sa1_attached", machine.sa1_attached, 1);
    SNS_FIELD(z, "sa1_cpu_irq", machine.sa1_cpu_irq, 1); SNS_FIELD(z, "sdd1_attached", machine.sdd1_attached, 1);
    SNS_FIELD(z, "spc7110_attached", machine.spc7110_attached, 1);
    SNS_FIELD(z, "spc7110_rtc_attached", machine.spc7110_rtc_attached, 1);
    SNS_FIELD(z, "srtc_attached", machine.srtc_attached, 1);
    SNS_FIELD(z, "obc1_attached", machine.obc1_attached, 1);
    SNS_FIELD(z, "upd_attached", machine.upd_attached, 1);
    SNS_FIELD(z, "cx4_attached", machine.cx4_attached, 1);
    SNS_FIELD(z, "st018_attached", machine.st018_attached, 1);
    if (machine.dsp1_attached) snes_declare_dsp1(map, &machine.dsp1);
    if (machine.fx_attached) {
        snes_declare_fx(map, &machine.fx);
        dp_dm_bytes(dp_dm_domain(map, "fx_ram"), "fx_ram", machine.fx_ram, snes_fx_ram_mask + 1u);
    }
    if (machine.sa1_attached) {
        dp_dm_bytes(dp_dm_domain(map, "sa1_iram"), "iram", machine.sa1.iram, sizeof machine.sa1.iram);
        dp_dm_bytes(dp_dm_domain(map, "sa1_bwram"), "bwram", machine.sa1.bwram, sizeof machine.sa1.bwram);
        snes_declare_sa1_state(map, &machine.sa1);
        snes_declare_cpu(map, "sa1_cpu_regs", &machine.sa1.cpu);
        snes_declare_cpu_state(map, "sa1_cpu_state", &machine.sa1.cpu);
    }
    if (machine.sdd1_attached) snes_declare_sdd1(map, &machine.sdd1);
    if (machine.spc7110_attached) {
        dp_dm_bytes(dp_dm_domain(map, "spc7110"), "state", &machine.spc7110, sizeof machine.spc7110);
        dp_dm_bytes(dp_dm_domain(map, "spc7110_ram"), "sram", machine.sram,
                    machine.sram_bytes ? machine.sram_bytes : 0x2000);
    }
    if (machine.spc7110_rtc_attached)
        dp_dm_bytes(dp_dm_domain(map, "epsonrtc"), "rtc", &machine.epsonrtc, sizeof machine.epsonrtc);
    if (machine.srtc_attached)
        dp_dm_bytes(dp_dm_domain(map, "srtc"), "srtc", &machine.srtc, sizeof machine.srtc);
    if (machine.obc1_attached)
        dp_dm_bytes(dp_dm_domain(map, "obc1"), "obc1", &machine.obc1, sizeof machine.obc1);
    if (machine.cx4_attached)
        dp_dm_bytes(dp_dm_domain(map, "cx4"), "cx4", &machine.cx4, sizeof machine.cx4);
    if (machine.upd_attached) { /* DSP-2/3/4 and ST010/ST011: one core */
        dp_dm_bytes(dp_dm_domain(map, "upd"), "upd", &machine.upd, sizeof machine.upd);
        if (machine.upd_attached >= SNES_UPD_ST010)
            dp_dm_bytes(dp_dm_domain(map, "upd_ram"), "ram", machine.sram, 4096);
    }
    /* the sound instruments: the frame's samples (collected at capture) and
     * the S-SMP's DSP writes (accumulated live, reset at the boundary) */
    z = dp_dm_domain(map, "audio");
    dp_dm_view(z, "pcm", snd_pcm_view, NULL);
    z = dp_dm_domain(map, "events");
    dp_dm_bytes_var(z, "rows", (const void *const *)&snd_events, &snd_events_len);
    dp_dm_tags(map, g_snes_tags, (unsigned)(sizeof g_snes_tags / sizeof *g_snes_tags));
    m->dmap = map;
}
#undef SNS_FIELD

// shared DP_DEST_* knowledge: the PPU data ports, the four ports to the sound CPU; a DMA names its
// B-bus register in the channel word (bus_dma)
static uint8_t bbus_dest(unsigned reg) {
    if (reg == 0x18 || reg == 0x19) return DP_DEST_VRAM;
    if (reg == 0x22) return DP_DEST_CRAM;
    if (reg == 0x04) return DP_DEST_OAM;
    return reg >= 0x40 && reg < 0x80 ? DP_DEST_AUDIO : DP_DEST_NONE;
}
static uint8_t data_dest(DpMachine *m, uint32_t a) {
    (void)m;
    const unsigned bank = a >> 16 & 0x7f;
    return bank < 0x40 && (a & 0xff00) == 0x2100 ? bbus_dest(a & 0xff) : DP_DEST_NONE;
}
static uint8_t copy_dest(DpMachine *m, unsigned channel) { (void)m; return bbus_dest(channel >> 12 & 0xff); }

// Coverage context: K, DBR, direct page and the M/X/E flags packed
// (snes_ctx_pack, K lowest), the key the recompiler instances use.
static uint64_t snes_cov_context(DpMachine *m) {
    (void)m;
    const snes_cpu_t *c = &machine.cpu;
    return snes_ctx_pack(c->k, c->dbr, c->d, c->p, c->e);
}

// The 65C816 vectors at the end of bank 0: native ($FFE4-$FFEE) and emulation ($FFF4-$FFFE, reset is
// already the natural entry; $FFF6 is reserved).  A handler no run takes is still a forced code root.
static unsigned snes_vector_seeds(DpMachine *m, uint32_t *out, unsigned max) {
    (void)m;
    static const uint16_t cells[] = { 0xFFE4, 0xFFE6, 0xFFE8, 0xFFEA, 0xFFEE, 0xFFF4, 0xFFF8, 0xFFFA, 0xFFFE };
    unsigned n = 0;
    for (unsigned i = 0; i < sizeof cells / sizeof *cells && n < max; i++) {
        const uint32_t a = cells[i];
        const uint32_t t = (uint32_t)snes_peek(a) | ((uint32_t)snes_peek(a + 1) << 8);
        if (!(t & 0x8000u) || snes_rom_index(t) < 0) continue;
        unsigned pad = 1;
        for (unsigned k = 0; k < 8 && pad; k++) {
            const uint8_t b = snes_peek(t + k);
            pad = b == 0x00 || b == 0xff;
        }
        if (pad) continue;
        const uint32_t seed = t | (a < 0xFFF0 ? SNES_SEED_NATIVE : 0u);
        unsigned dup = 0;
        for (unsigned j = 0; j < n; j++) dup |= out[j] == seed;
        if (!dup) out[n++] = seed;
    }
    return n;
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
        .vector_seeds = snes_vector_seeds,
        .set_input = set_input, .frame_ns = 16639267, .frame = frame, .advance_frame = advance_frame, .render = render, .observe = observe, .observed_fetch = 1,
        .input_bits = 0xff, .input_bits_ext = DP_IN_C | DP_IN_X | DP_IN_Y | DP_IN_Z,
        .data_dest = data_dest, .copy_dest = copy_dest, .ram_index = ram_index, .ram_addr = ram_addr, .ram_view = ram_view, .ram_view_len = 0x20000,
        .history_dump = history_dump, .report_extra = spx_report, .export_extra = spx_export, .cut_pc = cut_pc, .cut_sp = cut_sp, .ram_size = 0x20000, .work_ram_base = 0x7e0000, .work_ram_len = 0x20000,
        .cov_context = snes_cov_context, .cov_ctx_digits = 10
    };
    const int map = snes_header_map(rom, size);
    const uint32_t sram_bytes = snes_header_sram_size(snes_header_byte(rom, size, map, 0x18));
    snes_init(rom, size, map, sram_bytes,
              snes_header_dsp1(rom, size, map), snes_header_sa1(rom, size, map),
              snes_header_fx(rom, size, map), snes_header_sdd1(rom, size, map));
    snes_firmware_load(NULL, NULL); /* DSP-2/3/4, ST010/ST011: $SNES_FIRMWARE, or the image's own */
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
    if (machine.pal) m.frame_ns = 19997200;   // 50 Hz cartridges, from the header
    reset_master_clocks = reset_clocks;
    machine.auto_joypad_offset = 0;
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
    { const char *ap = getenv("DEEPEEL_SNES_ALTPOLL"); machine.alt_poll_timings = ap && ap[0] == '1'; }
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
