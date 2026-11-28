// pcemach.c: the PC Engine bridge over m0boy's machine.  m0boy's pce.c is
// compiled into this file (its statics — the timer tick, the IRQ latch
// update, the line carry — are the clock this bridge steps), with its bus
// renamed so every non-WRAM access lands here first: the CPU's direct ROM
// windows are switched off (rom_bytes = 0 in the core's view), the bridge
// maps the pages itself and tells the observer about each access.
//
// The line clock is pce_frame's, one instruction at a time: a line gives
// the CPU 1365 master clocks (455 cycles at CSH, 1365/12 at CSL, the
// remainder carried), an instruction runs while the line's budget is
// positive, the overshoot is carried into the next line exactly as
// huc6280_run(cpu, cycles + n) carries it — so a stepped run and m0boy's
// frame loop execute the same instruction stream.
#define machine dp_pce_machine
#define pce_bus_read dp_pce_hw_read
#define pce_bus_write dp_pce_hw_write
#ifndef M0_TL
#define M0_TL
#endif
int pce_sat_hdw;
#include "pce.c"
#undef pce_bus_read
#undef pce_bus_write
#include "pce.h"
static void (*frame_hook_fn)(void);
static unsigned boot_master(void) { const char *e = getenv("PCE_BOOT0"); return e ? (unsigned)atoi(e) : 237u; }   // calibration knob: master clocks of the first line piece
int pce_vce_model;      // the VCE's vblank counter drives the VDC's phase re-arm (TurboNyma; PCEHawk rewinds at line 0)
static M0_TL int vce_vblank;      // the VCE vblank flag's state (TurboNyma model)
static M0_TL int vce_vb_left;     // master clocks until the next vblank edge
static M0_TL int vce_first_frame; // the reference's frame 0 is its 257-line boot frame (the VCE resets 237 master clocks into the hsync)
static M0_TL unsigned vce_frame_total;     // the current frame's line count: the VCE cycle that was current when the frame started
static M0_TL unsigned vce_frame_total_next; // the sample taken at the last vblank end, applied at the next frame boundary

// the display side of pce_frame's line loop, which the stepper replaces: first active line,
// then the row callback (watch picture) with the VCE applied
static void emit_row(unsigned line) {
    pce_t *p = &machine;
    if (line == 0) p->have_frame = 0;
    if (p->vdc.active_started && !p->have_frame) {
        p->first_active_line = line;
        p->have_frame = 1;
    }
    if (!p->row) return;
    const unsigned width = p->vdc.row_width < 1024 ? p->vdc.row_width : 1024;
    const uint16_t *lut = p->vce_final;
    for (unsigned x = 0; x < width; x++) p->rowbuf[x] = lut[p->vdc.linebuf[x] & 0x1FF];
    p->row(p->host, line, p->rowbuf, width);
}
#include <stdlib.h>

uint8_t pce_bus_read(uint16_t at);
void pce_bus_write(uint16_t at, uint8_t v);

typedef struct {
    pce_t m;
    unsigned carry;     // master clocks carried between lines
    unsigned line;      // 0..261
    int line_left;      // CPU cycles left in this line
    unsigned line_budget;
    int vb;             // the VCE vblank flag and the master clocks to its edge (the TurboNyma model)
    int vb_left;
    unsigned vft;       // the frame's line count (sampled at the last vblank end)
    unsigned vft2;      // and the staged one (applied at the next frame boundary)
    int first_frame;    // the VCE model's boot frame is still running
    int irq_defer;      // CPU cycles IRQ1 is still held back
} PceBridgeState;

static M0_TL uint8_t *rom;           // owned, header stripped
static M0_TL size_t rom_size;
static M0_TL uint32_t rom_pages;
static M0_TL uint8_t page_map[256];  // MPR value -> physical page, 0xFF: not ROM
static M0_TL int page_valid[256];
static M0_TL unsigned line_no, line_budget_;
static M0_TL int line_left;
static M0_TL DpPceObserver obs;
static M0_TL unsigned ref_phase = 258;   // VDC line the movie reference cuts its frames at (TurboNyma 258, PCEHawk 4: measured on the Bonk 3 movie)
static M0_TL unsigned fl_no; static M0_TL int pre_frames;
static M0_TL int st_port;            // ST0/ST1/ST2 in flight: the write is the hardware's

