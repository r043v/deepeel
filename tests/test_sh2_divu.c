// SH-2 on-chip hardware divider (DIVU): 32/32 and 64/32 results, remainder, overflow flag on a zero divisor.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include <stdio.h>
#include <stdlib.h>

static int run(uint32_t dividend, uint32_t divisor, uint32_t *q, uint32_t *r, uint32_t *dvcr)
{
    Saturn *s = calloc(1, sizeof *s);
    static const uint16_t code[] = { 0x2122, 0x1131, 0x5411, 0x5514, 0x5612, 0x0009 };   // DVSR=r2; DVDNT=r3; r4=DVDNT; r5=DVDNTH; r6=DVCR
    uint8_t img[sizeof code];
    for (unsigned i = 0; i < 6; i++) { img[2 * i] = code[i] >> 8; img[2 * i + 1] = code[i] & 0xff; }
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_load(s, 0x06004000u, img, sizeof img);
    DP_SAT_CPU_M(&s->state).r[1] = 0xffffff00u; DP_SAT_CPU_M(&s->state).r[2] = divisor; DP_SAT_CPU_M(&s->state).r[3] = dividend;
    for (int i = 0; i < 6; i++) saturn_step(s);
    *q = DP_SAT_CPU_M(&s->state).r[4]; *r = DP_SAT_CPU_M(&s->state).r[5]; *dvcr = DP_SAT_CPU_M(&s->state).r[6];
    free(s);
    return 0;
}

int main(void)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    uint32_t q, r, c; int fail = 0;
    run(100, 7, &q, &r, &c);
    if (q != 14 || r != 2 || (c & 1)) { printf("FAIL 100/7: q=%u r=%u dvcr=%x\n", q, r, c); fail = 1; }
    run((uint32_t)-100, 7, &q, &r, &c);
    if ((int32_t)q != -14 || (int32_t)r != -2) { printf("FAIL -100/7: q=%d r=%d\n", (int32_t)q, (int32_t)r); fail = 1; }
    run(5, 0, &q, &r, &c);
    if (q != 0x7fffffffu || !(c & 1)) { printf("FAIL 5/0: q=%x dvcr=%x\n", q, c); fail = 1; }
    {   // free-running timer: 800 one-cycle nops advance FRC ($FFFFFE12) by 100 (clock/8)
        Saturn *s = calloc(1, sizeof *s);
        uint8_t nops[1600];
        for (unsigned i = 0; i < sizeof nops; i += 2) { nops[i] = 0; nops[i + 1] = 9; }
        saturn_reset(s, 0x06004000u, 0x06008000u);
        saturn_load(s, 0x06004000u, nops, sizeof nops);
        for (int i = 0; i < 800; i++) saturn_step(s);
        saturn_flush(s);   // batched steps defer the device ticks: bring the FRT up to the bus clock
        const unsigned frc = DP_SAT_ONCHIP_M(&s->state)[0x12] << 8 | DP_SAT_ONCHIP_M(&s->state)[0x13];
        if (frc < 99 || frc > 101) { printf("FAIL frt: frc=%u\n", frc); fail = 1; }
        free(s);
    }
    puts(fail ? "sh2 divu: FAIL" : "sh2 divu: ok");
    return fail;
}
