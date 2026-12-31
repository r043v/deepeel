/* Bridge to m0boy's MdFull (Mega Drive reference machine).
 * MdFull reads the ROM from the globals md_rom/md_rom_size, so one ROM is
 * live per process (milestone 1 is single-threaded). Hooks come from the
 * MD_TRACE build of m0boy's 68000 core. */
#ifndef DP_MDMACH_H
#define DP_MDMACH_H
#include <stddef.h>
#include <stdint.h>

#define DP_MD_ROM_MAX 0x2000000u   /* banked past 4 MiB (SSF2) */
#define DP_MD_FAULT_BUDGET 0x7E /* MdFull.fault value used to cut by budget */
#define DP_MD_FAULT_HALT 0x7D   /* path stopped on request (dp_mdmach_halt) */

typedef struct DpMdMach DpMdMach;

typedef struct {
    void *user;
    /* before the instruction at pc executes */
    void (*on_step)(void *user, uint32_t pc, uint16_t op);
    /* after it: len = bytes consumed (opcode + extension words), next = new pc */
    void (*on_end)(void *user, uint32_t pc, uint32_t next, unsigned len);
    /* data accesses only (instruction fetches are filtered out) */
    void (*on_read)(void *user, uint32_t addr, unsigned size);
    void (*on_write)(void *user, uint32_t addr, unsigned size, uint32_t value);
    /* Called after a completed frame, never after a cut or machine fault. */
    void (*on_frame)(void *user);
    /* Successful 68k-bus word read by VDP DMA, not a CPU read. */
    void (*on_dma_read)(void *user, uint32_t addr, unsigned size);
    /* Z80 sound CPU. Before an instruction: pc, length, ROM address of pc
     * when it executes from the banked window (UINT32_MAX otherwise). */
    void (*on_z80_step)(void *user, uint16_t pc, unsigned len, uint32_t rom_pc, const uint8_t *bytes);
    void (*on_z80_end)(void *user);
    /* Z80 read of a ROM byte through the $8000 bank window (fetches included). */
    void (*on_z80_rom)(void *user, uint32_t rom_addr);
    /* Store on the sound bus (Z80 RAM, YM2612, bank register, PSG), from the
     * 68000 or from the Z80. ymreg: YM register selected by a data-port
     * store, -1 otherwise, -2 PSG. */
    void (*on_sound_store)(void *user, uint16_t addr, uint8_t value, int ymreg);
} DpMdHooks;

DpMdMach *dp_mdmach_open(const uint8_t *rom, size_t size); /* copies the ROM */
void dp_mdmach_close(DpMdMach *m);
void dp_mdmach_reset(DpMdMach *m);
void dp_mdmach_reset_tas(DpMdMach *m, const char *emulator);
void dp_mdmach_set_hooks(DpMdMach *m, const DpMdHooks *h);

/* Runs up to max_steps instructions. Returns the steps executed.
 * *cut = 1 if the budget stopped the run, 0 otherwise (*fault tells why). */
int dp_mdmach_advance_frame(DpMdMach *m);
uint64_t dp_mdmach_run(DpMdMach *m, uint64_t max_steps, int *cut, int *fault);

/* Whole-machine snapshots (fork support). A snapshot is a plain byte copy of
 * the machine; the host-only pointers of MdFull are always NULL here. */
size_t dp_mdmach_state_size(void);
void dp_mdmach_save(const DpMdMach *m, void *buf);
void dp_mdmach_load(DpMdMach *m, const void *buf);
void dp_mdmach_state_set_pc(void *buf, uint32_t pc);
void dp_mdmach_state_set_dn_word(void *buf, unsigned n, uint16_t w);
/* Force a 68000 condition by changing the fewest CCR bits possible. */
void dp_mdmach_state_force_cc(void *buf, unsigned condition, int taken);
void dp_mdmach_state_force_dbcc(void *buf, unsigned condition, unsigned reg, int taken,
                                uint32_t old_dn, uint16_t old_sr);