static void build_page_map(void) {
    for (unsigned v = 0; v < 256; v++) {
        page_valid[v] = 0;
        if (v >= 0x80 || !rom_pages) continue;
        uint32_t phys;
        if (rom_pages == 0x30) // 384 KiB: 256 KiB at $00-$3F, the 128 KiB tail at $40-$7F
            phys = v < 0x40 ? (v & 0x1F) : 0x20 + (v & 0x0F);
        else
            phys = v % rom_pages;
        page_map[v] = (uint8_t)phys;
        page_valid[v] = 1;
    }
}

static void line_start(void) {
    master_carry += 1365;
    const unsigned div = machine.cpu.speed ? 3u : 12u;
    line_budget_ = master_carry / div;
    master_carry %= div;
    line_left += (int)line_budget_; // the overshoot carries, as in huc6280_run
}

// which core recorded the movie being replayed: only the frame cut moves (the hardware model is the same)
void dp_pce_reference(int pcehawk) {
    extern unsigned pce_vdc_waits;
    extern unsigned pce_irq_delay, pce_timer_extra, pce_timer_phase;
    pce_irq_delay = pcehawk ? 0u : 44u;      // TurboNyma raises IRQ1 about 44 CPU cycles after the line end
    pce_timer_extra = pcehawk ? 1u : 0u;     // and its timer period is load + 1 ticks, first period 2 ticks longer
    pce_timer_phase = pcehawk ? 0u : 3u;
    { extern unsigned pce_timer_clk; pce_timer_clk = pcehawk ? 0u : 456u; }   // first timer period: 3 ticks and 480 prescaler cycles longer (measured on Shinobi)
    pce_sat_offset = pcehawk ? 0 : 2000; pce_sat_hdw = pcehawk ? 0 : 1;   // the SATB DMA starts at the end of the display window (HuC6270), the held VRAM access waits ~2000 master clocks longer
    pce_mys_w = 0;   // the mystery window is derived from the HuC6270 (48+16 dot clocks from the hsync start); PCE_MYS/PCE_MYSW override
    pce_vdc_waits = pcehawk ? 0u : 1u;   // PCEHawk has no VRAM wait states behind the SATB DMA (TurboNyma does)
    ref_phase = pcehawk ? 4u : 258u;
    pce_frame_start_line = ref_phase;
    if (!machine.frames && !fl_no) line_no = ref_phase % 262u;
    pce_vce_model = !pcehawk;   // the VCE's vblank counter (boot: 4095+30 master, then the 262/263-line cycle) re-arms the VDC
    machine.vdc.vsync_model = (uint8_t)pce_vce_model;
    if (pce_vce_model) {
        vce_vblank = 1; vce_vb_left = 4095 + 30;   // the VCE's power-on state (vblank set, the boot cycle 30 clocks longer)
        pre_frames = 0;       // the reference's frame 0 IS the boot frame (257 lines): report it, don't skip it
        vce_first_frame = 1;
        vce_frame_total = vce_frame_total_next = 262u;
        const unsigned div = machine.cpu.speed ? 3u : 12u;
        line_left = (int)(boot_master() / div);   // the VCE resets 237 master clocks into the hsync: the first line is that much shorter
        master_carry = boot_master() % div;       // and the line boundaries sit on the reference's scanline edges from here on
    }
}

// calibration: move the reference's frame cut (before the first frame)
void dp_pce_set_phase(unsigned line) {
    ref_phase = line;
    pce_frame_start_line = line;
    if (!machine.frames && !fl_no) line_no = line % 262u;
}

