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
#include "../core/coverage.h"
#include "pce.c"
#undef pce_bus_read
#undef pce_bus_write
#include "../platform/pce/pce.h"
#include "../core/dpmachine.h"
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

enum { CD_SECTOR = 2048, CD_FIRST_RAM = 0x68, CD_RAM_SIZE = 0x40000 };
typedef struct {
    uint8_t ram[CD_RAM_SIZE];
    struct {
        uint32_t source;
        uint16_t begin, end;
    } origin[CD_RAM_SIZE / CD_SECTOR];
    uint8_t adpcm[65536];
    uint16_t adpcm_pos;
    uint32_t base[2];
    uint8_t audio_playing, audio_mode, audio_paused, audio_wrapped;
    uint64_t audio_start, audio_end, audio_clock;
    uint64_t audio_fade_end;
    uint32_t audio_fade_duration;
    uint8_t waiting_vsync;
    uint32_t vsync_frame;
    uint8_t irq_a, irq_x, irq_y;
    uint8_t backup[2048];
    uint8_t backup_enabled;
    uint8_t boot_pending;
    uint8_t ports[16];
    uint16_t adpcm_addr, adpcm_read;
    uint32_t adpcm_dma_phase;
    uint64_t adpcm_remaining, adpcm_duration;
    uint8_t adpcm_repeat, adpcm_rate, adpcm_step;
    uint16_t adpcm_start;
    uint32_t adpcm_nibble, adpcm_phase, adpcm_length, adpcm_disc_source;
    uint8_t adpcm_streaming;
    int16_t adpcm_signal;
    uint64_t adpcm_fade_end;
    uint32_t adpcm_fade_duration;
    uint8_t scsi_phase, scsi_count, scsi_status, scsi_sense;
    uint8_t scsi_command[10];
    uint32_t scsi_pos, scsi_end;
    uint8_t scsi_reply[18];
    uint8_t scsi_reply_len;
    uint32_t psg_driver;
    uint8_t psg_system;
    uint16_t psg_tables[7];
    uint8_t psg_tables_set;
    uint64_t sound_clock; // Presentation clock, excluded from exploration deduplication.
} PceCdState;

static M0_TL PceCdState cd;
static int cd_trace_enabled, cd_coverage_profile;

void dp_pce_cd_hle_config(int trace, int coverage) {
    cd_trace_enabled = trace;
    cd_coverage_profile = coverage;
}
static M0_TL const uint8_t *disc;
static M0_TL size_t disc_size;
static M0_TL int cd_native_bios;
static M0_TL unsigned disc_lba, disc_track;
enum { CD_AUDIO_BYTES = 2352, CD_AUDIO_RATE = 44100, CD_MASTER_RATE = 21477270 };
typedef struct {
    unsigned number, lba, sectors;
    const uint8_t *pcm;
} PceCdTrack;
static M0_TL PceCdTrack cd_tracks[99];
static M0_TL unsigned cd_track_count;
enum { ADPCM_HISTORY = 2048 };
typedef struct { uint64_t at; int16_t value; } PceAdpcmOutput;
static M0_TL PceAdpcmOutput adpcm_output[ADPCM_HISTORY];
static M0_TL unsigned adpcm_output_next, adpcm_output_count;
static M0_TL uint32_t disc_copy;
static M0_TL uint32_t disc_copy_size;
static M0_TL unsigned disc_copy_channel;
static M0_TL unsigned char bios_missing[256], psg_missing[256];

enum { ARCADE_RAM_SIZE = 0x200000 };
typedef struct {
    uint32_t base;
    uint16_t offset, increment;
    uint8_t control;
} PceArcadePort;

typedef struct {
    PceArcadePort port[4];
    uint32_t shift;
    uint8_t shift_amount, rotate_amount;
    uint64_t ram_hash;
    uint8_t ram[ARCADE_RAM_SIZE];
} PceArcade;

static M0_TL PceArcade *arcade;

int dp_pce_cd_arcade_enable(void) {
    if (!disc) return 0;
    if (!arcade) arcade = calloc(1, sizeof *arcade);
    return arcade != NULL;
}

static int arcade_bank(unsigned page) {
    return arcade && page >= 0x40 && page <= 0x43;
}

static unsigned arcade_offset(const PceArcadePort *port) {
    return port->offset | (port->control & 8 ? 0xFF0000u : 0);
}

