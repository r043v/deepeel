/* Bridge to m0boy's NES runtime (targets/nes/runtime): one global machine
 * per process, like MdFull.  Observation goes through m0boy's NES_TRACE
 * hooks; a cut is the hooks' stop flag, honoured at the next instruction
 * boundary with only the cycles actually consumed.  A state image is a
 * nes_state_io blob (~10 KiB); mid-frame images are legal — machine.line
 * carries the next un-run line, nes_frame_rest resumes them. */
#ifndef DP_NESMACH_H
#define DP_NESMACH_H
#include <stddef.h>
#include <stdint.h>

typedef struct DpNesMach DpNesMach;

typedef struct {
    void *user;
    /* before the instruction at pc executes (opcode fetched) */
    void (*on_step)(void *user, unsigned pc, unsigned op);
    /* data accesses only (the opcode fetch and the stack stay out) */
    void (*on_read)(void *user, unsigned addr, unsigned value);
    void (*on_write)(void *user, unsigned addr, unsigned value);
    /* an NMI ($FFFA) or IRQ/BRK ($FFFE) sequence starts */
    void (*on_interrupt)(void *user, unsigned vector);
    /* after a completed frame (262 lines) */
    void (*on_frame)(void *user);
} DpNesHooks;

/* iNES image (header + PRG + CHR); mappers 0 (NROM), 2 (UxROM) — the
 * runtime's boards — and 3 (CNROM), 7 (AxROM) — the bridge's.  Returns NULL with a human message in `err`. */
DpNesMach *dp_nesmach_open(const uint8_t *data, size_t size, int mapper,
                           char *err, size_t errsz);
void dp_nesmach_close(DpNesMach *m);
void dp_nesmach_reset(DpNesMach *m);
void dp_nesmach_set_hooks(DpNesMach *m, const DpNesHooks *h);
/* ends the current run slice at the next instruction boundary (dp_mach_cut's contract) */
void dp_nesmach_cut(DpNesMach *m);
/* the live PPU status byte without a read's side effects (fidelity-harness diagnostics) */
unsigned dp_nesmach_ppu_status(const DpNesMach *m);
void dp_nesmach_set_ppu_status(unsigned st);
/* nametable arrangement: 0 horizontal, 1 vertical, 2 and 3 one screen */
unsigned dp_nesmach_mirroring(const DpNesMach *m);

/* Runs instructions until max_steps, a hook stop or a completed frame
 * boundary the caller's on_frame handles; returns the steps executed. */
uint64_t dp_nesmach_run(DpNesMach *m, uint64_t max_steps);
/* One full frame: finishes the current one, then runs a new one. */
void dp_nesmach_frame(DpNesMach *m);
/* the linear PRG image (cell index = bank * $4000 + offset) */
const uint8_t *dp_nesmach_prg_rom(const DpNesMach *m);
void dp_nesmach_poke(uint32_t addr, uint8_t v);   /* internal RAM, no CPU access */
unsigned dp_nesmach_input(const DpNesMach *m);   /* live pad 0 mask */
void dp_nesmach_arm_read(DpNesMach *d, uint16_t addr, uint8_t value);   // C14: the next CPU read of addr returns value, once
void dp_nesmach_set_input(DpNesMach *m, uint8_t pad0, uint8_t pad1);

size_t dp_nesmach_state_size(void);
void dp_nesmach_save(const DpNesMach *m, void *buf);
void dp_nesmach_load(DpNesMach *m, const void *buf);
/* exact-state hash for the fork dedup: the volatile clock fields
 * (cpu.cycles, frames) are excluded */
uint64_t dp_nesmach_state_hash(const void *buf);
uint64_t dp_nesmach_ctx_hash(const void *buf);   // C11: CPU registers + mapper, no clocks, no RAM

/* the canonical cartridge cell behind a CPU address with the live bank
 * mapping: bank * $4000 + (addr & $3FFF), -1 outside the PRG */
int64_t dp_nesmach_rom_index(const DpNesMach *m, unsigned addr);
/* a CPU bus read through the machine (RAM, PPU, APU, pads, PRG windows) */
uint8_t dp_nesmach_read(const DpNesMach *m, unsigned addr);
unsigned dp_nesmach_pc(const DpNesMach *m);
void dp_nesmach_set_pc(DpNesMach *m, unsigned pc);
unsigned dp_nesmach_p(const DpNesMach *m);       /* live flags byte */
unsigned dp_nesmach_nmi_pending(const DpNesMach *m);
unsigned dp_nesmach_banked(const DpNesMach *m);
unsigned dp_nesmach_bank(const DpNesMach *m);
unsigned dp_nesmach_bank_count(const DpNesMach *m);
size_t dp_nesmach_prg_size(const DpNesMach *m);
unsigned dp_nesmach_frames(const DpNesMach *m);
const uint8_t *dp_nesmach_oam(const DpNesMach *m);
/* the saved state's P flag byte (a fork force patches it in place) */
uint8_t *dp_nesmach_state_p(void *buf);
/* the saved state's 2 KiB CPU RAM, and the live stack pointer */
uint8_t *dp_nesmach_state_ram(void *buf);
unsigned dp_nesmach_sp(const DpNesMach *m);
unsigned dp_nesmach_state_pc(const void *buf);
/* coarse context hash (registers, pc, mapper registers; RAM and clocks excluded) */
/* C1 liveness classes of register reads ($2000 PPU, $4016/$4017 pads, other) */
enum { DP_NES_LIVE_PPU = 1, DP_NES_LIVE_PAD = 2, DP_NES_LIVE_OTHER = 4 };