int dp_pce_init(const uint8_t *data, size_t size) {
    if (!data || size < 0x2000) return 0;
    size_t off = (size % 0x2000) == 512 ? 512 : 0;
    size_t n = size - off;
    if (n % 0x2000 || n > 0x100000) return 0;
    uint8_t *copy = malloc(n);
    if (!copy) return 0;
    memcpy(copy, data + off, n);
    dp_pce_close();
    rom = copy;
    rom_size = n;
    rom_pages = (uint32_t)(n / 0x2000);
    build_page_map();
    memset(&machine, 0, sizeof machine);
    machine.cpu.wram = machine.wram;
    machine.cpu.rom = rom;
    machine.cpu.rom_bytes = (uint32_t)rom_size;
    huc6280_power(&machine.cpu);
    pce_init(rom, (uint32_t)rom_size);
    // every cartridge read goes through the bridge from now on
    machine.cpu.rom_bytes = 0;
    huc6280_map(&machine.cpu);
    // the reference timing m0boy's pce_frame carries (tools/pce_dsy.c): frames cut at VDC line 258, one boot frame
    // before frame 1 whose end is not reported, the 263-line frame when the VCE asks for it
    pce_frame_start_line = ref_phase;
    pre_frames = 1;
    fl_no = getenv("PCE_BOOTFL") ? (unsigned)atoi(getenv("PCE_BOOTFL")) : 0;   // calibration: where in its 262-line cycle the frame grid starts
    line_no = (fl_no + pce_frame_start_line) % 262u;
    line_left = 0;
    line_start();
    machine.line_cycles = machine.cpu.cycles;
    return 1;
}

void dp_pce_close(void) {
    free(rom);
    rom = NULL;
    rom_size = 0;
    rom_pages = 0;
    memset(&obs, 0, sizeof obs);
}

size_t dp_pce_rom_size(void) { return rom_size; }
const uint8_t *dp_pce_rom(void) { return rom; }
void dp_pce_observe(const DpPceObserver *o) {
    if (o) obs = *o; else memset(&obs, 0, sizeof obs);
}

DpPceCpu dp_pce_cpu(void) {
    DpPceCpu c;
    const huc6280_t *k = &machine.cpu;
    c.a = k->a; c.x = k->x; c.y = k->y; c.s = k->s; c.p = k->p; c.pc = k->pc;
    memcpy(c.mpr, k->mpr, 8);
    c.irq_low = k->irq_low;
    c.irq_mask = k->irq_mask;
    c.speed = k->speed;
    return c;
}

void dp_pce_set_flags(uint8_t p) { machine.cpu.p = p; }
void dp_pce_set_pc(uint16_t pc) { machine.cpu.pc = pc; }
void dp_pce_set_a(uint8_t a) { machine.cpu.a = a; }
void dp_pce_set_sp(uint8_t s) { machine.cpu.s = s; }

// map the 16 KiB block `block` into the $4000-$7FFF window (both MPR pages):
// the bank view a music-rip seed's pc ($4000 + (rom & $3FFF)) must present
int dp_pce_bank16(uint32_t block) {
    int ok = 1;
    for (unsigned w = 0; w < 2; w++) {
        unsigned page = (unsigned)block * 2u + w, found = 0;
        for (unsigned v = 0; v < 0x80; v++)
            if (page_valid[v] && page_map[v] == page) { machine.cpu.mpr[2u + w] = (uint8_t)v; found = 1; break; }
        ok &= found;
    }
    return ok;
}

// the MPRs selected by `sel` take `v` (the closure's tam simulation: the lda #page / tam #mask motif)
void dp_pce_set_mpr_mask(uint32_t sel, uint8_t v) {
    for (unsigned i = 0; i < 8; i++)
        if (sel & (1u << i)) machine.cpu.mpr[i] = v;
    huc6280_map(&machine.cpu);
}

// map the physical ROM page into the window of pc and start there; 0 when no MPR value maps it
int dp_pce_enter(uint32_t rom_page, uint16_t pc) {
    for (unsigned v = 0; v < 0x80; v++)
        if (page_valid[v] && page_map[v] == rom_page) {
            machine.cpu.mpr[pc >> 13] = (uint8_t)v;
            machine.cpu.pc = pc;
            return 1;
        }
    return 0;
}

int64_t dp_pce_rom_index_mpr(const uint8_t *mpr, uint16_t addr) {
    uint8_t v = mpr[addr >> 13];
    if (!page_valid[v]) return -1;
    return (int64_t)page_map[v] * 0x2000 + (addr & 0x1FFF);
}

int64_t dp_pce_rom_index(uint16_t addr) { return dp_pce_rom_index_mpr(machine.cpu.mpr, addr); }