uint32_t dp_mdmach_state_pc(const void *buf);
void dp_mdmach_state_set_irq(void *buf, int vint, int hint);
void dp_mdmach_state_set_pad(void *buf, uint8_t pad);
void dp_mdmach_state_set_an(void *buf, unsigned n, uint32_t v);
/* VDP command latch: 1 if the next ctrl-port word is the second one. */
void dp_mdmach_dump_video(const DpMdMach *m, const char *path);
int dp_mdmach_vdp_pending(const DpMdMach *m);
uint16_t dp_mdmach_vdp_first(const DpMdMach *m);
uint8_t dp_mdmach_vdp_code(const DpMdMach *m);
int dp_mdmach_ym_dac(const DpMdMach *m, unsigned part);   // 1: the YM2612 data port writes the DAC
int dp_mdmach_rom_visible(const DpMdMach *m, uint32_t addr);
/* The ROM offset a CPU address reads now (the mapper's banks past 4 MiB), -1: not ROM. */
int64_t dp_mdmach_rom_offset(const DpMdMach *m, uint32_t addr);
/* Stops the current run after the instruction in progress (fault HALT). */
void dp_mdmach_halt(DpMdMach *m);
/* Live-state accessors used by the fork logic. */
uint16_t dp_mdmach_vdp_reg(const DpMdMach *m, unsigned r);
uint16_t dp_mdmach_sr(const DpMdMach *m);
uint32_t dp_mdmach_dn(const DpMdMach *m, unsigned n);
uint32_t dp_mdmach_an(const DpMdMach *m, unsigned n);
void dp_mdmach_state_set_pad_ext(void *buf, uint8_t ext);
void dp_mdmach_set_pad_ext(DpMdMach *d, uint8_t ext);
void dp_mdmach_set_pad(DpMdMach *m, uint8_t pad);
void dp_mdmach_set_pad2(DpMdMach *m, int on, uint8_t pad);
uint32_t dp_mdmach_pc(const DpMdMach *m);
uint32_t dp_mdmach_sp(const DpMdMach *m);   /* the live A7 */
uint32_t dp_mdmach_fault_pc(const DpMdMach *m);
uint32_t dp_mdmach_peek32(const DpMdMach *m, uint32_t addr);
/* domain i: 0 wram, 1 vram, 2 vsram, 3 cram, 4 zram (the Z80 RAM); NULL past the last */
const uint8_t *dp_mdmach_domain(const DpMdMach *m, unsigned i, const char **name, uint32_t *len);
const uint8_t *dp_mdmach_ram(const DpMdMach *m);   /* the 64 KiB work RAM */
/* coarse screen fingerprint (plane A/B name tables: tile >> 3 sampled every 4th, scroll >> 5) */
/* render the current VDP state: 320x224 ARGB into pixels (stride 320) */
void dp_mdmach_render(const DpMdMach *m, uint32_t *pixels);
/* hash of the machine without its clocks, audio and counters: equal = same future (C3) */
uint64_t dp_mdmach_state_hash(const DpMdMach *m);
uint64_t dp_mdmach_ctx_hash(const DpMdMach *m);   // C11: registers only
/* C1 liveness: hardware blocks a section actually reads or writes */
enum { DP_MDL_VIDEO = 1, DP_MDL_SOUND = 2, DP_MDL_INPUT = 4, DP_MDL_BANK = 8,
       DP_MDL_MEMORY = 16, DP_MDL_SYS = 32 };
/* C2: machine state projected onto the blocks a section touches (DP_MDL_*):
 * registers and SR always; VDP, sound, bank/SRAM and interrupt state only
 * when the section is live there.  Work RAM, VRAM and the pad are
 * excluded: RAM and VRAM change on almost every push (64 KiB each — every
 * context would be unique), and the pad is how the D10 pad probes differ,
 * so hashing it re-opens every generation of a pad-polling loop (both
 * measured on the md_ctx_cap fixture: 15 paths / 1935 steps instead of
 * 2 paths / 258 for the same 8 executed ROM bytes).  A fork decided by a
 * RAM, VRAM or pad byte is a known limitation, counted by the eviction
 * report line; per-section learned RAM pages would close the RAM part
 * (GB semantics) and stay open work. */
uint64_t dp_mdmach_state_ctx_hash_live(const DpMdMach *m, uint8_t live);
uint64_t dp_mdmach_screen_key(const DpMdMach *m);
void dp_mdmach_poke(DpMdMach *m, uint32_t addr, uint8_t v); /* work RAM ($FF0000..), no CPU access */
unsigned dp_mdmach_audio_read(DpMdMach *m, int16_t *stereo, unsigned max_frames); /* 44.1 kHz stereo frames produced since the last call */
uint8_t dp_mdmach_ram8(const DpMdMach *m, uint32_t addr); /* work RAM byte */
#endif
