// PC Engine: everything deepeel declares about it: the tooling row (platforms.h), where its
// exploration departs from the common defaults, and its hardware map.
#include "profile.h"

const DpPlatInfo dp_info_pce = {
    .id = "pce",
    .movie_platforms = " PCE PCECD SGX ",
    .cli = { "pce", "explore" },
    .systems = "PCE,SGX",
    .exts = " .pce .pcecd ",
    .infer_exts = " .pce ",
    .bh_core = "pce",
    .bh_wbx = "turbo",
    .bh_extra = "",
    .bh_play = 1,
    .wram_base = 0x2000,
    .has_wram = 1,
    .bundled_reference = 1,
    .timing = 1,
    .explore = X_FRAME_WAIT,
    // a CD game's code is loaded into RAM, and the System Card is outside the disc image
    .disc = { .flags = DP_X_CODE_IN_RAM | DP_X_NO_INFER | DP_X_NO_CLOSURE },
};

// The PC Engine hardware registry — the hardware page ($FF,
// mapped at $0000-$1FFF of whatever window holds it), the interrupt
// vectors, the memory regions.  Register offsets are relative to the
// hardware page; the machine semantics live in m0boy's pce.c.
#include "../platform/pce/pce.h"
#include "../platform/pce/explore.h"

static const DpIoReg pce_io_regs[] = {
    { 0x0000, 0x0000, "VDC_AR", "video", 3, DP_IMPL_IRQ | DP_IMPL_EVENT },
    { 0x0002, 0x0003, "VDC_DATA", "video", 3, DP_IMPL_DMA_SRC | DP_IMPL_MODELLED },
    { 0x0400, 0x0407, "VCE", "video", 3, 0 },
    { 0x0800, 0x0809, "PSG", "sound", 2, 0 },
    { 0x0C00, 0x0C01, "TIMER", "timer", 3, DP_IMPL_IRQ | DP_IMPL_EVENT },
    { 0x1000, 0x1000, "JOYPAD", "input", 3, DP_IMPL_EVENT },
    { 0x1402, 0x1402, "IRQ_MASK", "interrupt", 3, DP_IMPL_IRQ },
    { 0x1403, 0x1403, "IRQ_STATUS", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_EVENT },
    { 0x1800, 0x1800, "CD_SCSI_PHASE", "cd", 3, DP_IMPL_MODELLED | DP_IMPL_EVENT },
    { 0x1801, 0x1801, "CD_SCSI_DATA", "cd", 3, DP_IMPL_MODELLED | DP_IMPL_DMA_SRC },
    { 0x1802, 0x1804, "CD_IRQ_ACK_RESET", "cd", 3, DP_IMPL_MODELLED | DP_IMPL_IRQ },
    { 0x1805, 0x1806, "CD_PCM_LEVEL", "sound", 1, DP_IMPL_MODELLED },
    { 0x1807, 0x1807, "CD_BRAM_SUBQ", "cd", 3, DP_IMPL_MODELLED },
    { 0x1808, 0x1809, "CD_DATA_ADPCM_ADDR", "cd", 3, DP_IMPL_MODELLED | DP_IMPL_DMA_SRC },
    { 0x180A, 0x180A, "ADPCM_DATA", "sound", 3, DP_IMPL_MODELLED },
    { 0x180B, 0x180F, "ADPCM_CONTROL", "sound", 3, DP_IMPL_MODELLED },
    { 0x1810, 0x19FF, "CD_MIRRORS", "cd", 3, DP_IMPL_MODELLED },
    { 0x1A00, 0x1A1F, "ARCADE_PORTS_0_1", "cd", 3, DP_IMPL_MODELLED | DP_IMPL_DMA_SRC },
    { 0x1A20, 0x1A3F, "ARCADE_PORTS_2_3", "cd", 3, DP_IMPL_MODELLED | DP_IMPL_DMA_SRC },
    { 0x1A40, 0x1A7F, "ARCADE_PORT_MIRRORS", "cd", 3, DP_IMPL_MODELLED },
    { 0x1AE0, 0x1AE5, "ARCADE_SHIFT", "cd", 3, DP_IMPL_MODELLED },
    { 0x1AFC, 0x1AFF, "ARCADE_ID", "cd", 1, DP_IMPL_MODELLED },
    { 0x1B00, 0x1BFF, "CD_MIRRORS", "cd", 3, DP_IMPL_MODELLED },
    { 0x1C00, 0x1FFF, "EXPANSION", "sys", 3, 0 },
};