static uint64_t arcade_byte_key(uint32_t address, uint8_t value) {
    if (!value) return 0;
    uint64_t key = ((uint64_t)address << 8) | value;
    key = (key ^ (key >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    key = (key ^ (key >> 27)) * UINT64_C(0x94d049bb133111eb);
    return key ^ (key >> 31);
}

static uint8_t arcade_data(PceArcadePort *port, int write, uint8_t value) {
    unsigned address = port->base + (port->control & 2 ? arcade_offset(port) : 0);
    address &= ARCADE_RAM_SIZE - 1;
    if (write) {
        arcade->ram_hash ^= arcade_byte_key(address, arcade->ram[address]) ^
                            arcade_byte_key(address, value);
        arcade->ram[address] = value;
    }
    if (port->control & 1) {
        if (port->control & 0x10)
            port->base = (port->base + port->increment) & 0xFFFFFF;
        else
            port->offset += port->increment;
    }
    return arcade->ram[address];
}

static uint32_t arcade_set_byte(uint32_t word, unsigned byte, uint8_t value) {
    unsigned shift = byte * 8;
    return (word & ~(0xFFu << shift)) | (uint32_t)value << shift;
}

static uint8_t arcade_register(unsigned reg, int write, uint8_t value) {
    if (!arcade) return 0xFF;
    if (reg < 0x80) {
        PceArcadePort *port = &arcade->port[(reg >> 4) & 3];
        unsigned index = reg & 15;
        switch (index) {
        case 0: case 1:
            return arcade_data(port, write, value);
        case 2: case 3: case 4:
            if (write) port->base = arcade_set_byte(port->base, index - 2, value);
            return port->base >> ((index - 2) * 8);
        case 5: case 6: case 10:
            if (write) {
                if (index != 10) port->offset = arcade_set_byte(port->offset, index - 5, value);
                unsigned trigger = index == 10 ? 0x60 : (index - 4) * 0x20;
                if ((port->control & 0x60) == trigger)
                    port->base = (port->base + arcade_offset(port)) & 0xFFFFFF;
            }
            return index == 10 ? 0xFF : port->offset >> ((index - 5) * 8);
        case 7: case 8:
            if (write) port->increment = arcade_set_byte(port->increment, index - 7, value);
            return port->increment >> ((index - 7) * 8);
        case 9:
            if (write) port->control = value & 0x7F;
            return port->control;
        }
    } else if (reg >= 0xE0) {
        switch (reg) {
        case 0xE0: case 0xE1: case 0xE2: case 0xE3:
            if (write) arcade->shift = arcade_set_byte(arcade->shift, reg & 3, value);
            return arcade->shift >> ((reg & 3) * 8);
        case 0xE4:
            if (write) {
                arcade->shift_amount = value & 15;
                unsigned count = arcade->shift_amount;
                arcade->shift = count < 8 ? arcade->shift << count : arcade->shift >> (16 - count);
            }
            return arcade->shift_amount;
        case 0xE5:
            if (write) {
                arcade->rotate_amount = value & 15;
                unsigned count = (unsigned)(value & 15) | (value & 8 ? 16u : 0);
                if (count) arcade->shift = (arcade->shift << count) | (arcade->shift >> (32 - count));
            }
            return arcade->rotate_amount;
        case 0xFC: case 0xFD: return 0;
        case 0xFE: return 0x10;
        case 0xFF: return 0x51;
        }
    }
    return 0xFF;
}

static int cd_offset(uint8_t page, uint16_t addr) {
    if (!disc || page < CD_FIRST_RAM || page > 0x87) return -1;
    return (page - CD_FIRST_RAM) * 0x2000 + (addr & 0x1FFF);
}

static unsigned cd_word(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

static uint32_t cd_dword(const uint8_t *p) {
    return cd_word(p) | (uint32_t)cd_word(p + 2) << 16;
}

int dp_pce_cd_audio_attach(const uint8_t *data, size_t size) {
    if (!disc || !data || size < 12 || memcmp(data, "DPPCEAU1", 8)) return 0;
    unsigned count = cd_dword(data + 8);
    if (!count || count > 99 || size < 12 + 16 * count) return 0;
    PceCdTrack tracks[99];
    int matching_data = 0;
    for (unsigned i = 0; i < count; i++) {
        const uint8_t *entry = data + 12 + 16 * i;
        unsigned number = cd_dword(entry), lba = cd_dword(entry + 4);
        unsigned sectors = cd_dword(entry + 8), offset = cd_dword(entry + 12);
        if (!number || number > 99 || lba > 0xFFFFFF || sectors > 0x1000000 - lba ||
            (i && (number <= tracks[i - 1].number ||
                   lba < tracks[i - 1].lba + tracks[i - 1].sectors))) return 0;
        if (offset && (offset < 12 + 16 * count || offset > size ||
                       sectors > (size - offset) / CD_AUDIO_BYTES)) return 0;
        if (!offset && number == disc_track && lba == disc_lba &&
            sectors == disc_size / CD_SECTOR) matching_data = 1;
        tracks[i] = (PceCdTrack){number, lba, sectors, offset ? data + offset : NULL};
    }
    if (!matching_data) return 0;
    memcpy(cd_tracks, tracks, count * sizeof *tracks);
    cd_track_count = count;
    return 1;
}


int dp_pce_is_cd(const uint8_t *data, size_t size) {
    if (!data) return 0;
    if (size % CD_SECTOR == 16 && !memcmp(data + size - 16, "DPPCECD1", 8))
        size -= 16;
    return size >= 3 * CD_SECTOR && size <= UINT32_MAX - 0x10000u && size % CD_SECTOR == 0 &&
           !memcmp(data + CD_SECTOR + 32, "PC Engine CD-ROM SYSTEM", 23);
}

static void cd_load_ram(unsigned offset, unsigned source, unsigned count) {
    memcpy(cd.ram + offset, disc + source, count);
    while (count) {
        unsigned slot = offset / CD_SECTOR;
        unsigned begin = offset % CD_SECTOR;
        unsigned chunk = CD_SECTOR - begin < count ? CD_SECTOR - begin : count;
        cd.origin[slot].source = source;
        cd.origin[slot].begin = begin;
        cd.origin[slot].end = begin + chunk;
        offset += chunk;
        source += chunk;
        count -= chunk;
    }
}

static void cd_vdc_reg(unsigned reg, unsigned value);

static void cd_put_word(uint8_t *p, unsigned value) {
    p[0] = value;
    p[1] = value >> 8;
}

static void cd_backup_format(void) {
    memset(cd.backup, 0, sizeof cd.backup);
    memcpy(cd.backup, "HUBM", 4);
    cd_put_word(cd.backup + 4, 0x8000 + sizeof cd.backup);
    cd_put_word(cd.backup + 6, 0x8010);
}

size_t dp_pce_cd_bram(uint8_t *data, size_t size, int load) {
    if (!disc || !data || size != sizeof cd.backup) return 0;
    if (load) memcpy(cd.backup, data, size);
    else memcpy(data, cd.backup, size);
    return size;
}

static int cd_boot(void) {
    const uint8_t *ipl = disc + CD_SECTOR;
    unsigned sector = (unsigned)ipl[0] << 16 | (unsigned)ipl[1] << 8 | ipl[2];
    unsigned count = ipl[3], addr = cd_word(ipl + 4), entry = cd_word(ipl + 6);
    if (!count || sector + count > disc_size / CD_SECTOR ||
        addr < 0x4000 || addr % CD_SECTOR || addr + count * CD_SECTOR > 0xE000 ||
        entry < addr || entry >= addr + count * CD_SECTOR) return 0;
    for (unsigned i = 0; i < 5; i++)
        if (ipl[8 + i] > 7) return 0;
    memset(&cd, 0, sizeof cd);
    cd_backup_format();
    memset(bios_missing, 0, sizeof bios_missing);
    memset(psg_missing, 0, sizeof psg_missing);
    cd.base[0] = cd.base[1] = disc_lba;
    cd.boot_pending = 1;
    // The IPL inherits an initialized System Card display.
    cd_vdc_reg(10, 0x0202);
    cd_vdc_reg(11, 0x041F);
    cd_vdc_reg(12, 0x0F02);
    cd_vdc_reg(13, 223);
    cd_vdc_reg(14, 3);
    machine.wram[0xF3] = 8;
    cd_vdc_reg(5, 8);
    machine.cpu.mpr[0] = 0xFF;
    machine.cpu.mpr[1] = 0xF8;
    for (unsigned i = 0; i < 5; i++) machine.cpu.mpr[2 + i] = 0x80 + ipl[8 + i];
    machine.cpu.mpr[7] = 0;
    machine.cpu.s = 0xFF;
    machine.cpu.pc = entry;
    for (unsigned i = 0; i < count; i++) {
        uint16_t dest = addr + i * CD_SECTOR;
        int offset = cd_offset(machine.cpu.mpr[dest >> 13], dest);
        unsigned source = (sector + i) * CD_SECTOR;
        cd_load_ram(offset, source, CD_SECTOR);
    }
    huc6280_map(&machine.cpu);
    return 1;
}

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
    extern void pce_rcr_delay_init(void); pce_rcr_delay_init();
    pce_irq_delay = getenv("PCE_IRQ_DELAY") ? (unsigned)atoi(getenv("PCE_IRQ_DELAY")) : pcehawk ? 0u : 44u;      // TurboNyma raises IRQ1 about 44 CPU cycles after the line end (PCE_IRQ_DELAY: calibration)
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

static int cd_init(const uint8_t *data, size_t size, const uint8_t *bios, size_t bios_size) {
    if (!dp_pce_is_cd(data, size)) return 0;
    uint8_t boot[0x2000] = {0};
    if (!bios) {
        memset(boot + 0x200, 0x40, 5);
        boot[0x1FF5] = 0x80;
        for (unsigned i = 0x1FF6; i < 0x2000; i += 2) {
            boot[i] = (i - 0x1FF6) / 2;
            boot[i + 1] = 0xE2;
        }
    }
    if (!dp_pce_init(bios ? bios : boot, bios ? bios_size : sizeof boot)) return 0;
    disc = data;
    disc_size = size - size % CD_SECTOR;
    disc_lba = 0;
    disc_track = 1;
    if (size != disc_size) {
        const uint8_t *meta = data + disc_size + 8;
        disc_lba = cd_dword(meta);
        disc_track = cd_word(meta + 4);
        if (disc_lba > 0xFFFFFF || !disc_track || disc_track > 99) {
            dp_pce_close();
            return 0;
        }
    }
    if (bios) {
        cd_native_bios = 1;
        memset(&cd, 0, sizeof cd);
        cd_backup_format();
        return 1;
    }
    if (cd_boot()) return 1;
    dp_pce_close();
    return 0;
}

int dp_pce_cd_init_bios(const uint8_t *data, size_t size, const uint8_t *bios, size_t bios_size) {
    if (!bios || (bios_size != 0x40000 && bios_size != 0x40200)) return 0;
    return cd_init(data, size, bios, bios_size);
}

#ifndef _WIN32   // PE links no undefined weak reference
extern int pce_native __attribute__((weak));   // huc6280.c: 0 = the plain interpreter, no idle-loop fast path
#endif
int dp_pce_init(const uint8_t *data, size_t size) {
#ifndef _WIN32
    if (getenv("DP_PCE_INTERP") && &pce_native) pce_native = 0;
#endif
    if (!data) return 0;
    if (dp_pce_is_cd(data, size)) return cd_init(data, size, NULL, 0);
    if (size < 0x2000) return 0;
    size_t off = pce_header_bytes(size);
    size_t n = size - off;
    if (n % 0x2000 || n > 0x100000) return 0;
    uint8_t *copy = malloc(n);
    if (!copy) return 0;
    memcpy(copy, data + off, n);
    pce_unscramble(copy, (uint32_t)n);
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
    if (getenv("PCE_BOOT_ADD")) line_left += atoi(getenv("PCE_BOOT_ADD"));   // calibration: CPU cycles added to the first line (the boot phase inside the line)
    machine.line_cycles = machine.cpu.cycles;
    return 1;
}

void dp_pce_close(void) {
    free(arcade);
    arcade = NULL;
    disc = NULL;
    cd_native_bios = 0;
    cd_track_count = 0;
    adpcm_output_next = adpcm_output_count = 0;
    disc_size = 0;
    disc_copy_size = 0;
    free(rom);
    rom = NULL;
    rom_size = 0;
    rom_pages = 0;
    memset(&obs, 0, sizeof obs);
}

size_t dp_pce_rom_size(void) { return disc ? disc_size : rom_size; }
const uint8_t *dp_pce_rom(void) { return disc ? disc : rom; }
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
    if (disc) {
        int offset = cd_offset(v, addr);
        if (offset < 0) return -1;
        unsigned slot = (unsigned)offset / CD_SECTOR, byte = (unsigned)offset % CD_SECTOR;
        if (byte < cd.origin[slot].begin || byte >= cd.origin[slot].end) return -1;
        uint32_t source = cd.origin[slot].source + byte - cd.origin[slot].begin;
        return cd.ram[offset] == disc[source] ? (int64_t)source : -1;
    }
    if (!page_valid[v]) return -1;
    return (int64_t)page_map[v] * 0x2000 + (addr & 0x1FFF);
}

int64_t dp_pce_rom_index(uint16_t addr) { return dp_pce_rom_index_mpr(machine.cpu.mpr, addr); }

uint8_t dp_pce_peek(uint16_t addr) {
    uint8_t v = machine.cpu.mpr[addr >> 13];
    int offset = cd_offset(v, addr);
    if (offset >= 0) return cd.ram[offset];
    if (page_valid[v]) return rom[(size_t)page_map[v] * 0x2000 + (addr & 0x1FFF)];
    if (v >= 0xF8 && v <= 0xFB) return machine.wram[addr & 0x1FFF];
    return 0xFF;
}

// n bytes from addr (n <= 0x2000): one MPR lookup per 8 KiB page, the same bytes dp_pce_peek returns one by one
// memory area i (wram, vram, sat, vce) for the generic DSY writer; NULL past the last.  Words are little-endian bytes on the host.
const char *dp_pce_domain(unsigned i, const uint8_t **data, uint32_t *len) {
    switch (i) {
    case 0: *data = machine.wram; *len = sizeof machine.wram; return "wram";
    case 1: *data = (const uint8_t *)machine.vdc.vram; *len = sizeof machine.vdc.vram; return "vram";
    case 2: *data = (const uint8_t *)machine.vdc.sat; *len = sizeof machine.vdc.sat; return "sat";
    case 3: *data = (const uint8_t *)machine.vce_colors; *len = sizeof machine.vce_colors; return "vce";
    default: return NULL;
    }
}
void dp_pce_peek_n(uint16_t addr, uint8_t *out, unsigned n) {
    while (n) {
        const unsigned off = addr & 0x1FFF, k = n < 0x2000 - off ? n : 0x2000 - off;
        const uint8_t v = machine.cpu.mpr[addr >> 13];
        int offset = cd_offset(v, addr);
        if (offset >= 0) memcpy(out, cd.ram + offset, k);
        else if (page_valid[v]) memcpy(out, rom + (size_t)page_map[v] * 0x2000 + off, k);
        else if (v >= 0xF8 && v <= 0xFB) memcpy(out, machine.wram + off, k);
        else memset(out, 0xFF, k);
        out += k; n -= k; addr = (uint16_t)(addr + k);
    }
}

void dp_pce_poke(uint16_t addr, uint8_t v) {
    uint8_t m = machine.cpu.mpr[addr >> 13];
    int offset = cd_offset(m, addr);
    if (offset >= 0) cd.ram[offset] = v;
    else if (m >= 0xF8 && m <= 0xFB) machine.wram[addr & 0x1FFF] = v;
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

// BUSY and the three phase lines. REQ is asserted while ACK is low.
enum { SCSI_FREE = 0, SCSI_COMMAND = 0x90, SCSI_DATA = 0x88,
       SCSI_STATUS = 0x98, SCSI_MESSAGE = 0xB8 };

static void cd_update_irq(void) {
    if (disc && (cd.ports[2] & cd.ports[3] & 0x7C))
        machine.cpu.irq_low |= PCE_IQ_IRQ2;
    else if (disc)
        machine.cpu.irq_low &= ~PCE_IQ_IRQ2;
}

static void cd_scsi_status(unsigned sense) {
    if (sense) cd.scsi_sense = sense;
    cd.scsi_status = sense ? 2 : 0;
    cd.scsi_phase = SCSI_STATUS;
    cd.ports[3] = (cd.ports[3] & ~0x40) | 0x20;
}

static unsigned cd_leadout(void);
static unsigned cd_audio_address(const uint8_t *args, unsigned type, unsigned fallback);
static void cd_subq(uint8_t *data);
static int cd_toc(const uint8_t *args, uint8_t *data);

static void cd_audio_begin(unsigned begin, unsigned end, unsigned mode) {
    cd.audio_clock = cd.audio_start = (uint64_t)begin * (CD_MASTER_RATE / 75);
    cd.audio_end = (uint64_t)end * (CD_MASTER_RATE / 75);
    cd.audio_mode = mode;
    cd.audio_playing = 1;
    cd.audio_paused = cd.audio_wrapped = 0;
}

static void cd_scsi_command(void) {
    const uint8_t *cmd = cd.scsi_command;
    if (cd_trace_enabled) {
        fprintf(stderr, "pce-cd scsi frame=%u cdb=", machine.frames);
        for (unsigned i = 0; i < cd.scsi_count; i++) fprintf(stderr, "%02X", cmd[i]);
        fputc('\n', stderr);
    }
    cd.scsi_pos = cd.scsi_end = 0;
    cd.scsi_reply_len = 0;
    switch (cmd[0]) {
    case 0: // TEST UNIT READY
        cd_scsi_status(0);
        return;
    case 3: // REQUEST SENSE
        memset(cd.scsi_reply, 0, sizeof cd.scsi_reply);
        cd.scsi_reply[0] = 0x70;
        cd.scsi_reply[2] = cd.scsi_sense;
        cd.scsi_reply[7] = 10;
        cd.scsi_reply_len = cmd[4] < sizeof cd.scsi_reply ? cmd[4] : sizeof cd.scsi_reply;
        cd.scsi_end = cd.scsi_reply_len;
        cd.scsi_sense = 0;
        break;
    case 8: { // READ(6)
        unsigned lba = (unsigned)(cmd[1] & 31) << 16 | (unsigned)cmd[2] << 8 | cmd[3];
        unsigned sectors = cmd[4] ? cmd[4] : 256;
        if (lba < disc_lba || lba - disc_lba + sectors > disc_size / CD_SECTOR) {
            cd_scsi_status(5);
            return;
        }
        cd.scsi_pos = (lba - disc_lba) * CD_SECTOR;
        cd.scsi_end = cd.scsi_pos + sectors * CD_SECTOR;
        break;
    }
    case 0xD8: case 0xD9: { // Set CDDA start or end.
        unsigned current = cd.audio_clock / (CD_MASTER_RATE / 75);
        unsigned mode = cmd[1] & 3, type = cmd[9] & 0xC0;
        unsigned lba = cd_audio_address(cmd + (type ? 2 : 3), type,
                                       cmd[0] == 0xD8 ? current : cd_leadout());
        if (cmd[0] == 0xD9 && !mode) {
            cd.audio_playing = cd.audio_paused = 0;
            break;
        }
        unsigned begin = cmd[0] == 0xD8 ? lba : current;
        unsigned end = cmd[0] == 0xD9 ? lba : cd_leadout();
        if (end > cd_leadout() || begin >= end) {
            cd_scsi_status(5);
            return;
        }
        cd_audio_begin(begin, end, cmd[0] == 0xD8 && mode ? (mode & 2 ? 2 : 3) : mode);
        if (!mode) {
            cd.audio_playing = 0;
            cd.audio_paused = cmd[0] == 0xD8;
        }
        break;
    }
    case 0xDA: // Pause.
        cd.audio_paused |= cd.audio_playing;
        cd.audio_playing = 0;
        break;
    case 0xDD: // Read Subchannel Q.
        cd_subq(cd.scsi_reply);
        cd.scsi_end = cd.scsi_reply_len = 10;
        break;
    case 0xDE: { // Read directory information.
        unsigned type = cmd[1];
        uint8_t args[2] = {type, cmd[2]};
        if (type == 2 && cmd[2] == 0xAA) args[0] = 1;
        if (type > 2 || !cd_toc(args, cd.scsi_reply)) {
            cd_scsi_status(5);
            return;
        }
        if (type == 2 && cmd[2] == 0xAA) cd.scsi_reply[3] = 4;
        cd.scsi_end = cd.scsi_reply_len = type + 2;
        break;
    }
    default:
        cd_scsi_status(5);
        return;
    }
    if (cd.scsi_pos == cd.scsi_end) cd_scsi_status(0);
    else {
        cd.ports[3] |= 0x40;
        cd.scsi_phase = SCSI_DATA;
    }
}

static uint8_t cd_scsi_data(void) {
    switch (cd.scsi_phase) {
    case SCSI_DATA:
        return cd.scsi_reply_len ? cd.scsi_reply[cd.scsi_pos] : disc[cd.scsi_pos];
    case SCSI_STATUS:
        return cd.scsi_status;
    case SCSI_MESSAGE:
        return 0;
    default:
        return cd.ports[1];
    }
}

static void cd_scsi_ack(void) {
    switch (cd.scsi_phase) {
    case SCSI_COMMAND:
        cd.scsi_command[cd.scsi_count++] = cd.ports[1];
        if (cd.scsi_count == (cd.scsi_command[0] >= 0xD8 && cd.scsi_command[0] <= 0xDE ? 10 : 6))
            cd_scsi_command();
        break;
    case SCSI_DATA:
        if (!cd.scsi_reply_len) {
            if (!disc_copy_size) disc_copy = cd.scsi_pos;
            if (disc_copy + disc_copy_size == cd.scsi_pos) disc_copy_size++;
        }
        if (++cd.scsi_pos == cd.scsi_end) cd_scsi_status(0);
        break;
    case SCSI_STATUS:
        cd.scsi_phase = SCSI_MESSAGE;
        break;
    case SCSI_MESSAGE:
        cd.scsi_phase = SCSI_FREE;
        break;
    }
    cd_update_irq();
}

static uint8_t cd_pcm_level(unsigned port) {
    if (!cd.audio_playing) return 0;
    unsigned clocks_per_sector = CD_MASTER_RATE / 75;
    unsigned sector = cd.audio_clock / clocks_per_sector;
    for (unsigned i = 0; i < cd_track_count; i++) {
        const PceCdTrack *track = &cd_tracks[i];
        if (!track->pcm || sector < track->lba || sector - track->lba >= track->sectors) continue;
        unsigned sample = (cd.audio_clock % clocks_per_sector) * (CD_AUDIO_RATE / 75) /
                          clocks_per_sector;
        unsigned channel = cd.ports[3] & 2 ? 0 : 1;
        return track->pcm[(size_t)(sector - track->lba) * CD_AUDIO_BYTES +
                          sample * 4 + channel * 2 + (port - 5)];
    }
    return 0;
}

static uint8_t cd_port_read(unsigned port) {
    if ((port & 0x300) == 0x200) return arcade_register(port & 0xFF, 0, 0);
    if ((port & 0xC0) == 0xC0) {
        static const uint8_t signature[] = {0x00, 0xAA, 0x55, 0x03};
        return (port & 0x0C) ? 0xFF : signature[port & 3];
    }
    switch (port & 15) {
    case 0:
        return cd.scsi_phase | (cd.scsi_phase && !(cd.ports[2] & 0x80) ? 0x40 : 0);
    case 1:
        return cd_scsi_data();
    case 8: {
        uint8_t value = cd_scsi_data();
        if (cd.scsi_phase == SCSI_DATA && !(cd.ports[2] & 0x80)) cd_scsi_ack();
        return value;
    }
    case 3: {
        cd.backup_enabled = 0;
        uint8_t value = cd.ports[3];
        cd.ports[3] ^= 2;
        return value;
    }
    case 5: case 6:
        return cd_pcm_level(port & 15);
    case 7:
        return (cd.ports[7] & 0x7F) | (cd.backup_enabled ? 0x80 : 0);
    case 0xA:
        return cd.adpcm[cd.adpcm_read++];
    case 0xC:
        return (cd.adpcm_remaining ? 8 : 0) | (cd.ports[0xB] & 3 ? 4 : 0) | !!(cd.ports[3] & 8);
    }
    return cd.ports[port & 15];
}

static void cd_adpcm_emit(int16_t value);
static void cd_adpcm_start(void);
static void cd_fade(unsigned value);

static void cd_port_write(unsigned port, uint8_t value) {
    if ((port & 0x300) == 0x200) {
        arcade_register(port & 0xFF, 1, value);
        return;
    }
    switch (port &= 15) {
    case 0:
        cd.scsi_count = 0;
        cd.scsi_phase = SCSI_COMMAND;
        cd.ports[3] &= ~0x60;
        break;
    case 2:
        if ((value & 0x80) && !(cd.ports[2] & 0x80)) cd_scsi_ack();
        break;
    case 4:
        if (value & 2) {
            cd.scsi_phase = SCSI_FREE;
            cd.ports[3] &= ~0x7C;
        }
        break;
    case 3:
    case 0xC:
        return;
    case 7:
        if (value & 0x80) cd.backup_enabled = 1;
        break;
    case 8:
        cd.adpcm_addr = (cd.adpcm_addr & 0xFF00) | value;
        break;
    case 9:
        cd.adpcm_addr = (cd.adpcm_addr & 0xFF) | (unsigned)value << 8;
        break;
    case 0xA:
        cd.adpcm[cd.adpcm_pos++] = value;
        break;
    case 0xB:
        cd.adpcm_dma_phase = 0;
        break;
    case 0xD:
        if ((cd.ports[port] & 0x80) && !(value & 0x80)) {
            cd.adpcm_pos = cd.adpcm_read = 0;
            cd.adpcm_length = 0;
        }
        if (value & 0x10) cd.adpcm_length = cd.adpcm_addr ? cd.adpcm_addr : 65536;
        if (value & 8) cd.adpcm_read = cd.adpcm_addr;
        if (value & 2) cd.adpcm_pos = cd.adpcm_addr;
        if ((value & 0x40) && !(cd.ports[port] & 0x40) && cd.adpcm_length) {
            cd.adpcm_start = cd.adpcm_read;
            cd.adpcm_repeat = cd.adpcm_streaming = 0;
            cd_adpcm_start();
        } else if (!(value & 0x40)) {
            if (cd.adpcm_remaining) cd_adpcm_emit(0);
            cd.adpcm_remaining = 0;
            if (!(value & 0x20)) cd.ports[3] &= ~0x0C;
        }
        break;
    case 0xE:
        cd.adpcm_rate = value & 15;
        break;
    case 0xF:
        cd_fade(value & 15);
        break;
    }
    cd.ports[port] = value;
    cd_update_irq();
}

static uint8_t arcade_bank_access(unsigned page, unsigned at, int write, uint8_t value) {
    unsigned reg = (page - 0x40) * 16 + (at & 1);
    uint8_t result = arcade_register(reg, write, value);
    if (write && obs.io_write) obs.io_write(obs.user, 0x1A00 + reg, value);
    if (!write && obs.io_read) obs.io_read(obs.user, 0x1A00 + reg, result);
    return result;
}

uint8_t pce_bus_read(uint16_t at) {
    uint8_t v = machine.cpu.mpr[at >> 13];
    int offset = cd_offset(v, at);
    if (offset >= 0) return cd.ram[offset];
    if (arcade_bank(v)) return arcade_bank_access(v, at, 0, 0);
    if (page_valid[v]) {
        uint32_t cell = (uint32_t)page_map[v] * 0x2000 + (at & 0x1FFF);
        if (!disc && obs.rom_read) obs.rom_read(obs.user, cell, at);
        return rom[cell];
    }
    if (disc && v == 0xF7 && cd.backup_enabled && (at & 0x1FFF) < sizeof cd.backup)
        return cd.backup[at & 0x1FFF];
    if (v == 0xFF) {
        unsigned reg = at & 0x1FFF;
        int cd_io = disc && (reg & 0x1C00) == 0x1800;
        uint8_t r = cd_io ? cd_port_read(reg & 0x3FF) :
                    (reg & 0x1C00) == 0x1000 ? dp_pce_pad_port_read() : dp_pce_hw_read(reg);
        if (obs.io_read && (cd_io || !obs.hle_only)) obs.io_read(obs.user, reg, r);
        return r;
    }
    return 0xFF; // unmapped pages (no CD, no expansion): open bus
}

void pce_bus_write(uint16_t at, uint8_t v) {
    uint8_t page = st_port ? 0xFF : machine.cpu.mpr[at >> 13];
    int offset = cd_offset(page, at);
    if (offset >= 0) cd.ram[offset] = v;
    else if (arcade_bank(page)) arcade_bank_access(page, at, 1, v);
    else if (disc && page == 0xF7 && cd.backup_enabled && (at & 0x1FFF) < sizeof cd.backup)
        cd.backup[at & 0x1FFF] = v;
    else if (page == 0xFF) {
        int cd_io = disc && (at & 0x1C00) == 0x1800;
        if (obs.io_write && (cd_io || !obs.hle_only)) obs.io_write(obs.user, at & 0x1FFF, v);
        if (cd_io) cd_port_write(at & 0x3FF, v);
        else if ((at & 0x1C00) == 0x1000) dp_pce_pad_port_write(v);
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
static M0_TL unsigned pce_rcr_delay;   // set by pce_rcr_delay_init()
void pce_rcr_delay_init(void) { pce_rcr_delay = getenv("PCE_RCR_DELAY") ? (unsigned)atoi(getenv("PCE_RCR_DELAY")) : 0u; }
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
        if (pce_rcr_delay && !(st_before & 0x04u) && (machine.vdc.status & 0x04u) && !irq_defer) { c->irq_low &= (uint8_t)~PCE_IQ_IRQ1; irq_defer = (int)pce_rcr_delay; }   // PCE_RCR_DELAY: the raster compare IRQ lands this many cycles into the line (calibration)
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

static int cd_read(unsigned sector, unsigned mode, unsigned addr, unsigned bytes) {
    if (!bytes || (uint64_t)sector * CD_SECTOR + bytes > disc_size) return 0;
    uint32_t source = sector * CD_SECTOR;
    disc_copy_channel = DP_COPY_DMA;
    if (mode >= 2 && mode <= 6) {
        int offset = cd_offset((uint8_t)addr, 0);
        if (addr <= 0xFF && arcade_bank(addr)) {
            for (unsigned i = 0; i < bytes; i++)
                arcade_bank_access(addr, i, 1, disc[source + i]);
        } else {
            if (offset < 0 || bytes > sizeof cd.ram - (unsigned)offset) return 0;
            cd_load_ram(offset, source, bytes);
        }
    } else if (mode <= 1) {
        if (addr + bytes > 0x10000) return 0;
        for (unsigned i = 0; i < bytes;) {
            uint16_t dest = addr + i;
            uint8_t page = machine.cpu.mpr[dest >> 13];
            if (cd_offset(page, dest) < 0 && (page < 0xF8 || page > 0xFB)) return 0;
            i += 0x2000 - (dest & 0x1FFF);
        }
        for (unsigned i = 0; i < bytes;) {
            uint16_t dest = addr + i;
            unsigned chunk = 0x2000 - (dest & 0x1FFF);
            if (chunk > bytes - i) chunk = bytes - i;
            int offset = cd_offset(machine.cpu.mpr[dest >> 13], dest);
            if (offset >= 0) cd_load_ram(offset, source + i, chunk);
            else memcpy(machine.wram + (dest & 0x1FFF), disc + source + i, chunk);
            i += chunk;
        }
    } else if (mode == 0xFE || mode == 0xFF) {
        disc_copy_channel = DP_COPY_GB_VRAM;
        for (unsigned i = 0; i < bytes; i += 2) {
            unsigned low = disc[source + i];
            unsigned high = i + 1 < bytes ? disc[source + i + 1] : 0;
            machine.vdc.vram[(addr + i / 2) & 0x7FFF] = low | high << 8;
        }
    } else return 0;
    disc_copy = source;
    disc_copy_size = bytes;
    return 1;
}

uint32_t dp_pce_cd_copy(uint32_t *size, unsigned *channel) {
    *channel = disc_copy_channel;
    *size = disc_copy_size;
    disc_copy_size = 0;
    return disc_copy;
}

static unsigned cd_from_bcd(unsigned value) { return (value >> 4) * 10 + (value & 15); }

static unsigned cd_leadout(void) {
    if (!cd_track_count) return disc_lba + disc_size / CD_SECTOR;
    const PceCdTrack *last = &cd_tracks[cd_track_count - 1];
    return last->lba + last->sectors;
}

static unsigned cd_audio_address(const uint8_t *args, unsigned type, unsigned fallback) {
    switch (type >> 6) {
    case 0: return (unsigned)args[0] << 16 | (unsigned)args[1] << 8 | args[2];
    case 1: {
        unsigned msf = (cd_from_bcd(args[0]) * 60 + cd_from_bcd(args[1])) * 75 + cd_from_bcd(args[2]);
        return msf >= 150 ? msf - 150 : 0;
    }
    case 2:
        for (unsigned i = 0; i < cd_track_count; i++)
            if (cd_tracks[i].number == cd_from_bcd(args[0])) return cd_tracks[i].lba;
        return UINT32_MAX;
    default: return fallback;
    }
}

static unsigned cd_to_bcd(unsigned value) { return (value / 10 << 4) | (value % 10); }

static void cd_msf(uint8_t *dest, unsigned frames) {
    dest[0] = cd_to_bcd(frames / 4500);
    dest[1] = cd_to_bcd(frames / 75 % 60);
    dest[2] = cd_to_bcd(frames % 75);
}

static void cd_subq(uint8_t *data) {
    unsigned lba = cd.audio_clock / (CD_MASTER_RATE / 75);
    unsigned start = disc_lba, number = disc_track, control = 4;
    for (unsigned i = 0; i < cd_track_count && cd_tracks[i].lba <= lba; i++) {
        start = cd_tracks[i].lba;
        number = cd_tracks[i].number;
        control = cd_tracks[i].pcm ? 0 : 4;
    }
    data[0] = cd.audio_playing ? 0 : cd.audio_paused ? 2 : 3;
    data[1] = (control << 4) | 1;
    data[2] = cd_to_bcd(number);
    data[3] = 1;
    cd_msf(data + 4, lba >= start ? lba - start : 0);
    cd_msf(data + 7, lba + 150);
}

static int cd_toc(const uint8_t *args, uint8_t *data) {
    unsigned type = args[0], lba = cd_leadout(), control = 0;
    memset(data, 0, 4);
    if (type > 3) return 0;
    if (!type) {
        data[0] = cd_to_bcd(cd_track_count ? cd_tracks[0].number : disc_track);
        data[1] = cd_to_bcd(cd_track_count ? cd_tracks[cd_track_count - 1].number : disc_track);
    } else {
        if (type >= 2) {
            unsigned number = cd_from_bcd(args[1]);
            lba = UINT32_MAX;
            for (unsigned i = 0; i < cd_track_count; i++)
                if (cd_tracks[i].number == number) {
                    lba = cd_tracks[i].lba;
                    control = cd_tracks[i].pcm ? 0 : 4;
                    break;
                }
            if (!cd_track_count && number == disc_track) { lba = disc_lba; control = 4; }
            if (lba == UINT32_MAX) return 0;
        }
        if (type == 3) {
            data[0] = lba >> 16;
            data[1] = lba >> 8;
            data[2] = lba;
        } else {
            cd_msf(data, lba + 150);
        }
        data[3] = control;
    }
    return 1;
}

static void cd_fade(unsigned value) {
    if (value == 0 || value == 1) cd.audio_fade_duration = 0;
    if (value == 0 || value == 8 || value == 12) cd.adpcm_fade_duration = 0;
    if (value == 8 || value == 9 || value == 12 || value == 13) {
        cd.audio_fade_duration = value == 9 ? 6 * CD_MASTER_RATE : 5 * CD_MASTER_RATE / 2;
        cd.audio_fade_end = cd.sound_clock + cd.audio_fade_duration;
    } else if (value == 10 || value == 14) {
        cd.adpcm_fade_duration = value == 10 ? 6 * CD_MASTER_RATE : 5 * CD_MASTER_RATE / 2;
        cd.adpcm_fade_end = cd.sound_clock + cd.adpcm_fade_duration;
    }
}

static void cd_adpcm_emit_at(uint64_t at, int16_t value) {
    adpcm_output[adpcm_output_next] = (PceAdpcmOutput){at, value};
    adpcm_output_next = (adpcm_output_next + 1) % ADPCM_HISTORY;
    if (adpcm_output_count < ADPCM_HISTORY) adpcm_output_count++;
}

static void cd_adpcm_emit(int16_t value) {
    cd_adpcm_emit_at(cd.sound_clock, value);
}

static void cd_adpcm_start(void) {
    cd.adpcm_phase = cd.adpcm_nibble = cd.adpcm_step = 0;
    cd.adpcm_signal = 0;
    cd.adpcm_duration = (uint64_t)cd.adpcm_length * (16 - cd.adpcm_rate) * CD_MASTER_RATE / 16000;
    cd.adpcm_remaining = cd.adpcm_duration;
    cd.ports[3] &= ~0x0C;
    cd_adpcm_emit(0);
}

static int16_t cd_adpcm_decode(unsigned nibble) {
    static const unsigned steps[49] = {
          16,   17,   19,   21,   23,   25,   28,   31,   34,   37,
          41,   45,   50,   55,   60,   66,   73,   80,   88,   97,
         107,  118,  130,  143,  157,  173,  190,  209,  230,  253,
         279,  307,  337,  371,  408,  449,  494,  544,  598,  658,
         724,  796,  876,  963, 1060, 1166, 1282, 1411, 1552,
    };
    static const int adjust[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    unsigned step = steps[cd.adpcm_step];
    int delta = step / 8;
    if (nibble & 4) delta += step;
    if (nibble & 2) delta += step / 2;
    if (nibble & 1) delta += step / 4;
    int signal = cd.adpcm_signal + ((nibble & 8) ? -delta : delta);
    cd.adpcm_signal = signal < -2048 ? -2048 : signal > 2047 ? 2047 : signal;
    int index = cd.adpcm_step + adjust[nibble & 7];
    cd.adpcm_step = index < 0 ? 0 : index > 48 ? 48 : index;
    return cd.adpcm_signal * 16;
}

static void cd_adpcm_advance(unsigned master) {
    if (!cd.adpcm_remaining) return;
    unsigned elapsed = master < cd.adpcm_remaining ? master : (unsigned)cd.adpcm_remaining;
    uint32_t nibble_before = cd.adpcm_nibble;
    unsigned period = CD_MASTER_RATE * (16 - cd.adpcm_rate);
    uint64_t phase = cd.adpcm_phase + (uint64_t)elapsed * 32000u;
    while (phase >= period && cd.adpcm_nibble < cd.adpcm_length * 2) {
        phase -= period;
        unsigned n = cd.adpcm_nibble++;
        unsigned byte = cd.adpcm_streaming ? disc[cd.adpcm_disc_source + n / 2] :
                        cd.adpcm[(uint16_t)(cd.adpcm_start + n / 2)];
        uint64_t at = cd.sound_clock - (master - elapsed) - phase / 32000u;
        cd_adpcm_emit_at(at, cd_adpcm_decode(n & 1 ? byte & 15 : byte >> 4));
    }
    cd.adpcm_phase = phase % period;
    if (cd.adpcm_streaming && !disc_copy_size && cd.adpcm_nibble > nibble_before) {
        unsigned first = (nibble_before + 2 * CD_SECTOR - 1) / (2 * CD_SECTOR);
        unsigned last = (cd.adpcm_nibble - 1) / (2 * CD_SECTOR);
        if (last >= first) {
            disc_copy = cd.adpcm_disc_source + first * CD_SECTOR;
            disc_copy_size = (last - first + 1) * CD_SECTOR;
        }
    }
    uint64_t before = cd.adpcm_remaining;
    cd.adpcm_remaining -= elapsed;
    if (before >= cd.adpcm_duration / 2 && cd.adpcm_remaining < cd.adpcm_duration / 2)
        cd.ports[3] |= 4;
    if (!cd.adpcm_remaining) {
        if (cd.adpcm_repeat) cd_adpcm_start();
        else cd_adpcm_emit(0);
        cd.ports[3] |= 8;
    }
}

static unsigned cd_read_sector(unsigned base, unsigned sector) {
    unsigned lba = base + sector;
    return lba >= disc_lba ? lba - disc_lba : UINT32_MAX;
}

static void cd_hle_hw_write(uint16_t reg, uint8_t value) {
    if (obs.io_write) obs.io_write(obs.user, reg, value);
    dp_pce_hw_write(reg, value);
}

static void cd_vdc_reg(unsigned reg, unsigned value) {
    if (obs.io_write) {
        obs.io_write(obs.user, 0, reg);
        obs.io_write(obs.user, 2, value);
        obs.io_write(obs.user, 3, value >> 8);
    }
    vdc_write(&machine.vdc, 0, reg);
    vdc_write(&machine.vdc, 2, value);
    vdc_write(&machine.vdc, 3, value >> 8);
    machine.wram[0xF7] = reg;
}

static uint8_t cd_hle_read(uint16_t addr) {
    int64_t source = dp_pce_rom_index(addr);
    if (source >= 0 && obs.rom_read) obs.rom_read(obs.user, source, addr);
    return dp_pce_peek(addr);
}

// System Card PSG driver control. Track sequencing requires the driver itself.
static unsigned cd_psg_table_read(unsigned addr) {
    return addr >= 0x8000 && addr < 0xC000 ? cd_hle_read(addr) : 0;
}

static void cd_psg_observe_track(unsigned sound) {
    if ((cd.psg_tables_set & 3) != 3) return;
    uint8_t mpr4 = machine.cpu.mpr[4], mpr5 = machine.cpu.mpr[5];
    machine.cpu.mpr[4] = cd.psg_tables[0];
    machine.cpu.mpr[5] = cd.psg_tables[0] >> 8;
    unsigned index = cd.psg_tables[1] + 2 * sound;
    unsigned low = cd_psg_table_read(index);
    unsigned entry = low | cd_psg_table_read(index + 1) << 8;
    unsigned mask = cd_psg_table_read(entry++);
    for (unsigned channel = 0; channel < 6; channel++) {
        if (!(mask & (1u << channel))) continue;
        low = cd_psg_table_read(entry++);
        unsigned track = low | cd_psg_table_read(entry++) << 8;
        cd_psg_table_read(track);
    }
    machine.cpu.mpr[4] = mpr4;
    machine.cpu.mpr[5] = mpr5;
}

static int cd_psg_control(unsigned function, unsigned ax) {
    unsigned arg = ax & 0xFF;
    static const uint8_t timer_load[] = {115, 115, 115, 57, 28, 22};
    switch (function) {
    case 0:   // PSG_ON: timer (0) or IRQ (1).
        if (arg > 1) return 0;
        if (cd.psg_driver == 1 || arg == 0) cd_hle_hw_write(0x0C01, 0);
        cd.psg_driver = arg + 1;
        if (!arg) {
            cd_hle_hw_write(0x0C00, timer_load[cd.psg_system]);
            cd_hle_hw_write(0x0C01, 1);
        }
        return 1;
    case 1:   // PSG_OFF
        if (cd.psg_driver == 1) cd_hle_hw_write(0x0C01, 0);
        cd.psg_driver = 0;
        return 1;
    case 2:   // PSG_INIT
        if (arg >= sizeof timer_load) return 0;
        cd.psg_system = arg;
        cd.psg_tables_set = 0;
        if (cd.psg_driver == 1) cd_hle_hw_write(0x0C00, timer_load[arg]);
        cd_hle_hw_write(0x0801, 0);
        for (unsigned channel = 0; channel < 6; channel++) {
            cd_hle_hw_write(0x0800, channel);
            cd_hle_hw_write(0x0804, 0);
        }
        cd_hle_hw_write(0x0800, 0);
        return 1;
    case 3: case 4: case 5: case 6: case 7: case 8: case 9:
        // Bank pair, track index, waveform, envelope, FM, pitch and percussion tables.
        cd.psg_tables[function - 3] = ax;
        cd.psg_tables_set |= 1u << (function - 3);
        return 1;
    case 11: // PSG_PLAY
        if (!cd_coverage_profile || arg > 127) return 0;
        cd_psg_observe_track(arg);
        return 2;
    case 14: case 15: case 16: // Stop commands, with the sequencer bypassed.
    case 17: case 18: case 19: case 20: // Volume, continue, fade and delay.
        return cd_coverage_profile ? 2 : 0;
    default:
        return 0;
    }
}

static void cd_color_command(void) {
    unsigned command = machine.wram[0x21F];
    if (!command) return;
    for (unsigned sprite = 0; sprite < 2; sprite++) {
        unsigned slot = 0x220 + 3 * sprite;
        uint16_t addr = cd_word(machine.wram + slot);
        unsigned bytes = machine.wram[slot + 2] * 32u;
        if (!bytes) continue;
        cd_hle_hw_write(0x0402, 0);
        cd_hle_hw_write(0x0403, sprite);
        for (unsigned i = 0; i < bytes; i++, addr++) {
            unsigned reg = 0x0404 + (i & 1);
            if (command & 1) {
                uint8_t value = dp_pce_hw_read(reg);
                if (obs.io_read) obs.io_read(obs.user, reg, value);
                dp_pce_poke(addr, value);
            } else {
                cd_hle_hw_write(reg, cd_hle_read(addr));
            }
        }
    }
    machine.wram[0x21F] = 0;
}

static void cd_sample_pad(void) {
    uint8_t old = machine.wram[0x228], input = machine.input;
    machine.wram[0x232] = old;
    machine.wram[0x228] = input;
    machine.wram[0x22D] = input & ~old;
}

static unsigned cd_backup_checksum(const uint8_t *entry, unsigned size) {
    unsigned sum = 0;
    for (unsigned i = 4; i < size; i++) sum += entry[i];
    return sum & 0xFFFF;
}

static unsigned cd_backup_call(unsigned code, uint8_t *args) {
    uint16_t ax = cd_word(args), bx = cd_word(args + 2);
    unsigned count = cd_word(args + 4), offset = cd_word(args + 6);
    if (code == 0x18) {
        static const char password[] = "!BM FORMAT!";
        for (unsigned i = 0; i < sizeof password - 1; i++)
            if (cd_hle_read(ax + i) != password[i]) return 1;
        cd_backup_format();
        return 0;
    }
    unsigned limit = cd_word(cd.backup + 4) - 0x8000u;
    unsigned end = cd_word(cd.backup + 6) - 0x8000u;
    if (memcmp(cd.backup, "HUBM", 4) || limit > sizeof cd.backup ||
        end < 16 || end > limit || limit - end < 2) return 0xFF;
    if (code == 0x19) {
        cd_put_word(args + 4, limit - end > 18 ? limit - end - 18 : 0);
        return 0;
    }

    unsigned at = 16, length = 0, index = 0;
    for (; at < end; at += length) {
        length = cd_word(cd.backup + at);
        if (length < 16 || length > end - at) return 0xFF;
        index++;
        if (code == 0x1D) {
            if (index != args[0]) continue;
        } else {
            unsigned key = 0;
            while (key < 12 && cd_hle_read(ax + key) == cd.backup[at + 4 + key]) key++;
            if (key != 12) continue;
        }
        break;
    }
    if (at == end) length = 0;
    uint8_t *entry = cd.backup + at;
    if (code == 0x1D) {
        args[0] = index;
        if (!length) return 1;
        for (unsigned i = 0; i < 12; i++) dp_pce_poke(bx + i, entry[4 + i]);
        dp_pce_poke(bx + 12, length - 16);
        dp_pce_poke(bx + 13, (length - 16) >> 8);
        return 0;
    }
    if (code == 0x1A) {
        if (!length) return 1;
        unsigned available = length - 16;
        if (offset >= available) count = 0;
        else if (count > available - offset) count = available - offset;
        for (unsigned i = 0; i < count; i++) dp_pce_poke(bx + i, entry[16 + offset + i]);
        cd_put_word(args + 4, count);
        return (uint16_t)(cd_word(entry + 2) + cd_backup_checksum(entry, length)) ? 2 : 0;
    }
    if (code == 0x1C) {
        if (!length) return 1;
        memmove(entry, entry + length, end - at - length + 2);
        cd_put_word(cd.backup + 6, 0x8000 + end - length);
        return 0;
    }

    unsigned required = 16 + offset + count;
    if (required > length) {
        unsigned growth = required - length;
        if (growth > limit - end - 2) return 1;
        memmove(entry + required, entry + length, end - at - length + 2);
        memset(entry + length, 0, growth);
        cd_put_word(cd.backup + 6, 0x8000 + end + growth);
        cd_put_word(entry, required);
        if (!length)
            for (unsigned i = 0; i < 12; i++) entry[4 + i] = cd_hle_read(ax + i);
        length = required;
    }
    for (unsigned i = 0; i < count; i++) entry[16 + offset + i] = cd_hle_read(bx + i);
    cd_put_word(entry + 2, 0u - cd_backup_checksum(entry, length));
    return 0;
}

static int cd_bios(void) {
    huc6280_t *cpu = &machine.cpu;
    unsigned pc = cpu->pc;
    if (cpu->mpr[7] == 0 && pc >= 0xE200 && pc <= 0xE204) {
        if (pc == 0xE204) {
            cd_hle_hw_write(0, machine.wram[0xF7]);
            cpu->a = cd.irq_a;
            cpu->x = cd.irq_x;
            cpu->y = cd.irq_y;
            return 0;
        }
        unsigned vector = pc - 0xE200;
        if (!vector) cd.ports[3] &= ~0x7C;
        else if (vector == 1 && !(machine.wram[0xF5] & 2)) {
            uint8_t vdc_status = dp_pce_hw_read(0);
            if (obs.io_read) obs.io_read(obs.user, 0, vdc_status);
            machine.wram[0xF6] = vdc_status;
            if (vdc_status & 0x20) {
                ++machine.wram[0x241];
                uint8_t select = machine.wram[0xF7];
                cd_vdc_reg(5, cd_word(machine.wram + 0xF3));
                if (!(machine.wram[0xF5] & 0x20)) {
                    cd_vdc_reg(7, cd_word(machine.wram + 0x20C));
                    cd_vdc_reg(8, cd_word(machine.wram + 0x210));
                    cd_color_command();
                    ++machine.wram[0x249];
                    cd_sample_pad();
                }
                cd_hle_hw_write(0, select);
                machine.wram[0xF7] = select;
            }
            if ((vdc_status & 0x20) && (machine.wram[0xF5] & 0x10)) vector = 4;
            else if ((vdc_status & 4) && (machine.wram[0xF5] & 0x40)) vector = 5;
        } else if (vector == 2 && !(machine.wram[0xF5] & 4)) machine.timer_irq = 0;
        update_irq();
        unsigned enable = vector == 5 ? 0x40 : 1u << vector;
        if (!(machine.wram[0xF5] & enable)) return 0;
        uint16_t target = cd_word(machine.wram + 0x200 + 2 * vector);
        if (dp_pce_rom_index(target) < 0) return 0;
        if (vector >= 4) {
            cd.irq_a = cpu->a;
            cd.irq_x = cpu->x;
            cd.irq_y = cpu->y;
            dp_pce_poke(0x2100 | cpu->s--, 0xE2);
            dp_pce_poke(0x2100 | cpu->s--, 0x03);
        }
        cpu->pc = target;
        cpu->cycles += 6;
        return 1;
    }
    if (pc < 0xE000 || pc >= 0xE200 || cpu->mpr[7] != 0) return 0;
    unsigned code = (pc - 0xE000) / 3;
    if ((pc - 0xE000) % 3) return -1;
    uint8_t *args = machine.wram + 0xF8;
    unsigned ax = cd_word(args), bx = cd_word(args + 2);
    unsigned sector = (unsigned)args[4] << 16 | (unsigned)args[5] << 8 | args[6];
    unsigned mode = args[7], status = 0;
    int shortcut = 0;
    switch (code) {
    case 1:   // CD_RESET
        cd.audio_paused = 0;
        cd.audio_playing = 0;
        cd.audio_clock = 0;
        break;
    case 8:   // CD_PAUSE
        cd.audio_paused |= cd.audio_playing;
        cd.audio_playing = 0;
        break;
    case 6: { // CD_PLAY
        unsigned current = cd.audio_clock / (CD_MASTER_RATE / 75);
        unsigned begin = cd_audio_address(args, args[3], current);
        unsigned end = cd_audio_address(args + 4, mode, cd_leadout());
        if (cd_track_count && (begin >= end || end > cd_leadout())) { status = 1; break; }
        unsigned play = mode & 0x3F;
        cd_audio_begin(begin, end, play == 4 ? cd.audio_mode : play);
        break;
    }
    case 7: { // CD_SEARCH
        unsigned lba = cd_audio_address(args, args[3], cd_leadout());
        if (cd_track_count && lba >= cd_leadout()) { status = 1; break; }
        cd.audio_clock = cd.audio_start = (uint64_t)lba * (CD_MASTER_RATE / 75);
        cd.audio_end = (uint64_t)cd_leadout() * (CD_MASTER_RATE / 75);
        cd.audio_mode = 3;
        cd.audio_playing = (args[3] & 2) != 0;
        cd.audio_paused = !cd.audio_playing;
        cd.audio_wrapped = 0;
        break;
    }
    case 9:   // CD_STAT
        status = !cpu->a && cd.audio_playing && (!cd_track_count || cd.audio_mode == 1 || cd.audio_mode == 2);
        break;
    case 0x0A: { // CD_SUBQ
        uint8_t data[10];
        cd_subq(data);
        for (unsigned i = 0; i < sizeof data; i++) dp_pce_poke(bx + i, data[i]);
        break;
    }
    case 0x0B: { // CD_DINFO
        uint8_t data[4];
        status = !cd_toc(args, data);
        uint16_t dest = cd_word(machine.wram + 0xEC);
        if (!status)
            for (unsigned i = 0; i < sizeof data; i++) dp_pce_poke(dest + i, data[i]);
        break;
    }
    case 0x0F: // CD_FADE
        cd_fade(cpu->a);
        break;
    case 0x22: // EX_JOYREP
        break;
    case 0x16: // AD_STOP
        cd.adpcm_remaining = 0;
        cd_adpcm_emit(0);
        break;
    case 0x17: // AD_STAT
        status = cd.adpcm_remaining != 0;
        cpu->x = !status ? 1 : cd.adpcm_remaining < cd.adpcm_duration / 2 ? 4 : 0;
        break;
    case 0x18: case 0x19: case 0x1A: // BM_FORMAT, BM_FREE, BM_READ
    case 0x1B: case 0x1C: case 0x1D: // BM_WRITE, BM_DELETE, BM_FILES
        status = cd_backup_call(code, args);
        break;
    case 2: { // CD_BASE
        unsigned base = (unsigned)args[0] << 16 | (unsigned)args[1] << 8 | args[2];
        if (args[3] & 0x80) {
            if (cd_from_bcd(args[0]) != disc_track) { status = 1; break; }
            base = disc_lba;
        } else if (args[3] & 0x40) {
            unsigned msf = (cd_from_bcd(args[0]) * 60 + cd_from_bcd(args[1])) * 75 + cd_from_bcd(args[2]);
            base = msf >= 150 ? msf - 150 : 0;
        }
        unsigned which = args[5] & 3;
        if (which == 0 || which == 1) cd.base[0] = base;
        if (which == 0 || which == 2) cd.base[1] = base;
        break;
    }
    case 3:   // CD_READ
    case 5:   // CD_EXEC
        status = !cd_read(cd_read_sector(cd.base[0], sector), mode,
                          mode >= 2 && mode <= 6 ? args[2] : bx,
                          mode == 0 || mode == 0xFE ? ax : args[0] * CD_SECTOR);
        if (status && cd.base[0] != cd.base[1])
            status = !cd_read(cd_read_sector(cd.base[1], sector), mode,
                              mode >= 2 && mode <= 6 ? args[2] : bx,
                              mode == 0 || mode == 0xFE ? ax : args[0] * CD_SECTOR);
        if (code == 5 && !status) {
            cpu->s = 0xFF;
            cpu->pc = bx;
            cpu->cycles += 6;
            return 1;
        }
        break;
    case 0x10:   // AD_RESET
        cd.adpcm_remaining = cd.adpcm_duration = 0;
        cd.adpcm_pos = cd.adpcm_read = 0;
        cd.adpcm_length = 0;
        cd.adpcm_streaming = 0;
        cd_adpcm_emit(0);
        break;
    case 0x11: { // AD_TRANS
        unsigned bytes = args[0] * CD_SECTOR;
        sector = cd_read_sector(cd.base[0], sector);
        if ((uint64_t)sector * CD_SECTOR + bytes > disc_size) { status = 1; break; }
        if (mode) cd.adpcm_pos = bx;
        disc_copy_channel = DP_COPY_DMA;
        disc_copy = sector * CD_SECTOR;
        disc_copy_size = bytes;
        for (unsigned i = 0; i < bytes; i++) cd.adpcm[cd.adpcm_pos++] = disc[disc_copy + i];
        break;
    }
    case 0x12: // AD_READ
    case 0x13: { // AD_WRITE
        unsigned cursor = cd_word(args + 4);
        int offset = mode >= 2 && mode <= 6 ? cd_offset(args[2], 0) : -1;
        if (mode && mode != 0xFF && offset < 0) { status = 1; break; }
        if (offset >= 0 && ax > sizeof cd.ram - (unsigned)offset) { status = 1; break; }
        for (unsigned i = 0; i < ax; i++) {
            uint16_t addr = bx + i;
            uint16_t ad = cursor + i;
            if (mode == 0xFF) {
                uint16_t *word = &machine.vdc.vram[(bx + i / 2) & 0x7FFF];
                unsigned shift = (i & 1) * 8;
                if (code == 0x12) *word = (*word & ~(0xFF << shift)) | (unsigned)cd.adpcm[ad] << shift;
                else cd.adpcm[ad] = *word >> shift;
            } else if (offset >= 0) {
                if (code == 0x12) cd.ram[offset + i] = cd.adpcm[ad];
                else cd.adpcm[ad] = cd.ram[offset + i];
            } else if (code == 0x12) dp_pce_poke(addr, cd.adpcm[ad]);
            else cd.adpcm[ad] = cd_hle_read(addr);
        }
        break;
    }
    case 0x14: // AD_PLAY
        if (cd.adpcm_remaining) { status = 4; break; }
        if (!(args[6] & 0x7F)) {
            cd.adpcm_start = bx;
            cd.adpcm_length = ax ? ax : 65536;
            cd.adpcm_rate = mode & 15;
        }
        cd.adpcm_repeat = args[6] & 0x80;
        cd.adpcm_streaming = 0;
        if (cd.adpcm_length) cd_adpcm_start();
        break;
    case 0x15: { // AD_CPLAY
        unsigned count = ax | (unsigned)args[2] << 16;
        unsigned first = cd_read_sector(cd.base[0], sector);
        unsigned total = disc_size / CD_SECTOR;
        if (cd.adpcm_remaining) { status = 4; break; }
        if (!count || mode > 15 || first >= total || count > total - first) {
            status = 1;
            break;
        }
        cd.adpcm_disc_source = first * CD_SECTOR;
        cd.adpcm_length = count * CD_SECTOR;
        cd.adpcm_rate = mode;
        cd.adpcm_repeat = 0;
        cd.adpcm_streaming = 1;
        cd_adpcm_start();
        break;
    }
    case 0x1E:   // EX_GETVER
        cpu->x = 3;
        break;
    case 0x4B: // PSG_DRIVE
        if (!cd_coverage_profile) goto unsupported;
        shortcut = 1;
        status = cpu->a;
        break;
    case 0x48: { // PSG_BIOS
        if (cd_coverage_profile && (mode == 12 || mode == 13)) {
            shortcut = 1; // The audio sequencer is idle in the coverage profile.
            break;
        }
        int action = cd_psg_control(mode, ax);
        if (!action) {
            if (!psg_missing[mode])
                fprintf(stderr, "deepeel: PCE CD: unsupported PSG_BIOS function $%02X (AL=$%02X)\n", mode, args[0]);
            psg_missing[mode] = 1;
            return -1;
        }
        shortcut = action == 2;
        status = cpu->a;   // No result is defined for these commands.
        break;
    }
    case 0x4C: // EX_COLORCMD
        cd_color_command();
        break;
    case 0x3C: // EX_BINBCD
        status = cpu->a <= 99 ? (cpu->a / 10) * 16 + cpu->a % 10 : 0xFF;
        break;
    case 0x3D: // EX_BCDBIN
        status = (cpu->a >> 4) <= 9 && (cpu->a & 15) <= 9 ? cd_from_bcd(cpu->a) : 0xFF;
        break;
    case 0x3F: // MA_MUL8U
    case 0x40: { // MA_MUL8S
        uint16_t product = code == 0x3F ? args[0] * args[2] :
                           (int8_t)args[0] * (int8_t)args[2];
        args[4] = product;
        args[5] = product >> 8;
        break;
    }
    case 0x42: // MA_DIV16U
    case 0x43: { // MA_DIV16S
        int dividend = code == 0x43 ? (int16_t)ax : (int)ax;
        int divisor = code == 0x43 ? (int16_t)bx : (int)bx;
        if (!divisor) { status = 1; break; }
        uint16_t q = dividend / divisor, r = dividend % divisor;
        args[4] = q;
        args[5] = q >> 8;
        args[6] = r;
        args[7] = r >> 8;
        break;
    }
    case 0x29: // EX_VSYNC
        if (machine.wram[0xF5] & 2) break;
        if (!cd.waiting_vsync) {
            cpu->p &= ~PCE_P_I;
            machine.wram[0xF3] |= 8;
            cd_vdc_reg(5, cd_word(machine.wram + 0xF3));
            cd.waiting_vsync = 1;
            cd.vsync_frame = machine.wram[0x241];
        }
        if (cd.vsync_frame == machine.wram[0x241]) {
            cpu->cycles += line_left > 0 ? (unsigned)line_left : 1;
            return 1;
        }
        cd.waiting_vsync = 0;
        break;
    case 0x23: // EX_SCRSIZ
        machine.wram[0x242] = (machine.wram[0x242] & 0x8F) | (cpu->a & 7) << 4;
        cd_vdc_reg(9, (machine.vdc.mwr & 0xFF00) | machine.wram[0x242]);
        break;
    case 0x24: // EX_DOTMOD
        machine.wram[0x242] = (machine.wram[0x242] & 0x70) | (cpu->a & 0x8F);
        cd_vdc_reg(9, (machine.vdc.mwr & 0xFF00) | machine.wram[0x242]);
        break;
    case 0x25: // EX_SCRMOD
        vce_write(0, (machine.vce_cr & ~3) | (cpu->a & 1));
        cd_vdc_reg(10, 0x0202);
        cd_vdc_reg(11, 0x0400 | (cpu->x ? cpu->x - 1 : 31));
        cd_vdc_reg(12, 0x0F02);
        cd_vdc_reg(13, cpu->y ? cpu->y * 8u - 1 : 239);
        cd_vdc_reg(14, 3);
        break;
    case 0x26: // EX_IMODE
    case 0x27: // EX_VMODE
    case 0x28: { // EX_HMODE
        unsigned mode_bits = machine.wram[0x242] & 0x30;
        unsigned increment = code == 0x26 ? cpu->a & 3 : code == 0x28 ? 0 :
                             mode_bits ? 2 : 1;
        machine.wram[0xF4] = (machine.wram[0xF4] & ~0x18) | increment << 3;
        cd_hle_hw_write(0, 5);
        cd_hle_hw_write(3, machine.wram[0xF4]);
        machine.wram[0xF7] = 5;
        break;
    }
    case 0x2A: case 0x2B: // Raster interrupt enable/disable.
    case 0x2C: case 0x2D: // Vblank interrupt enable/disable.
    case 0x2E: case 0x2F: // Background enable/disable.
    case 0x30: case 0x31: // Sprites enable/disable.
    case 0x32: case 0x33: { // Display enable/disable.
        static const uint8_t masks[] = {4, 8, 0x80, 0x40, 0xC0};
        unsigned mask = masks[(code - 0x2A) / 2];
        uint8_t *cr = machine.wram + 0xF3;
        *cr = (*cr & ~mask) | ((code & 1) ? 0 : mask);
        if (code <= 0x2D) {
            cd_hle_hw_write(0, 5);
            cd_hle_hw_write(2, *cr);
            machine.wram[0xF7] = 5;
        }
        break;
    }
    case 0x34: // EX_DMAMOD
        cd_vdc_reg(15, cpu->a);
        machine.wram[0x243] = cpu->a;
        break;
    case 0x35: // EX_SPRDMA
        cd_vdc_reg(19, cd_word(machine.wram + 0x214));
        break;
    case 0x36: // EX_SATCLR
    case 0x37: { // EX_SPRPUT
        unsigned dst = cd_word(machine.wram + 0x214);
        if (code == 0x37 && machine.wram[0x216] >= 64) break;
        if (code == 0x37) dst += 4u * machine.wram[0x216]++;
        else machine.wram[0x216] = 0;
        cd_vdc_reg(0, dst);
        cd_hle_hw_write(0, 2);
        machine.wram[0xF7] = 2;
        unsigned count = code == 0x37 ? 4 : 256;
        for (unsigned i = 0; i < count; i++) {
            unsigned word = code == 0x37 ? cd_word(machine.wram + 0x217 + 2 * i) : 0;
            cd_hle_hw_write(2, word);
            cd_hle_hw_write(3, word >> 8);
        }
        break;
    }
    case 0x3B: // EX_SETDMA
        cd_vdc_reg(16, bx);
        cd_vdc_reg(17, cd_word(args + 6));
        cd_vdc_reg(18, cd_word(args + 4));
        break;
    case 0x38: // EX_SETRCR
        cd_vdc_reg(6, cpu->a | (unsigned)cpu->x << 8);
        break;
    case 0x39: // EX_SETRED
    case 0x3A: { // EX_SETWRT
        unsigned reg = code == 0x39;
        cd_vdc_reg(reg, cpu->a | (unsigned)cpu->x << 8);
        cd_hle_hw_write(0, 2);
        machine.wram[0xF7] = 2;
        break;
    }
    case 0x1F: { // EX_SETVEC
        if (cpu->a > 6) { status = 1; break; }
        unsigned addr = cpu->a == 6 ? 0x284 : 0x200 + 2 * cpu->a;
        machine.wram[addr] = cpu->x;
        machine.wram[addr + 1] = cpu->y;
        break;
    }
    case 0x21: // EX_JOYSNS
        cd_sample_pad();
        break;
    default:
    unsupported:
        if (!bios_missing[code])
            fprintf(stderr, "deepeel: PCE CD: unsupported System Card call $%04X (DH=$%02X AL=$%02X)\n", pc, mode, args[0]);
        bios_missing[code] = 1;
        return -1;
    }
    cpu->a = status;
    cpu->p = (cpu->p & ~(PCE_P_N | PCE_P_Z | PCE_P_T)) | (status ? status & PCE_P_N : PCE_P_Z);
    unsigned low = dp_pce_peek(0x2100 | ++cpu->s);
    unsigned high = dp_pce_peek(0x2100 | ++cpu->s);
    cpu->pc = (low | high << 8) + 1;
    cpu->cycles += 6;
    return shortcut ? 2 : 1;
}

unsigned dp_pce_step(int *frame_done) {
    huc6280_t *c = &machine.cpu;
    disc_copy_size = 0;
    disc_copy_channel = DP_COPY_DMA;
    uint8_t op = dp_pce_peek(c->pc);
    st_port = !dp_pce_irq_due() && (op == 0x03 || op == 0x13 || op == 0x23);
    uint32_t before = c->cycles;
    cd_update_irq();
    int bios = 0;
    if (disc && !cd_native_bios && !dp_pce_irq_due()) {
        unsigned pc = c->pc;
        int trace = cd_trace_enabled && c->mpr[7] == 0 && pc >= 0xE000 && pc <= 0xE204 &&
                    !(pc == 0xE07B && cd.waiting_vsync && cd.vsync_frame == machine.wram[0x241]);
        uint32_t inputs = 0, command = 0;
        if (trace) {
            inputs = cd_word(machine.wram + 0xF8) | (uint32_t)cd_word(machine.wram + 0xFA) << 16;
            command = cd_word(machine.wram + 0xFC) | (uint32_t)cd_word(machine.wram + 0xFE) << 16;
        }
        bios = cd_bios();
        if (trace)
            fprintf(stderr, "pce-cd hle frame=%u pc=%04X ax=%04X bx=%04X cx=%04X dx=%04X next=%04X a=%02X result=%s copy=%u+%u\n",
                    machine.frames, pc, inputs & 0xFFFF, inputs >> 16, command & 0xFFFF, command >> 16,
                    c->pc, c->a, bios < 0 ? "blocked" : bios == 2 ? "shortcut" : bios ? "handled" : "native",
                    disc_copy_size ? disc_copy : 0, disc_copy_size);
    }
    if (bios < 0) return 0;
    if (!bios) huc6280_run(c, c->cycles + 1);
    st_port = 0;
    unsigned spent = c->cycles - before;
    if (frame_done) *frame_done = 0;
    line_left -= (int)spent;
    if (irq_defer > 0 && (irq_defer -= (int)spent) <= 0) { irq_defer = 0; update_irq(); }
    vce_edge_advance(spent);
    unsigned master = spent * (c->speed ? 3u : 12u);
    if (disc && (cd.ports[0xB] & 3) && cd.scsi_phase == SCSI_DATA) {
        uint64_t phase = cd.adpcm_dma_phase + (uint64_t)master * (75u * CD_SECTOR);
        while (phase >= CD_MASTER_RATE && cd.scsi_phase == SCSI_DATA && !(cd.ports[2] & 0x80)) {
            phase -= CD_MASTER_RATE;
            cd.adpcm[cd.adpcm_pos++] = cd_scsi_data();
            cd_scsi_ack();
        }
        cd.adpcm_dma_phase = phase % CD_MASTER_RATE;
        if (cd.scsi_phase != SCSI_DATA) cd.ports[0xB] &= ~3;
    }
    if (disc && cd.boot_pending && !disc_copy_size) {
        const uint8_t *ipl = disc + CD_SECTOR;
        disc_copy = ((unsigned)ipl[0] << 16 | (unsigned)ipl[1] << 8 | ipl[2]) * CD_SECTOR;
        disc_copy_size = ipl[3] * CD_SECTOR;
        cd.boot_pending = 0;
    }
    if (disc && cd.audio_playing) {
        cd.audio_clock += master;
        if (cd.audio_clock >= cd.audio_end) {
            if (cd.audio_mode == 1) {
                cd.audio_clock = cd.audio_start + (cd.audio_clock - cd.audio_end);
                cd.audio_wrapped = 1;
            } else {
                cd.audio_playing = 0;
                cd.audio_clock = cd.audio_end;
                if (cd.audio_mode == 2) {
                    cd.ports[3] |= 0x20;
                    cd_update_irq();
                }
            }
        }
    }
    if (disc) {
        cd.sound_clock += master;
        cd_adpcm_advance(master);
    }
    if (line_left <= 0) {
        int fd = line_finish();
        if (frame_done) *frame_done = fd;
    }
    cd_update_irq();
    return spent;
}

void dp_pce_raise(int source) {
    if (source == 1) machine.vdc.status |= VDCS_VD;
    else if (source == 2) machine.timer_irq = 1;
    else if (source == 3 && disc) cd.ports[3] |= cd.ports[2] & 0x7C;
    update_irq();
    cd_update_irq();
}

int dp_pce_cd_irq_enabled(void) { return disc && (cd.ports[2] & 0x7C); }

void dp_pce_input(uint8_t buttons) { machine.input = buttons; }
uint8_t dp_pce_input_get(void) { return machine.input; }
uint32_t dp_pce_frames(void) { return machine.frames; }

// Watch picture: the VDC rows of the last frame in RGB565.
static M0_TL uint16_t watch_pix[DP_PCE_WATCH_LINES * DP_PCE_MAX_WIDTH];
static M0_TL unsigned watch_w;
static M0_TL uint16_t visible_width[DP_PCE_WATCH_LINES];
static void watch_row(void *host, unsigned line, const uint16_t *px, unsigned width) {
    (void)host;
    if (line >= DP_PCE_WATCH_LINES || width > DP_PCE_MAX_WIDTH) return;
    if (!line) memset(visible_width, 0, sizeof visible_width);
    visible_width[line] = vdc_display_line(&machine.vdc) ? width : 0;
    memcpy(watch_pix + (size_t)line * DP_PCE_MAX_WIDTH, px, width * sizeof *px);
    watch_w = width;
}
void dp_pce_audio(uint8_t *stereo, unsigned samples, unsigned rate) {
    psg_render_stereo(&machine.psg, stereo, samples, rate);
}

static int cd_fade_sample(int sample, uint64_t now, uint64_t end, uint32_t duration) {
    if (!duration) return sample;
    uint64_t left = now < end ? end - now : 0;
    return left >= duration ? sample : (int64_t)sample * (int64_t)left / duration;
}

void dp_pce_audio_s16(int16_t *stereo, unsigned samples, unsigned rate) {
    if (!rate) return;
    uint8_t psg[256];
    const PceCdTrack *track = NULL;
    unsigned adpcm_index = (adpcm_output_next + ADPCM_HISTORY - adpcm_output_count) % ADPCM_HISTORY;
    unsigned pending = adpcm_output_count;
    int voice = 0;
    for (unsigned done = 0; done < samples;) {
        unsigned count = samples - done;
        if (count > sizeof psg / 2) count = sizeof psg / 2;
        dp_pce_audio(psg, count, rate);
        for (unsigned i = 0; i < count; i++) {
            uint64_t behind = (uint64_t)(samples - done - i) * CD_MASTER_RATE / rate;
            uint64_t since_start = cd.audio_clock - cd.audio_start;
            uint64_t pos = behind <= since_start ? cd.audio_clock - behind : UINT64_MAX;
            if (pos == UINT64_MAX && cd.audio_wrapped) {
                uint64_t length = cd.audio_end - cd.audio_start;
                if (length) pos = cd.audio_end - 1 - (behind - since_start - 1) % length;
            }
            const uint8_t *pcm = NULL;
            if (cd.audio_playing && cd.audio_mode && pos >= cd.audio_start && pos < cd.audio_end) {
                unsigned lba = pos / (CD_MASTER_RATE / 75);
                if (!track || lba < track->lba || lba >= track->lba + track->sectors) {
                    track = NULL;
                    for (unsigned j = 0; j < cd_track_count; j++)
                        if (lba >= cd_tracks[j].lba && lba - cd_tracks[j].lba < cd_tracks[j].sectors) {
                            track = &cd_tracks[j];
                            break;
                        }
                }
                if (track && track->pcm) {
                    unsigned frame = (pos % (CD_MASTER_RATE / 75)) * (CD_AUDIO_RATE / 75) /
                                     (CD_MASTER_RATE / 75);
                    pcm = track->pcm + (size_t)(lba - track->lba) * CD_AUDIO_BYTES + 4 * frame;
                }
            }
            uint64_t now = cd.sound_clock > behind ? cd.sound_clock - behind : 0;
            while (pending && adpcm_output[adpcm_index].at <= now) {
                voice = adpcm_output[adpcm_index].value;
                adpcm_index = (adpcm_index + 1) % ADPCM_HISTORY;
                pending--;
            }
            int speech = cd_fade_sample(voice, now, cd.adpcm_fade_end, cd.adpcm_fade_duration);
            for (unsigned channel = 0; channel < 2; channel++) {
                int mix = (psg[2 * i + channel] - 128) * 128 + speech / 2;
                if (pcm) {
                    int sample = (int16_t)cd_word(pcm + 2 * channel);
                    mix += cd_fade_sample(sample, now, cd.audio_fade_end, cd.audio_fade_duration) * 3 / 4;
                }
                stereo[2 * (done + i) + channel] = mix < -32768 ? -32768 : mix > 32767 ? 32767 : mix;
            }
        }
        done += count;
    }
}

void dp_pce_watch_enable(int on) {
    machine.row = on ? watch_row : 0;
    machine.row_raw = 0;
    memset(visible_width, 0, sizeof visible_width);
}
void dp_pce_set_frame_hook(void (*fn)(void)) { frame_hook_fn = fn; }
// the visible rows as ARGB (w x h); returns 0 before the first frame
static int render_watch(uint32_t *argb, unsigned cap, int *w, int *h,
                        unsigned y0, unsigned ww, unsigned hh, int visible) {
    if (!ww || !hh || y0 + hh > DP_PCE_WATCH_LINES || ww * hh > cap) return 0;
    for (unsigned y = 0; y < hh; y++)
        for (unsigned x = 0; x < ww; x++) {
            uint16_t v = visible && x >= visible_width[y0 + y] ? 0 :
                         watch_pix[(size_t)(y0 + y) * DP_PCE_MAX_WIDTH + x];
            unsigned r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
            argb[y * ww + x] = 0xFF000000u | ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
        }
    *w = (int)ww; *h = (int)hh;
    return 1;
}

int dp_pce_render(uint32_t *argb, unsigned cap, int *w, int *h) {
    if (!machine.vdc.active_height) return 0;
    unsigned width = watch_w ? watch_w : machine.vdc.row_width;
    return render_watch(argb, cap, w, h, machine.first_active_line, width, 232, 0);
}

int dp_pce_render_visible(uint32_t *argb, unsigned cap, int *w, int *h) {
    unsigned first = machine.first_active_line;
    if (!machine.have_frame || first >= DP_PCE_WATCH_LINES || !visible_width[first]) return 0;
    unsigned end = first + 1;
    while (end < DP_PCE_WATCH_LINES && visible_width[end]) end++;
    return render_watch(argb, cap, w, h, first, visible_width[first], end - first, 1);
}

size_t dp_pce_state_size(void) { return sizeof(PceBridgeState) + (disc ? sizeof cd : 0) + (arcade ? sizeof *arcade : 0); }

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
    if (disc) memcpy(s + 1, &cd, sizeof cd);
    if (arcade) memcpy((uint8_t *)(s + 1) + sizeof cd, arcade, sizeof *arcade);
}

void dp_pce_load(const void *src) {
    const PceBridgeState *s = src;
    if (disc) {
        memcpy(&cd, s + 1, sizeof cd);
        if (arcade) memcpy(arcade, (const uint8_t *)(s + 1) + sizeof cd, sizeof *arcade);
        adpcm_output_next = adpcm_output_count = 0;
        if (cd.adpcm_remaining) cd_adpcm_emit(cd.adpcm_signal * 16);
    }
    disc_copy_size = 0;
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
    if (disc) h = fnv(h, &cd, offsetof(PceCdState, sound_clock));
    if (arcade) h = fnv(h, arcade, offsetof(PceArcade, ram));
    return h;
}

uint64_t dp_pce_vram_hash(void) {
    return fnv(0xcbf29ce484222325ull, machine.vdc.vram, sizeof machine.vdc.vram);
}

uint8_t *dp_pce_wram(void) { return machine.wram; }
uint8_t *dp_pce_vram_bytes(void) { return (uint8_t *)machine.vdc.vram; }   // the whole VRAM, word units, little-endian on the host
uint8_t dp_pce_mpr(unsigned i) { return machine.cpu.mpr[i & 7]; }
unsigned dp_pce_vram_dest(void) {
    if ((machine.vdc.select & 31) != 2) return DP_DEST_NONE;
    return machine.vdc.dvssr && (uint16_t)(machine.vdc.mawr - machine.vdc.dvssr) < 256 ? DP_DEST_OAM : DP_DEST_VRAM;
}
void dp_pce_reset(void) {
    pce_reset();
    if (arcade) memset(arcade, 0, offsetof(PceArcade, ram_hash));
    if (cd_native_bios) {
        cd.scsi_phase = SCSI_FREE;
        memset(cd.ports, 0, sizeof cd.ports);
        cd.backup_enabled = cd.audio_playing = cd.audio_paused = 0;
        cd.adpcm_remaining = 0;
    } else if (disc) cd_boot();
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

uint32_t tr_clk_;   // CPU cycles into the run call at the instruction the trace hook is on
void pce_trace_clk(uint32_t cyc) { tr_clk_ = cyc; }
uint32_t dp_pce_trace_clock(void) { return tr_clk_; }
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
    if (disc) {
        int done = 0;
        while (!done && dp_pce_step(&done)) {}
        return;
    }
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
