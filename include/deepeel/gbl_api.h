/* Bridge to the m0boy GB machine (targets/meta/runtime/gbl_*), compiled as
 * prefixed instances: one per (variant, worker slot).  A variant fixes the
 * compile-time cartridge shape of the runtime (GBL_MBC, GBL_ERAM_SIZE); the
 * ROM itself is shared through dp_gbl_rom_p.  The engine drives an instance
 * through its DpGblApi and receives observations through the dp_gbl_hook_*
 * calls the generated forwarders make.  This file and the generated
 * instances file are the only contract between deepeel and the m0boy
 * runtime; see cmake/dp_gbl_build.cmake. */
#ifndef DP_GBL_API_H
#define DP_GBL_API_H

#include <stdint.h>

#include "gbl.h" /* m0boy runtime public API (gbl_cpu_t, sizes) */
#include "gbl_boot_hle.h" /* the boot ROM HLE of the runtime (GblBootVariant) */
#include "dp_gbl_counts.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Everything deepeel may touch on one compiled instance. */
typedef struct DpGblApi {
    int variant; /* index in the variant table */
    /* power-on then the console's boot program as native code (gbl.h) */
    void (*reset)(void);
    /* the machine before any boot program, and the post-boot registers of a
     * recorder that runs no boot ROM */
    void (*power_on)(void);
    void (*skip_boot)(void);
    void (*run)(void); /* never returns: hooks longjmp out */
    void (*set_buttons)(uint8_t pressed);
    /* the boot ROM rewritten as native code (m0boy gbl_boot_hle.h): 0 = hand-off
     * reached, 1 = locked, < 0 = variant not run by this instance */
    int (*boot_hle)(int variant, const GblBootInput *in, GblBootInfo *out);
    const char *(*boot_hle_reason)(int variant);   // NULL when this build runs the variant
    uint32_t (*state_bytes)(void);
    void (*state_io)(void (*io)(void *data, uint32_t bytes, void *ctx), void *ctx, int load);
    /* the named fields of what state_io streams (gbl.h) */
    void (*state_describe)(gbl_field_fn fn, void *ctx);
    gbl_cpu_t *gbr;
    uint8_t *io, *ie, *wram, *vram, *oam, *hram, *joyp, *eram;
    const uint8_t *const *rmap; /* gbl_rmap: rmap[a >> 12] + a, NULL = slow */
    uint32_t *frame, *interp_instrs;
    uint8_t *interp_only, *skip_render;
    uint8_t *cgb;        /* colour mode, from the cartridge's $143 at power-on */
    uint8_t *rom;        /* the instance's ROM copy, filled by dp_mach_set_rom */
    uint32_t rom_max;
    /* the instance's real bus write (mapper registers, seeding): bypasses
     * the interposed read/write hooks on purpose */
    void (*wr)(uint16_t a, uint8_t v);
    uint8_t (*rd)(uint16_t a);
    /* movie sync compatibility knobs (gbl.h): 0 = hardware behaviour */
    uint8_t *sync_div_skew, *sync_vba_off_clock;
    /* GBHawk profile (gbl.h): pad latch delay in cycles, extra DIV skew */
    uint32_t *sync_pad_delay;
    uint16_t *sync_div_extra;
    /* GBHawk profile (gbl.h): PPU line-153 phase at the $0100 reset */
    uint16_t *sync_ppu_phase;
    /* applies sync_ppu_phase to the loaded PPU state (call right after the
     * movie machine's power-on state is in, cyc still 0) */
    void (*sync_ppu_apply)(void);
    /* bank shown in the $0000-$3FFF window: 0 except on a large MBC1 in mode 1 */
    const uint16_t *rom0_bank;
    /* ROM size in 16 KiB banks (power of two): the mapper's bank mask */
    uint32_t *rom_banks;
    /* MBC1M multicart wiring flag */
    uint8_t *mbc1m;
    /* VBA echoRAMFix=0 movies: $E000-$FDFF is separate memory; set *sync_echo_old, then call sync_echo_apply */
    uint8_t *sync_echo_old;
    void (*sync_echo_apply)(void);
    /* VBA 1.7.2 cores (gbl.h): LY reads see the state this many cycles earlier */
    int16_t *sync_ly_lag;
    /* VBA 1.7.2 cores (gbl.h): cycles taken off the interrupt dispatch */
    int16_t *sync_irq_trim;
    /* VBA 1.7.2 cores (gbl.h): HALT woken by vblank resumes on the sound grid (phase + 1, 0 = off) */
    int16_t *sync_halt_snd;
    /* Physical RAM offset, or -1 for disabled RAM and cartridge registers. */
    int32_t (*eram_index)(uint16_t address);
    uint8_t *rtc_present, *serial_received;
    void (*apu_set_rate)(uint32_t hz);
    void (*apu_render)(uint8_t *samples, unsigned count);
    /* Gambatte 2.3.2 cycle RTC (gbl.h): divisor in CPU cycles, 0 = frame-based RTC */
    uint32_t *sync_rtc_div;
    /* VBA's instruction costs instead of the hardware's (gbl.h): set the flag,
     * then call sync_cycles_apply */
    uint8_t *sync_vba_cycles;
    void (*sync_cycles_apply)(void);
    /* savestate-anchored BK2 movies (gbl.h): load the gambatte newstate the
     * movie's frame 0 applies to, after reset with ROM and BIOS in place;
     * 0 on success, nonzero on a clean refusal */
    uint32_t (*bizstate_load)(const uint8_t *st, uint32_t n);
} DpGblApi;

/* the ROM bank behind a pc/address of the fixed-or-switchable windows */
static inline uint16_t dp_gbl_bank_of(const DpGblApi *a, uint16_t addr) {
    return addr < 0x4000 ? *a->rom0_bank : a->gbr->rom_bank;
}

extern const DpGblApi *const dp_gbl_inst[DP_GBL_VARIANTS][DP_GBL_MACHINES];
extern const uint8_t dp_gbl_variant_mbc[DP_GBL_VARIANTS];
extern const uint32_t dp_gbl_variant_eram[DP_GBL_VARIANTS];
const char *dp_gbl_variant_name(int v);

/* Hook implementations live in src/mach/m0boy.c; the generated forwarders
 * call them with the (variant, instance) coordinates.  The trace and vblank
 * hooks may longjmp (path cut). */
void dp_gbl_hook_coverage(int v, int i, uint16_t bank, uint16_t addr, int entry);
void dp_gbl_hook_trace(int v, int i, uint16_t pc);
uint8_t dp_gbl_hook_read(int v, int i, uint16_t a, uint8_t val);
void dp_gbl_hook_write(int v, int i, uint16_t a, uint8_t val);
void dp_gbl_hook_dma(int v, int i, uint16_t src, uint16_t dst, uint16_t len, unsigned channel);
uint16_t *dp_gbl_hook_line_begin(int v, int i, uint8_t ly);
void dp_gbl_hook_line_end(int v, int i, uint8_t ly);
void dp_gbl_hook_vblank(int v, int i);
void dp_gbl_hook_safe(int v, int i);

#ifdef __cplusplus
}
#endif

#endif
