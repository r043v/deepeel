// Internal backup RAM answers one data byte per 16-bit word: the byte lives on the odd address, the even one
// reads $FF, byte writes to even addresses are dropped and a word write stores its low byte.  This is the
// Saturnus (BizHawk 2.2.1) mapping, and NiGHTS' own backup driver relies on it to format and save its diary.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include <stdio.h>
#include <stdlib.h>

static int fail;

static void put(Saturn *s, uint32_t pc, const uint8_t *code, size_t size)
{
    for (size_t i = 0; i < size; i++) saturn_poke(s, pc + (uint32_t)i, code[i]);
}

static void step(Saturn *s, uint32_t at)
{
    DP_SAT_CPU_M(&s->state).pc = at;
    DP_SAT_CPU_M(&s->state).pr = 0x06008000u;
    saturn_step(s);
}

int main(void)
{
    // mov.b r0,@r1 ; mov.b @r1,r0   -> write then read back through the CPU bus
    static const uint8_t byte_rw[] = { 0x21, 0x00, 0x60, 0x10 };
    // mov.w r0,@r1 ; mov.w @r1,r0
    static const uint8_t word_rw[] = { 0x21, 0x01, 0x60, 0x11 };

    Saturn *s = calloc(1, sizeof *s);
    saturn_reset(s, 0x06004000u, 0x06008000u);

    // A byte write to an even address is dropped; reads there return $FF.
    saturn_poke(s, 0x00180000u, 0x00);
    put(s, 0x06004000u, byte_rw, sizeof byte_rw);
    DP_SAT_CPU_M(&s->state).r[1] = 0x00180000u;
    DP_SAT_CPU_M(&s->state).r[0] = 0xaa;
    step(s, 0x06004000u);
    step(s, 0x06004002u);
    if ((DP_SAT_CPU_M(&s->state).r[0] & 0xffu) != 0xffu) fail = 1;

    // A byte write to an odd address stores the byte.
    DP_SAT_CPU_M(&s->state).r[1] = 0x00180001u;
    DP_SAT_CPU_M(&s->state).r[0] = 0x11;
    step(s, 0x06004000u);
    step(s, 0x06004002u);
    if ((DP_SAT_CPU_M(&s->state).r[0] & 0xffu) != 0x11u) fail = 1;

    // A word write keeps its low byte on the odd address; a word read returns $FF00 | byte.
    put(s, 0x06004000u, word_rw, sizeof word_rw);
    DP_SAT_CPU_M(&s->state).r[1] = 0x00180000u;
    DP_SAT_CPU_M(&s->state).r[0] = 0x2233;
    step(s, 0x06004000u);
    step(s, 0x06004002u);
    if ((DP_SAT_CPU_M(&s->state).r[0] & 0xffffu) != 0xff33u) fail = 1;   // mov.w sign-extends
    if (saturn_peek(s, 0x00180001u) != 0x33) fail = 1;
    if (saturn_peek(s, 0x00180000u) == 0x22) fail = 1;   // the high byte is not a second storage byte

    puts(fail ? "backup ram word/byte mapping: FAIL" : "backup ram word/byte mapping: ok");
    free(s);
    return fail;
}
