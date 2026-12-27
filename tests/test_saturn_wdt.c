// SH-2 watchdog interval timer: keyed word writes, count rate, OVF and interrupt request.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    int fail = 0;
    Saturn *s = calloc(1, sizeof *s);
    static uint8_t nops[8192];
    for (unsigned i = 0; i < sizeof nops; i += 2) { nops[i] = 0; nops[i + 1] = 9; }
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_load(s, 0x06004000u, nops, sizeof nops);
    saturn_wdt_write(s, 0x5a00 | 0xf0);            // WTCNT = 0xF0
    saturn_wdt_write(s, 0xa500 | 0x20);            // TME, interval mode, CKS 0 (/2); bits 4-3 read as 1
    if (DP_SAT_ONCHIP_M(&s->state)[0x81] != 0xf0 || DP_SAT_ONCHIP_M(&s->state)[0x80] != 0x38) { printf("FAIL keyed writes: %02x %02x\n", DP_SAT_ONCHIP_M(&s->state)[0x80], DP_SAT_ONCHIP_M(&s->state)[0x81]); fail = 1; }
    for (int i = 0; i < 20; i++) saturn_step(s);   // 20 cycles -> 10 counts
    saturn_flush(s);   // batched steps defer the device ticks: bring the watchdog up to the bus clock
    if (DP_SAT_ONCHIP_M(&s->state)[0x81] != 0xfa) { printf("FAIL count: %02x\n", DP_SAT_ONCHIP_M(&s->state)[0x81]); fail = 1; }
    for (int i = 0; i < 20; i++) saturn_step(s);   // overflow past 0xff
    saturn_flush(s);
    if (!(DP_SAT_ONCHIP_M(&s->state)[0x80] & 0x80) || !(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << SATURN_IRQ_WDT))) { printf("FAIL overflow: csr=%02x pend=%x\n", DP_SAT_ONCHIP_M(&s->state)[0x80], DP_SAT_IRQ_PENDING_M(&s->state)); fail = 1; }
    saturn_wdt_write(s, 0xa500 | 0x20);            // writing 0 to OVF clears it and withdraws the request
    if ((DP_SAT_ONCHIP_M(&s->state)[0x80] & 0x80) || (DP_SAT_IRQ_PENDING_M(&s->state) & (1u << SATURN_IRQ_WDT))) { printf("FAIL clear\n"); fail = 1; }
    free(s);
    puts(fail ? "saturn wdt: FAIL" : "saturn wdt: ok");
    return fail;
}
