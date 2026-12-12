// SH-2 on-chip DMAC: auto-request longword block copy between two work-RAM areas, TE flag, interrupt request.
#include "saturn.h"
#include "saturn_devices.h"
#include <stdio.h>
#include <stdlib.h>

static void put32(Saturn *s, uint32_t a, uint32_t v) { for (unsigned i = 0; i < 4; i++) saturn_poke(s, a + i, (uint8_t)(v >> (24 - 8 * i))); }

int main(void)
{
    int fail = 0;
    Saturn *s = calloc(1, sizeof *s);
    // r1 = $FFFFFF80; r2..r5 = SAR, DAR, TCR, CHCR; mov.l r2,@r1 ; mov.l r3,@(4,r1) ; mov.l r4,@(8,r1) ; mov.l r5,@(12,r1)
    static const uint16_t code[] = { 0x2122, 0x1131, 0x1142, 0x1153, 0x1168 };
    uint8_t img[sizeof code];
    for (unsigned i = 0; i < 5; i++) { img[2 * i] = code[i] >> 8; img[2 * i + 1] = code[i] & 0xff; }
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_load(s, 0x06004000u, img, sizeof img);
    for (unsigned i = 0; i < 4; i++) put32(s, 0x06010000u + 4 * i, 0x11111111u * (i + 1));
    put32(s, 0xffffffb0u, 1);                                  // DMAOR.DME
    s->state.cpu.r[1] = 0xffffff80u; s->state.cpu.r[2] = 0x06010000u; s->state.cpu.r[3] = 0x06020000u;
    s->state.cpu.r[4] = 4;                                     // TCR: 4 longwords
    s->state.cpu.r[5] = (2u << 10) | (1u << 12) | (1u << 14) | 1u | 4u;
    for (int i = 0; i < 4; i++) saturn_step(s);
    for (unsigned i = 0; i < 4; i++) {
        uint32_t v = 0; for (unsigned b = 0; b < 4; b++) v = v << 8 | saturn_peek(s, 0x06020000u + 4 * i + b);
        if (v != 0x11111111u * (i + 1)) { printf("FAIL word %u = %08x\n", i, v); fail = 1; }
    }
    if (!(saturn_peek(s, 0xffffff9fu - 0x10u) & 2)) { printf("FAIL TE\n"); fail = 1; }
    if (!(s->state.irq_pending & (1u << SATURN_IRQ_DMAC0))) { printf("FAIL irq\n"); fail = 1; }
    // Arm channel 1 first, then write DMAOR via MOV.L R6,@(32,R1).
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_load(s, 0x06004000u, img, sizeof img);
    put32(s, 0x06010000u, 0x12345678);
    put32(s, 0xffffffb0u, 0);
    s->state.cpu.r[1] = 0xffffff90u;
    s->state.cpu.r[2] = 0x06010000u;
    s->state.cpu.r[3] = 0x06020000u;
    s->state.cpu.r[4] = 1;
    s->state.cpu.r[5] = 0x5801;
    s->state.cpu.r[6] = 9;
    for (int i = 0; i < 4; i++) saturn_step(s);
    if (saturn_peek(s, 0xffffff9fu) & 2) { puts("FAIL premature TE"); fail = 1; }
    saturn_step(s);
    if (!(saturn_peek(s, 0xffffff9fu) & 2) || saturn_peek(s, 0x06020003u) != 0x78) {
        puts("FAIL DMAOR activation"); fail = 1;
    }
    free(s);
    puts(fail ? "saturn dmac: FAIL" : "saturn dmac: ok");
    return fail;
}