static const DpIrq pce_irqs[] = {
    { 0, 0xFFF6, "IRQ2/BRK" },
    { 1, 0xFFF8, "IRQ1 (VDC)" },
    { 2, 0xFFFA, "TIMER" },
    { 3, 0xFFFC, "NMI" },
};

static const DpRegion pce_regions[] = {
    { 0x0000, 0x1FFF, "MPR0 window", DP_SPACE_ROM },
    { 0x2000, 0x3FFF, "MPR1 window (WRAM $F8)", DP_SPACE_WRAM },
    { 0x4000, 0xDFFF, "MPR2-6 windows", DP_SPACE_ROM },
    { 0xE000, 0xFFFF, "MPR7 window (bank 0 at reset)", DP_SPACE_ROM },
};

static const DpEntry pce_entries[] = {
    { 0xFFFE, DP_SEED_RESET, 1, "reset" },
    { 0xFFF8, DP_SEED_IRQ, 1, "irq1" },
    { 0xFFFA, DP_SEED_IRQ, 1, "timer" },
    { 0xFFF6, DP_SEED_IRQ, 1, "irq2" },
    { 0xFFFC, DP_SEED_IRQ, 1, "nmi" },   // the old engine's --seed-vectors seeded it too
};

static const DpPlatform pce_platform = {
    "PC Engine (HuC6280 + HuC6270 VDC + HuC6260 VCE)",
    pce_io_regs, (int)(sizeof pce_io_regs / sizeof pce_io_regs[0]),
    pce_irqs, (int)(sizeof pce_irqs / sizeof pce_irqs[0]),
    pce_regions, (int)(sizeof pce_regions / sizeof pce_regions[0]),
    pce_entries, (int)(sizeof pce_entries / sizeof pce_entries[0]),
};

const DpPlatform *dp_pce_platform(void) { return &pce_platform; }

void dp_pce_regs(FILE *out) {
    fputs("PC Engine (HuC6280: 65C02 + MMU, 7.16/1.79 MHz) hardware registry\n"
        "MMU: eight 8 KiB windows, MPR0-7 (TAM/TMA); a CPU address maps to the\n"
        "  21-bit physical bus page:offset. MPR7 = $00 at reset (vectors in page 0)\n"
        "Physical pages:\n"
        "  $00-$7F r   HuCard ROM (384 KiB split: $00-$3F, $40-$7F)\n"
        "  $F8     rw  8 KiB work RAM ($F9-$FB mirrors); the zero page and stack\n"
        "              live at its start ($2000/$2100 with MPR1 = $F8)\n"
        "  $FF     rw  hardware page:\n"
        "Hardware page offsets:\n"
        "  $0000 rw VDC address/status: bit 5 VD vblank, bits 0-4 the other\n"
        "           sources; the read acknowledges them (IRQ1)\n"
        "  $0002-$0003 rw VDC data (VWR/VRR through register 2/1): the ROM->VRAM\n"
        "           copy channel; ST0/ST1/ST2 #imm write the ports directly\n"
        "  $0400-$0407 rw VCE: control, palette address, 9-bit colour data\n"
        "  $0800-$0809 w  PSG: six wave channels, LFO, noise\n"
        "  $0C00-$0C01 rw timer: reload (7 bits), enable; a tick every 1024 cycles\n"
        "  $1000    rw pad: SEL/CLR write, nibble read (two reads per pad)\n"
        "  $1402    rw IRQ mask (bit 0 IRQ2, 1 IRQ1, 2 timer); the read acks the timer\n"
        "  $1403    rw IRQ status; the write acknowledges the timer\n"
        "Block moves TII/TDD/TIN/TIA/TAI: the CPU's own copy channel (TIA/TIN\n"
        "  to $0002 = ROM->VRAM)\n"
        "Vectors: $FFF6 IRQ2/BRK, $FFF8 IRQ1 (VDC), $FFFA timer, $FFFC NMI, $FFFE reset\n", out);
}

// defaults of the CLI option block still shared with the kernel's front end
DpPceOptions dp_pce_options(void) {
    DpPceOptions o;
    memset(&o, 0, sizeof o);
    o.max_total = 60000000;
    o.max_steps = 400000;
    o.queue_cap = 8192;
    o.queue_max = 0;
    o.loop_cap = 2048;
    o.fork_cap = 4;
    o.pad_fork_cap = 2;
    o.irq_fork_cap = 2;
    o.seed_irq = 1;
    o.static_closure = 1;
    o.infer = 1;
    o.play_frames = 0; o.demo_frames = 0;
    o.play_sessions = 8;
    o.play_seed = 1;
    o.novelty_steps = 0;
    o.novelty_frames = 240;
    o.novelty_archive = 4096;
    return o;
}
