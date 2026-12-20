// SCU DSP: arithmetic through the D1 bus, the delayed branch, the data RAM ports and a DMA
// burst to work RAM.  The expected values follow Saturnus' scu_dsp_gen.cpp and scu.inc.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"
#include "saturn_scudsp.h"
#include <stdio.h>
#include <stdlib.h>

static int fail;

#ifdef SATURN_HAS_DEVICE_READ
static unsigned reads;
static void watch(void *user, SaturnAccess access, uint32_t addr, uint8_t value)
{
    if (access != SATURN_DEVICE_READ || addr != 0x06007000u + reads || value != saturn_peek(user, addr)) abort();
    reads++;
}
#endif

#define SCU 0x05fe0000u

static void load_program(Saturn *s, const uint32_t *prog, unsigned n)
{
    for (unsigned i = 0; i < n; i++) saturn_scudsp_write(s, SCU + 0x84, 4, prog[i]);
    // PC load back to 0 and execute.  The prefetched instruction is still the reset NOP, so the
    // first slot runs a NOP before the program, as in Saturnus (NextInstr is not refreshed).
    saturn_scudsp_write(s, SCU + 0x80, 4, (1u << 16) | (1u << 15));
}

static uint32_t status(Saturn *s)
{
    uint32_t v = 0;
    if (!saturn_scudsp_read(s, SCU + 0x80, 4, &v)) v = 0xDEADBEEF;
    return v;
}

static uint32_t data_word(Saturn *s, unsigned addr)
{
    uint32_t v = 0;
    saturn_scudsp_write(s, SCU + 0x88, 4, addr);
    if (!saturn_scudsp_read(s, SCU + 0x8C, 4, &v)) v = 0xDEADBEEF;
    return v;
}

static void check(uint32_t got, uint32_t want, const char *what)
{
    if (got != want) {
        printf("FAIL: %s: %08x, expected %08x\n", what, got, want);
        fail = 1;
    }
}

int main(void)
{
    Saturn *s = calloc(1, sizeof *s);
    if (!s) return 1;
    saturn_reset(s, 0x06004000u, 0x06008000u);

    // 1. MVI P=7, then ADD through the D1 bus writes AC (0 + 7) to data RAM bank 0 word 0.
    {
        static const uint32_t prog[] = { 0x94000007u, 0x10043009u, 0xF0000000u };
        load_program(s, prog, 3);
        saturn_scudsp_tick(s, 8);   // four instruction slots, three instructions and the stop
        check(status(s) & 0x10000u, 0, "END stops the DSP");
        check((status(s) >> 0) & 0xFFu, 4, "PC after END (one stale prefetch slot)");
        check(data_word(s, 0), 7, "ADD result through D1");
        check(data_word(s, 1), 0, "ring counter advanced");
    }

    // 2. ENDI raises the DSP interrupt and the END flag; the status read clears both.
    saturn_reset(s, 0x06004000u, 0x06008000u);
    {
        static const uint32_t prog[] = { 0x8000002Au, 0xF8000000u };
        load_program(s, prog, 2);
        saturn_scudsp_tick(s, 8);
        check((DP_SAT_IRQ_PENDING_M(&s->state) >> 5) & 1u, 1, "ENDI raises SCU source 5");
        const uint32_t st = status(s);
        check((st >> 18) & 1u, 1, "END flag");
        check((DP_SAT_IRQ_PENDING_M(&s->state) >> 5) & 1u, 0, "status read clears the DSP interrupt");
        check((status(s) >> 18) & 1u, 0, "status read clears END");
        check(data_word(s, 0), 0x2A, "MVI immediate to data RAM");
    }

    // 3. MVI dest 0xC loads the loop top and branches, with the instruction after it as the
    //    delay slot (Saturnus: InstrPre prefetches it before PC is reloaded).
    saturn_reset(s, 0x06004000u, 0x06008000u);
    {
        static const uint32_t prog[] = { 0xB0000002u, 0x80000055u, 0x84000066u, 0xF0000000u };
        load_program(s, prog, 4);
        saturn_scudsp_tick(s, 10);
        check(data_word(s, 0), 0x55, "delay slot runs");
        check(data_word(s, 64), 0x66, "branch target runs");
        check((status(s) >> 0) & 0xFFu, 5, "PC after the branch");
    }

    // 4. A DMA instruction copies two data RAM words to work RAM and advances WAO.
    saturn_reset(s, 0x06004000u, 0x06008000u);
    {
        // MVI WAO = $06007000 >> 2 ; DMA bank 0 -> bus, +4, count 2 ; END
        static const uint32_t prog[] = { 0x9D801C00u, 0xC0011002u, 0xF0000000u };
        saturn_scudsp_write(s, SCU + 0x88, 4, 0);
        saturn_scudsp_write(s, SCU + 0x8C, 4, 0x11111111u);
        saturn_scudsp_write(s, SCU + 0x8C, 4, 0x22222222u);
        saturn_scudsp_write(s, SCU + 0x88, 4, 0);
        load_program(s, prog, 3);
        saturn_scudsp_tick(s, 8);
        uint32_t got = 0;
        for (unsigned i = 0; i < 4; i++) got = (got << 8) | saturn_peek(s, 0x06007000u + i);
        check(got, 0x11111111u, "DMA first word");
        got = 0;
        for (unsigned i = 0; i < 4; i++) got = (got << 8) | saturn_peek(s, 0x06007004u + i);
        check(got, 0x22222222u, "DMA second word");
        check(s->state.scu_dsp.wao, 0x01801C02u, "WAO advances");
    }

    // 5. A conditional jump: XOR makes AC=1 (Z clear), so JMP NZ branches; the instruction after
    //    the jump runs as the delay slot and the sequential target is skipped.
    saturn_reset(s, 0x06004000u, 0x06008000u);
    {
        static const uint32_t prog[] = { 0x94000001u, 0x0C000000u, 0xD2080005u,
                                         0x80000077u, 0x80000088u, 0xF0000000u };
        load_program(s, prog, 6);
        saturn_scudsp_tick(s, 12);
        check(data_word(s, 0), 0x77, "delay slot after a taken JMP");
        check(data_word(s, 1), 0, "sequential target skipped");
        check((status(s) >> 0) & 0xFFu, 7, "PC after the conditional jump");
    }

#ifdef SATURN_HAS_DEVICE_READ
    saturn_reset(s, 0x06004000u, 0x06008000u);
    {
        static const uint32_t prog[] = { 0xC0010002u, 0xF0000000u };
        s->state.scu_dsp.rao = 0x06007000u >> 2;
        s->observe = watch;
        s->user = s;
        load_program(s, prog, 2);
        saturn_scudsp_tick(s, 8);
        check(reads, 8, "external DMA reads");
    }
#endif
    free(s);
    puts(fail ? "scu dsp: FAIL" : "scu dsp: ok");
    return fail;
}
