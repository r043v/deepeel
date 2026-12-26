/* Support of the blocks compiled during the exploration (gba_native.cpp): the m0boy GBA
   runtime with the address, width and instruction known. The host machine includes this
   file too: the part of it the blocks read is laid out here, first inside the machine. */
#ifndef DP_GBA_NATIVE_CODE_H
#define DP_GBA_NATIVE_CODE_H
#include <stddef.h>
#if defined(__GNUC__)
#define M0_ARMV4T_FOLD static inline __attribute__((always_inline))
#endif
#ifndef GBA_TRACE
#define GBA_TRACE   /* the layout of the bus: the machine is built with its transfers observed */
#endif
#include "gba_aot_code.h"   /* gba_core.h, gba_exit, gba_alu, gba_nz, gba_thumb_word, gba_arm, gba_thumb */
#undef BEGIN
#undef CHECK
#undef LATCH
#undef EXACT
#undef GO

#define DP_GBA_PAGE 1024u              /* the page of the content-addressed store */
#define DP_GBA_MEM_OFF offsetof(GbaBus, ewram)
#define DP_GBA_MEM_PAGES ((offsetof(GbaBus, pixels) - DP_GBA_MEM_OFF) / DP_GBA_PAGE)
#define DP_GBA_RAM_SIZE 0x48000u       /* EWRAM, then IWRAM */
#define DP_GBA_BLOCKS (DP_GBA_RAM_SIZE / 256u)
#define DP_GBA_FROM_PAGES ((DP_GBA_BLOCKS * 4u + DP_GBA_PAGE - 1u) / DP_GBA_PAGE)
#define DP_GBA_NPAGES (DP_GBA_MEM_PAGES + DP_GBA_FROM_PAGES)
#define DP_GBA_WORDS ((DP_GBA_NPAGES + 63) / 64)

/* What the blocks read of the machine owning the bus: its first member (the trace context). */
typedef struct GbaNativeView {
    const void *obs;          /* the kernel's observers: every byte of every transfer is reported */
    unsigned pad_armed;       /* an event probe listens for a read of the keypad */
    unsigned filter_age;      /* reads met since the copy filter was rebuilt */
    uint64_t copy_filter;     /* the values met by moved(): a write outside it cannot close a copy */
    /* By block of RAM: cartridge offset minus RAM offset, plus one; 0: unknown. Whole pages: the
       last ones are saved with the pages of the machine, which are written back whole. */
    uint32_t from[DP_GBA_FROM_PAGES * DP_GBA_PAGE / 4];
    uint64_t dirty_id[DP_GBA_WORDS], dirty_hash[DP_GBA_WORDS];
} GbaNativeView;

/* The bit a value takes in the copy filter. */
static inline unsigned dp_copy_bit(uint32_t value) { return value * 0x9E3779B1u >> 26 & 63u; }

/* A read inside the two RAMs: its cycles, 0 when the address is elsewhere. The bus must
   not reach an event meanwhile: the cycles are the caller's. */
GBA_INLINE unsigned dp_ram_load(GbaBus *g, uint32_t a, unsigned size, uint32_t *value) {
    GbaNativeView *v = g->trace_context;
    uint8_t *p;
    unsigned cycles, block;
    a &= ~(size - 1u);
    if ((a >> 24) == 3) { p = g->iwram + (a & 0x7fff); cycles = 1; block = 0x400u + (a >> 8 & 127u); }
    else if ((a >> 24) == 2) { p = g->ewram + (a & 0x3ffff); cycles = size == 4 ? 6 : 3; block = a >> 8 & 1023u; }
    else return 0;
    g->sequential = 0;
    *value = gba_load(p, size);
    /* the bytes of the image met in RAM, and the observers, hear of the transfer */
    if (g->trace && (v->obs || v->from[block])) g->trace(v, a, size, 0, *value);
    return cycles;
}

GBA_INLINE unsigned dp_ram_store(GbaBus *g, uint32_t a, unsigned size, uint32_t value) {
    GbaNativeView *v = g->trace_context;
    uint8_t *p;
    unsigned cycles, page;
    a &= ~(size - 1u);
    if ((a >> 24) == 3) { p = g->iwram + (a & 0x7fff); cycles = 1; page = 0x100u + (a >> 10 & 31u); }
    else if ((a >> 24) == 2) { p = g->ewram + (a & 0x3ffff); cycles = size == 4 ? 6 : 3; page = a >> 10 & 255u; }
    else return 0;
    uint64_t bit = 1ull << (page & 63);
    v->dirty_id[page >> 6] |= bit;
    v->dirty_hash[page >> 6] |= bit;
    g->sequential = 0;
    gba_store(p, size, value);
    if (g->trace && (v->obs || v->copy_filter >> dp_copy_bit(value) & 1)) g->trace(v, a, size, 1, value);
    return cycles;
}
#endif
