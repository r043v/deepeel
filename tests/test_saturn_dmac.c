// SH-2 on-chip DMAC: auto-request block copy between two work-RAM areas, TE flag, interrupt request.
// The transfer is timed: it moves one unit per bus-cycle cost of its source and destination regions
// (six cycles to read the high work RAM, three to write it), so CHCR reads DE=1 TE=0 until the end.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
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
    DP_SAT_CPU_M(&s->state).r[1] = 0xffffff80u; DP_SAT_CPU_M(&s->state).r[2] = 0x06010000u; DP_SAT_CPU_M(&s->state).r[3] = 0x06020000u;
    DP_SAT_CPU_M(&s->state).r[4] = 4;                                     // TCR: 4 longwords
    DP_SAT_CPU_M(&s->state).r[5] = (2u << 10) | (1u << 12) | (1u << 14) | 1u | 4u;
    for (int i = 0; i < 4; i++) saturn_step(s);
    // The last store started the channel: DE is set, TE is not, nothing has moved yet.
    if (!(saturn_peek(s, 0xffffff9fu - 0x10u) & 1) || (saturn_peek(s, 0xffffff9fu - 0x10u) & 2)) {
        puts("FAIL CHCR not busy"); fail = 1;
    }
    saturn_flush(s);   // instruction time the CPU still owed the devices
    if (saturn_peek(s, 0x06020003u) != 0) { puts("FAIL copied before any bus cycle"); fail = 1; }
    // High work RAM read (6) + high work RAM write (3) per 16-bit access, two accesses per longword: 18 cycles.
    if (s->state.dmac[0].cost != 18) { printf("FAIL unit cost %u\n", s->state.dmac[0].cost); fail = 1; }
    saturn_devices_tick(s, 17 - s->state.dmac[0].acc);
    if (saturn_peek(s, 0x06020003u) != 0) { puts("FAIL copied before 18 cycles"); fail = 1; }
    saturn_devices_tick(s, 1);
    {   // first longword only
        uint32_t v = 0; for (unsigned b = 0; b < 4; b++) v = v << 8 | saturn_peek(s, 0x06020000u + b);
        if (v != 0x11111111u) { printf("FAIL first word = %08x\n", v); fail = 1; }
        if (saturn_peek(s, 0x06020007u) != 0) { puts("FAIL second word moved early"); fail = 1; }
    }
    saturn_devices_tick(s, 18 * 3);
    for (unsigned i = 0; i < 4; i++) {
        uint32_t v = 0; for (unsigned b = 0; b < 4; b++) v = v << 8 | saturn_peek(s, 0x06020000u + 4 * i + b);
        if (v != 0x11111111u * (i + 1)) { printf("FAIL word %u = %08x\n", i, v); fail = 1; }
    }
    if (!(saturn_peek(s, 0xffffff9fu - 0x10u) & 2)) { puts("FAIL TE"); fail = 1; }
    if (!(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << SATURN_IRQ_DMAC0))) { puts("FAIL irq"); fail = 1; }

    // Arm channel 1 first, then write DMAOR via MOV.L R6,@(32,R1).
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_load(s, 0x06004000u, img, sizeof img);
    put32(s, 0x06010000u, 0x12345678);
    put32(s, 0xffffffb0u, 0);
    DP_SAT_CPU_M(&s->state).r[1] = 0xffffff90u;
    DP_SAT_CPU_M(&s->state).r[2] = 0x06010000u;
    DP_SAT_CPU_M(&s->state).r[3] = 0x06020000u;
    DP_SAT_CPU_M(&s->state).r[4] = 1;
    DP_SAT_CPU_M(&s->state).r[5] = 0x5801;
    DP_SAT_CPU_M(&s->state).r[6] = 9;
    for (int i = 0; i < 4; i++) saturn_step(s);
    if (saturn_peek(s, 0xffffff9fu) & 2) { puts("FAIL premature TE"); fail = 1; }
    saturn_step(s);   // DMAOR.DME turns the already armed channel on
    saturn_flush(s);
    if (saturn_peek(s, 0x06020003u) != 0) { puts("FAIL copy before the DMA clock"); fail = 1; }
    saturn_devices_tick(s, 18);
    if (!(saturn_peek(s, 0xffffff9fu) & 2) || saturn_peek(s, 0x06020003u) != 0x78) {
        puts("FAIL DMAOR activation"); fail = 1;
    }
    free(s);
    puts(fail ? "saturn dmac: FAIL" : "saturn dmac: ok");
    return fail;
}
