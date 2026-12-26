// SCU DMA, indirect mode: a table of {bytes, destination, source | end<<31} entries in WRAM is walked to the end flag.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"
#include "saturn_vdp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void p32(Saturn *s, uint32_t a, uint32_t v) { for (int i = 0; i < 4; i++) saturn_poke(s, a + i, (uint8_t)(v >> (24 - 8 * i))); }

#ifdef SATURN_HAS_DEVICE_READ
static unsigned descriptors;
static void watch(void *user, SaturnAccess access, uint32_t addr, uint8_t value)
{
    if (access != SATURN_DEVICE_READ) return;
    if (addr != 0x06005000u + descriptors || value != saturn_peek(user, addr)) abort();
    descriptors++;
}
#endif

int main(void)
{
    Saturn *s = calloc(1, sizeof *s);
    saturn_reset(s, 0x06004000u, 0x06008000u);
    const uint8_t code[] = { 0x21, 0x32, 0x00, 0x09 };   // mov.l r3,@r1 ; nop
    saturn_load(s, 0x06004000u, code, sizeof code);
    for (int i = 0; i < 12; i++) { saturn_poke(s, 0x06007000u + i, (uint8_t)(0x10 + i)); saturn_poke(s, 0x06007100u + i, (uint8_t)(0x80 + i)); }
    p32(s, 0x06005000u, 8);  p32(s, 0x06005004u, 0x06006000u); p32(s, 0x06005008u, 0x06007000u);
    p32(s, 0x0600500cu, 4);  p32(s, 0x06005010u, 0x06006100u); p32(s, 0x06005014u, 0x06007100u | 0x80000000u);
    p32(s, 0x25fe0000u + 4, 0x06005000u);                 // write register holds the table in indirect mode
    p32(s, 0x25fe0000u + 0x0c, 0x102);                    // read advances, write +4
    p32(s, 0x25fe0000u + 0x14, 7 | (1u << 24));           // start by write, indirect
    DP_SAT_CPU_M(&s->state).r[1] = 0x25fe0010u; DP_SAT_CPU_M(&s->state).r[3] = 1;
#ifdef SATURN_HAS_DEVICE_READ
    s->user = s;
    s->observe = watch;
#endif
    saturn_step(s);
    int fail = 0;
#ifdef SATURN_HAS_DEVICE_READ
    if (descriptors != 24) fail = 1;
    s->observe = NULL;
#endif
    for (int i = 0; i < 8; i++) if (saturn_peek(s, 0x06006000u + i) != 0x10 + i) fail = 1;
    for (int i = 0; i < 4; i++) if (saturn_peek(s, 0x06006100u + i) != 0x80 + i) fail = 1;
    if (saturn_peek(s, 0x06006104u) != 0) fail = 1;
    if (s->state.dma_unsupported) fail = 1;
    puts(fail ? "scu indirect dma: FAIL" : "scu indirect dma: ok");

    saturn_reset(s, 0x06004000u, 0x06008000u);
    p32(s, 0x06007000u, 0x12345678);
    p32(s, 0x25fe0000u, 0x06007000u);
    p32(s, 0x25fe0004u, 0x06006000u);
    p32(s, 0x25fe0008u, 4);
    p32(s, 0x25fe000cu, 0x102);
    p32(s, 0x25fe0010u, 0x100);
    p32(s, 0x25fe0014u, 6);
    s->state.vdp1[0] = 0x80; s->state.vdp1[1] = 0x00;   // an END command: the walk completes at once
    saturn_vdp1_start(s);                               // real start: credit 263 and first walk at once
    saturn_devices_tick(s, 1);
    if (saturn_peek(s, 0x06006000u) != 0x12 || saturn_peek(s, 0x06006003u) != 0x78) {
        puts("scu dma on sprite end: FAIL");
        fail = 1;
    }

    saturn_raise_ext0(s);
    DP_SAT_IRQ_PENDING_M(&s->state) |= 1u << SATURN_IRQ_WDT;
    p32(s, 0x25fe00a4u, 1u << 13);
    saturn_mmio_write(s, 0x25fe00a4u, 4, (1u << 16) | (1u << 13), 1u << 13);
    if (DP_SAT_IRQ_PENDING_M(&s->state) != ((1u << SATURN_IRQ_WDT) | (1u << SATURN_IRQ_SPRITE)) ||
        saturn_irq_level(s, SATURN_IRQ_EXT0) != 7) {
        puts("scu interrupt status and A-bus priority: FAIL");
        fail = 1;
    }
    // The VDP2 register file is a legal DMA destination: a game uploads a whole register table there from work RAM
    // (NiGHTS does this every frame from 060FFCE0 to 25F80000; rejecting it left TVMD off and the screen black).
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_devices_tick(s, 233 * saturn_line_cycles(s) + 100);   // inside VBlank (bottom border + 1 line)
    uint8_t beam[8];
    memcpy(beam, s->state.vdp2_regs + 4, sizeof beam);
    p32(s, 0x06007000u, 0x81030102);
    p32(s, 0x06007004u, 0x00008000);  // TVSTAT and writable VRSIZE
    p32(s, 0x06007008u, 0xffffffff);  // HCNT and VCNT
    p32(s, 0x0600700cu, 0x00001000);  // continue through RAMCTL
    p32(s, 0x25fe0000u, 0x06007000u);
    p32(s, 0x25fe0004u, 0x25f80000u);
    p32(s, 0x25fe0008u, 16);
    p32(s, 0x25fe000cu, 0x101);
    p32(s, 0x25fe0010u, 0x101);
    p32(s, 0x25fe0014u, 7);
    saturn_mmio_write(s, 0x25fe0010u, 4, 0, 0x101);   // the write of D0EN starts the transfer
    if (saturn_peek(s, 0x05f80000u) != 0x81 || saturn_peek(s, 0x05f80001u) != 0x03 ||
        saturn_peek(s, 0x05f80002u) != 0x01 || saturn_peek(s, 0x05f80003u) != 0x02 ||
        !(beam[1] & 8) || memcmp(beam, s->state.vdp2_regs + 4, 2) ||
        memcmp(beam + 4, s->state.vdp2_regs + 8, 4) ||
        s->state.vdp2_regs[6] != 0x80 || s->state.vdp2_regs[14] != 0x10 || s->state.dma_unsupported) {
        puts("scu dma to the VDP2 register file: FAIL");
        fail = 1;
    } else {
        puts("scu dma to the VDP2 register file: ok");
    }

    // The VDP1 draw buffer read back into work RAM (Burning Rangers adds it over the picture): refused, the buffer kept
    // whatever the intro video had left there, shown as vertical stripes.
    saturn_reset(s, 0x06004000u, 0x06008000u);
    p32(s, 0x25c80000u, 0x8123abcdu);
    p32(s, 0x25fe0000u, 0x25c80000u);
    p32(s, 0x25fe0004u, 0x06006000u);
    p32(s, 0x25fe0008u, 4);
    p32(s, 0x25fe000cu, 0x102);
    p32(s, 0x25fe0010u, 0x101);
    p32(s, 0x25fe0014u, 7);
    saturn_mmio_write(s, 0x25fe0010u, 4, 0, 0x101);
    if (saturn_peek(s, 0x06006000u) != 0x81 || saturn_peek(s, 0x06006003u) != 0xcd || s->state.dma_unsupported) {
        puts("scu dma from the VDP1 frame buffer: FAIL");
        fail = 1;
    } else {
        puts("scu dma from the VDP1 frame buffer: ok");
    }

    free(s);
    return fail;
}