uint64_t dp_nesmach_state_ctx_hash(const void *buf);
uint64_t dp_nesmach_state_ctx_hash_live(const void *buf, unsigned ram_pages, unsigned wram_pages,
                                        unsigned io_mask);
uint64_t dp_nesmach_state_ctx_hash_ram(const void *buf, unsigned pages);
/* the saved state's pending-NMI edge (an interrupt fork clears it) */
uint8_t *dp_nesmach_state_nmi_edge(void *buf);
/* the mapper IRQ line (MMC3 scanline counter), live and in the saved state */
unsigned dp_nesmach_irq_pending(const DpNesMach *m);
uint8_t *dp_nesmach_state_irq_line(void *buf);

/* mapper the bridge runs (0, 2, 3, 7) and what a $8000+ write changes:
 * 0 nothing, 1 the PRG window (16 KiB slots), 2 the CHR bank (CNROM) */
/* explicit entry: PC + switchable bank (UxROM/NROM only), 1 on success */
int dp_nesmach_enter(DpNesMach *m, unsigned bank, unsigned addr);
/* the switchable $8000 window shows 16 KiB PRG block `bank` (music seeds);
 * MMC3/MMC5 through two 8 KiB slots; 1 on success, 0 when the board cannot */
int dp_nesmach_set_bank(DpNesMach *m, unsigned bank);
/* the live A register / stack pointer (music-rip seed_regs: the init call
 * carries the song number in A and starts on the rip's stack) */
void dp_nesmach_set_a(unsigned a);
void dp_nesmach_set_sp(unsigned sp);
/* the live 6502 registers (C3: the static closure's concrete bootstrapping state) */
void dp_nesmach_regs(unsigned *a, unsigned *x, unsigned *y, unsigned *s);
/* the CPU address a music seed (physical PRG cell) runs at under the current
 * view (both 8 KiB halves), 0 when no window shows it, -1 outside the PRG */
int64_t dp_nesmach_seed_pc(DpNesMach *m, uint32_t rom);
/* MMC3: an 8 KiB bank under the R6/R7 slot holding addr (PRG mode 0); 1 on success */
/* boards whose 16 KiB $8000 slot dp_nesmach_enter can set (UxROM, MMC1, Camerica, UN1ROM) */
int dp_nesmach_cross16(const DpNesMach *m);
void dp_nesmach_window(const DpNesMach *m, unsigned *lo, unsigned *hi);   /* switchable PRG window [lo, hi) */
int dp_nesmach_mmc3_mode1(const DpNesMach *m);   /* MMC3 in PRG mode 1 ($C000 window switchable) */
int dp_nesmach_enter_mmc1_c000(DpNesMach *m, unsigned bank, unsigned addr);
int dp_nesmach_enter_mmc1_32k(DpNesMach *m, unsigned block32, unsigned addr);
int dp_nesmach_set_prg_mode(DpNesMach *m, int mode1);
int dp_nesmach_map_8k(DpNesMach *m, unsigned addr, unsigned bank8);
unsigned dp_nesmach_mapper(const DpNesMach *m);
int dp_nesmach_mapper_write(const DpNesMach *m, unsigned addr, unsigned value,
                            unsigned *old_slot, unsigned *new_slot);

/* CHR ROM as an indexed space (bank * 8 KiB + pattern address; size 0 and
 * index -1 on CHR-RAM boards).  chr_tiles fills out[] with
 * (cell << 1 | is_sprite) for the tiles the PPU state refers to now. */
size_t dp_nesmach_chr_size(const DpNesMach *m);
int64_t dp_nesmach_chr_index(const DpNesMach *m, unsigned addr);
size_t dp_nesmach_chr_tiles(const DpNesMach *m, uint64_t *out, size_t cap);

/* the 2 KiB CPU RAM, and a coarse screen fingerprint (nametable tiles >> 3 sampled every 4th,
 * coarse scroll, nametable select): equal keys = the same screen cell (Go-Explore) */
/* the 160x128 panel picture of the last frame (RGB565 words as the renderer writes them);
 * enabling it makes the PPU render rows, which costs time: off by default */
void dp_nesmach_watch_enable(DpNesMach *m, int on);
void dp_nesmach_render(const DpNesMach *m, uint32_t *argb);   /* 256x240, the native picture (valid while watch is on) */
const uint8_t *dp_nesmach_ram(const DpNesMach *m);
uint64_t dp_nesmach_screen_key(const DpNesMach *m);
unsigned dp_nesmach_ppu_v(const DpNesMach *m);  /* the PPU address ($2006/$2007) */

/* memory area i (wram, oam, sram, chr_ram) for the generic DSY writer; NULL past the last */
const char *dp_nesmach_domain(const DpNesMach *m, unsigned i, const uint8_t **data, uint32_t *len);
#endif