uint8_t dp_pce_peek(uint16_t addr) {
    uint8_t v = machine.cpu.mpr[addr >> 13];
    if (page_valid[v]) return rom[(size_t)page_map[v] * 0x2000 + (addr & 0x1FFF)];
    if (v >= 0xF8 && v <= 0xFB) return machine.wram[addr & 0x1FFF];
    return 0xFF;
}

// n bytes from addr (n <= 0x2000): one MPR lookup per 8 KiB page, the same bytes dp_pce_peek returns one by one
void dp_pce_peek_n(uint16_t addr, uint8_t *out, unsigned n) {
    while (n) {
        const unsigned off = addr & 0x1FFF, k = n < 0x2000 - off ? n : 0x2000 - off;
        const uint8_t v = machine.cpu.mpr[addr >> 13];
        if (page_valid[v]) memcpy(out, rom + (size_t)page_map[v] * 0x2000 + off, k);
        else if (v >= 0xF8 && v <= 0xFB) memcpy(out, machine.wram + off, k);
        else memset(out, 0xFF, k);
        out += k; n -= k; addr = (uint16_t)(addr + k);
    }
}

void dp_pce_poke(uint16_t addr, uint8_t v) {
    uint8_t m = machine.cpu.mpr[addr >> 13];
    if (m >= 0xF8 && m <= 0xFB) machine.wram[addr & 0x1FFF] = v;
}

// --- multitap (opt-in): the five-pad adapter, as the tool models it.  CLR (bit 1 of the
// $1000 write) high resets the scan to pad 1; each rising SEL while CLR is low steps to the
// next pad (up to 5); a read returns the current pad's nibble chosen by SEL.  The scan
// state is kept beside the machine, outside the snapshot: it is an observation model, not
// a hardware measurement, and forks that read the port restart from the scan they find.
static M0_TL int tap_on, tap_idx, tap_prev_sel;
static M0_TL uint8_t tap_pad[5];
int dp_pce_multitap_enabled(void) { return tap_on; }
void dp_pce_multitap(int on) { tap_on = on; tap_idx = 0; tap_prev_sel = 0; machine.pad_idx = 0; }   // the core counts the scanned ports itself: restart it with the adapter
void dp_pce_pad_n(unsigned n, uint8_t buttons) { if (n < 5) tap_pad[n] = buttons; }
unsigned dp_pce_tap_index(void) { return (unsigned)tap_idx; }
uint8_t dp_pce_pad_port_read(void) {
    if (!tap_on) return dp_pce_hw_read(0x1000);
    uint8_t in = tap_idx ? tap_pad[tap_idx] : machine.input;
    unsigned nibble = machine.pad_sel ? (in >> 4) & 0x0F : in & 0x0F;
    return (uint8_t)((0x0F ^ nibble) | 0x30 | 0x80);
}
void dp_pce_pad_port_write(uint8_t v) {
    if (tap_on) {
        int sel = v & 1, clr = (v >> 1) & 1;
        if (clr) tap_idx = 0;
        else if (sel && !tap_prev_sel && tap_idx < 4) tap_idx++;
        tap_prev_sel = sel;
    }
    dp_pce_hw_write(0x1000, v);
}

uint8_t pce_bus_read(uint16_t at) {
    uint8_t v = machine.cpu.mpr[at >> 13];
    if (page_valid[v]) {
        uint32_t cell = (uint32_t)page_map[v] * 0x2000 + (at & 0x1FFF);
        if (obs.rom_read) obs.rom_read(obs.user, cell, at);
        return rom[cell];
    }
    if (v == 0xFF) {
        uint8_t r = (at & 0x1C00) == 0x1000 ? dp_pce_pad_port_read() : dp_pce_hw_read(at & 0x1FFF);
        if (obs.io_read) obs.io_read(obs.user, at & 0x1FFF, r);
        return r;
    }
    return 0xFF; // unmapped pages (no CD, no expansion): open bus
}

void pce_bus_write(uint16_t at, uint8_t v) {
    uint8_t page = st_port ? 0xFF : machine.cpu.mpr[at >> 13];
    if (page == 0xFF) {
        if (obs.io_write) obs.io_write(obs.user, at & 0x1FFF, v);
        if ((at & 0x1C00) == 0x1000) dp_pce_pad_port_write(v);
        else dp_pce_hw_write(at & 0x1FFF, v);
    }
    // ROM pages and open bus ignore writes (HuCards without a mapper)
}

int dp_pce_irq_due(void) {
    return (machine.cpu.irq_low & machine.cpu.irq_mask) && !(machine.cpu.p & PCE_P_I);
}

// end of a line (the CPU has used its budget): the VDC/timer/IRQ events and the frame/line counters, as m0boy's pce_frame;
// returns 1 when the frame completed (the boot frame before frame 1 is not reported)

unsigned pce_vsync_extra = 0;   // CPU cycles the vsync's VD is held back (TurboNyma profile; calibration knob PCE_VSEXTRA)
static M0_TL int irq_defer;   // CPU cycles IRQ1 is still held back after a line end (TurboNyma profile)
static void vce_edge_advance(unsigned spent) {
    if (!pce_vce_model || vce_vb_left <= 0) return;
    vce_vb_left -= (int)(spent * (machine.cpu.speed ? 3u : 12u));
    while (vce_vb_left <= 0) {
        vce_vblank ^= 1;
        vce_vb_left += vce_vblank ? 4095 : (int)((machine.vce_cr & 4 ? 358995u : 357630u) - 4095);
        if (!vce_vblank) vce_frame_total_next = (machine.vce_cr & 4) ? 263u : 262u;   // the cycle's length is fixed at its reload; it governs the next frame
#ifdef PCE_TRACE
        if (pce_trace) fprintf(stderr, "V VCE %s lm=%llu cyc=%u left=%d\n", vce_vblank ? "VS" : "VSE", (unsigned long long)machine.line_master, machine.cpu.cycles, vce_vb_left);
#endif
        if (vce_vblank) vdc_vsync(&machine.vdc);   // the VS edge re-arms the phase machine mid-line; the line's step is skipped
    }
}
static int line_finish(void) {
    huc6280_t *c = &machine.cpu;
    int frame_done = 0;
        const unsigned total = (machine.vce_cr & 4) ? 263u : 262u;
        pce_cur_line = line_no;
        { extern unsigned vdc_master_per_cycle; static const unsigned rt[4] = { 4, 3, 2, 2 }; vdc_master_per_cycle = rt[machine.vce_cr & 3]; }
        const unsigned st_before = machine.vdc.status & 0x3F;
        if (line_no < 262 || pce_vce_model) vdc_line(&machine.vdc, line_no);   // the model steps the machine on every line, as the HuC6270 does
        machine.line_master += 1365;
        if (machine.vdc.sat_started) {
            static const unsigned ratio[4] = { 4, 3, 2, 2 };
            machine.vdc.sat_started = 0;
            const int tail = pce_sat_hdw ? (int)((((machine.vdc.hdr >> 8) & 0x7F) + 1 + (machine.vdc.hsr & 0x1F) + 1) * 8 * ratio[machine.vce_cr & 3]) : 0;   // HuC6270 starts the SATB DMA at the end of the display window, before HDE and HSW
            machine.sat_end = (uint64_t)((int64_t)machine.line_master - tail + 1024 * (int)ratio[machine.vce_cr & 3] + pce_sat_offset);
            machine.vdc_pending = 0;
        }
        if (line_no < 262) emit_row(line_no);
        machine.timer_clock += (c->speed ? (unsigned)line_budget_ : (unsigned)line_budget_ * 4u) * 64u;   // in 1/64 cycle
        while (machine.timer_clock >= pce_timer_div) {
            machine.timer_clock -= pce_timer_div;
            timer_tick();
        }
        update_irq();
        if (pce_irq_delay && !(st_before & 0x20u) && (machine.vdc.status & 0x20u)) { c->irq_low &= (uint8_t)~PCE_IQ_IRQ1; irq_defer = (int)pce_irq_delay + ((line_no <= 1 && (machine.vdc.status & 0x20u)) ? pce_vsync_extra : 0); }   // a freshly raised VD lands one defer later, wherever the VCE's vsync sits inside the line
        const uint32_t nominal_next = c->cycles + (uint32_t)line_left;   // line_left <= 0: the overshoot is inside the next line
        if (++fl_no >= (pce_vce_model ? (vce_first_frame ? 258u : vce_frame_total) : total)) {   // the reference's frame 0: the 237-master hsync piece + 257 full lines
            fl_no = 0;
            vce_first_frame = 0;
            vce_frame_total = vce_frame_total_next;
            if (pre_frames > 0) pre_frames--;
            else {
                machine.frames++;
                if (frame_hook_fn) frame_hook_fn();
                frame_done = 1;
            }
        }
#ifdef PCE_TRACE
        if (pce_trace) fprintf(stderr, "V LFIN ln=%u lm=%llu cyc=%u st=%02x vdnew=%u dfr=%d ph=%d cnt=%d vsr=%04x vdr=%03x vcr=%02x fd=%u\n",
            line_no, (unsigned long long)machine.line_master, c->cycles, machine.vdc.status,
            (machine.vdc.status & 0x20u) != 0 && !(st_before & 0x20u), irq_defer,
            machine.vdc.vphase, machine.vdc.vcounter, machine.vdc.vsr, machine.vdc.vdr, machine.vdc.vcr, frame_done);
#endif
        line_no = (fl_no + pce_frame_start_line) % total;
        line_start();
        machine.line_cycles = nominal_next;
    return frame_done;
}

unsigned dp_pce_step(int *frame_done) {
    huc6280_t *c = &machine.cpu;
    uint8_t op = dp_pce_peek(c->pc);
    st_port = !dp_pce_irq_due() && (op == 0x03 || op == 0x13 || op == 0x23);
    uint32_t before = c->cycles;
    huc6280_run(c, c->cycles + 1);
    st_port = 0;
    unsigned spent = c->cycles - before;
    if (frame_done) *frame_done = 0;
    line_left -= (int)spent;
    if (irq_defer > 0 && (irq_defer -= (int)spent) <= 0) { irq_defer = 0; update_irq(); }
    vce_edge_advance(spent);
    if (line_left <= 0) {
        int fd = line_finish();
        if (frame_done) *frame_done = fd;
    }
    return spent;
}

void dp_pce_raise(int source) {
    if (source == 1) machine.vdc.status |= VDCS_VD;
    else if (source == 2) machine.timer_irq = 1;
    update_irq();
}

void dp_pce_input(uint8_t buttons) { machine.input = buttons; }
uint8_t dp_pce_input_get(void) { return machine.input; }
uint32_t dp_pce_frames(void) { return machine.frames; }

// --- watch picture: the VDC's rows (RGB565, 256 or 352 wide) of the last frame ---
static M0_TL uint16_t watch_pix[262 * 352];
static M0_TL unsigned watch_w;
static void watch_row(void *host, unsigned line, const uint16_t *px, unsigned width) {
    (void)host;
    if (line >= 262 || width > 352) return;
    memcpy(watch_pix + (size_t)line * 352, px, width * sizeof *px);
    watch_w = width;
}
void dp_pce_watch_enable(int on) { machine.row = on ? watch_row : 0; machine.row_raw = 0; }
void dp_pce_set_frame_hook(void (*fn)(void)) { frame_hook_fn = fn; }
// the visible rows as ARGB (w x h); returns 0 before the first frame
int dp_pce_render(uint32_t *argb, unsigned cap, int *w, int *h) {
    unsigned ww = watch_w ? watch_w : machine.vdc.row_width, y0 = machine.first_active_line, hh = 232;   // from the picture's first line (not a fixed row), 232 lines high like the reference tile
    if (!ww || !machine.vdc.active_height || y0 + hh > 262 || ww * hh > cap) return 0;
    for (unsigned y = 0; y < hh; y++)
        for (unsigned x = 0; x < ww; x++) {
            uint16_t v = watch_pix[(size_t)(y0 + y) * 352 + x];
            unsigned r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
            argb[y * ww + x] = 0xFF000000u | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
        }
    *w = (int)ww; *h = (int)hh;
    return 1;
}

size_t dp_pce_state_size(void) { return sizeof(PceBridgeState); }

void dp_pce_save(void *dst) {
    PceBridgeState *s = dst;
    memcpy(&s->m, &machine, sizeof machine);
    s->carry = master_carry;
    s->line = line_no;
    s->line_left = line_left;
    s->line_budget = line_budget_;
    s->vb = vce_vblank;
    s->vb_left = vce_vb_left;
    s->vft = vce_frame_total;
    s->vft2 = vce_frame_total_next;
    s->first_frame = vce_first_frame;
    s->irq_defer = irq_defer;
}

void dp_pce_load(const void *src) {
    const PceBridgeState *s = src;
    // the saved image carries the saver's host pointers (another thread, or
    // another process): keep this instance's
    void (*const row)(void *, unsigned, const uint16_t *, unsigned) = machine.row;
    void *const host = machine.host;
    memcpy(&machine, &s->m, sizeof machine);
    machine.row = row;
    machine.host = host;
    machine.cpu.rom = rom;
    master_carry = s->carry;
    line_no = s->line;
    line_left = s->line_left;
    line_budget_ = s->line_budget;
    vce_vblank = s->vb;
    vce_vb_left = s->vb_left;
    vce_frame_total = s->vft;
    vce_frame_total_next = s->vft2;
    vce_first_frame = s->first_frame;
    irq_defer = s->irq_defer;
    machine.cpu.wram = machine.wram;
    machine.cpu.rom_bytes = 0;
    huc6280_map(&machine.cpu);
}

static uint64_t fnv(uint64_t h, const void *p, size_t n) {
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 0x100000001b3ull; }
    return h;
}

uint64_t dp_pce_state_hash(void) {
    const huc6280_t *c = &machine.cpu;
    uint64_t h = 0xcbf29ce484222325ull;
    uint8_t regs[16] = { c->a, c->x, c->y, c->s, c->p, (uint8_t)c->pc, (uint8_t)(c->pc >> 8),
                         c->irq_low, c->irq_mask, (uint8_t)c->speed, machine.input, machine.pad_sel,
                         machine.timer_enable, machine.timer_load, machine.timer_irq, (uint8_t)line_no };
    h = fnv(h, regs, sizeof regs);
    h = fnv(h, c->mpr, 8);
    h = fnv(h, machine.wram, sizeof machine.wram);
    const vdc_t *v = &machine.vdc;
    h = fnv(h, &v->select, (size_t)((const uint8_t *)&v->linebuf - (const uint8_t *)&v->select));
    return h;
}

uint64_t dp_pce_vram_hash(void) {
    return fnv(0xcbf29ce484222325ull, machine.vdc.vram, sizeof machine.vdc.vram);
}

uint8_t *dp_pce_wram(void) { return machine.wram; }
uint8_t *dp_pce_vram_bytes(void) { return (uint8_t *)machine.vdc.vram; }   // the whole VRAM, word units, little-endian on the host
uint8_t dp_pce_mpr(unsigned i) { return machine.cpu.mpr[i & 7]; }
void dp_pce_reset(void) {
    pce_reset();
    machine.cpu.rom_bytes = 0;
    huc6280_map(&machine.cpu);
    fl_no = 0;
    line_no = pce_frame_start_line % 262u;
    line_left = 0;
    line_start();
    if (pce_vce_model) {
        vce_vblank = 1; vce_vb_left = 4095 + 30;   // the VCE's power-on counter again
        pre_frames = 0;
        vce_first_frame = 1;
        vce_frame_total = vce_frame_total_next = 262u;
        const unsigned div = machine.cpu.speed ? 3u : 12u;
        line_left = (int)(boot_master() / div);
        master_carry = boot_master() % div;
    }
}

// --- fast frames: the native loop, one line per huc6280_run, the trace
// hook (huc6280.c built with PCE_TRACE) reporting each instruction
static M0_TL DpPceTraceFn trace_fn;
static M0_TL void *trace_user;

void dp_pce_trace(DpPceTraceFn fn, void *user) { trace_fn = fn; trace_user = user; }

uint16_t tr_pc_;   // the instruction the trace hook is on (the WRAM-write log's pc)
void pce_trace_step(uint16_t pc) {
    tr_pc_ = pc;
    uint8_t op = dp_pce_peek(pc);
    st_port = op == 0x03 || op == 0x13 || op == 0x23;
    if (trace_fn) trace_fn(trace_user, pc, op);
}

void pce_trace_dyn(uint16_t pc) { (void)pc; }
void pce_trace_wram_write(uint16_t at, uint8_t v) {
    if (pce_trace) fprintf(stderr, "WWM pc=%04x a=%04x=%02x\n", tr_pc_, (unsigned)at, (unsigned)v);   // the WRAM write stream (-DPCE_TRACE)
}
void pce_trace_regs(uint8_t a, uint8_t x, uint8_t y, uint8_t s, uint8_t p, uint32_t cyc) {
    if (pce_trace) fprintf(stderr, "I %04x a=%02x x=%02x y=%02x s=%02x p=%02x t=%u m=%02x%02x%02x%02x%02x%02x%02x%02x\n", tr_pc_, a, x, y, s, p, cyc,
        machine.cpu.mpr[0], machine.cpu.mpr[1], machine.cpu.mpr[2], machine.cpu.mpr[3], machine.cpu.mpr[4], machine.cpu.mpr[5], machine.cpu.mpr[6], machine.cpu.mpr[7]);   // calibration trace (-DPCE_TRACE)
}

static unsigned cut_cycles;          // the reference samples its WRAM this many CPU cycles before the frame's last line ends
static M0_TL uint8_t cut_wram[0x2000]; static M0_TL int cut_valid;
void dp_pce_set_cut(unsigned cycles) { cut_cycles = cycles; }
void dp_pce_run_frame(void) {
    huc6280_t *c = &machine.cpu;
    cut_valid = 0;
    for (;;) {
        uint32_t before = c->cycles;
        const unsigned total = (machine.vce_cr & 4) ? 263u : 262u;
        int chunk = irq_defer > 0 && irq_defer < line_left ? irq_defer : line_left > 0 ? line_left : 1;
        const int at_cut = cut_cycles && !cut_valid && fl_no + 1 == total;
        if (at_cut) {
            if (line_left <= (int)cut_cycles) { memcpy(cut_wram, machine.wram, sizeof cut_wram); cut_valid = 1; }
            else if (chunk > line_left - (int)cut_cycles) chunk = line_left - (int)cut_cycles;
        }
        if (pce_vce_model && vce_vb_left > 0) {   // end the chunk exactly on the next VCE edge, as the reference fires it there
            const unsigned div = c->speed ? 3u : 12u;
            const int to_edge = (vce_vb_left + (int)div - 1) / (int)div;
            if (to_edge > 0 && to_edge < chunk) chunk = to_edge;
        }
        huc6280_run(c, c->cycles + (uint32_t)chunk);
        st_port = 0;
        line_left -= (int)(c->cycles - before);
        if (irq_defer > 0 && (irq_defer -= (int)(c->cycles - before)) <= 0) { irq_defer = 0; update_irq(); }
        vce_edge_advance(c->cycles - before);
        if (line_left > 0) continue;
        if (line_finish()) return;
    }
}

uint8_t *dp_pce_wram_cut(void) { return cut_valid ? cut_wram : machine.wram; }   // the frame's WRAM as the reference samples it

// a coarse screen fingerprint (Go-Explore cells): the visible part of the
// BAT (its size from MWR, its origin from the scroll registers) on a 4x4
// tile grid, tile numbers quantised, and the vertical scroll in 32-pixel
// steps
uint64_t dp_pce_screen_key(void) {
    const vdc_t *d = &machine.vdc;
    static const unsigned widths[4] = { 32, 64, 128, 128 };
    unsigned w = widths[(d->mwr >> 4) & 3], h = (d->mwr & 0x40) ? 64 : 32;
    unsigned x0 = (d->bxr >> 3) & (w - 1), y0 = (d->byr >> 3) & (h - 1);
    uint64_t hsh = 0xcbf29ce484222325ull ^ (uint64_t)(d->byr >> 5);
    hsh *= 0x100000001b3ull;
    for (unsigned r = 0; r < 28; r += 4)
        for (unsigned c = 0; c < 32; c += 4) {
            unsigned at = ((y0 + r) & (h - 1)) * w + ((x0 + c) & (w - 1));
            hsh ^= (uint64_t)((d->vram[at & (VDC_VRAM_WORDS - 1)] & 0x7FF) >> 4);
            hsh *= 0x100000001b3ull;
        }
    return hsh;
}
