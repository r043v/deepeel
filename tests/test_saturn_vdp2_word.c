// Consecutive VDP2 VRAM word stores share the posted B-bus deadline.
#include "saturn.h"
#include <stdio.h>
#include <stdlib.h>

static int check(int enabled, int posted, uint32_t addr, unsigned width)
{
    Saturn *s = calloc(1, sizeof *s);
    if (!s) return 1;
    // mov.b/w/l r0,@r8 ; nop ; mov.l r0,@r1
    const uint8_t code[] = {0x28, width, 0,9, 0x21,0x02};
    saturn_reset(s, 0x06004000, 0x06008000);
    saturn_load(s, 0x06004000, code, sizeof code);
    s->reference_sound_write = posted;
    s->state.cpu.r[8] = addr;
    s->state.cpu.r[1] = 0x06010000;
    unsigned expected = enabled && posted && width == 1 && addr < 0x25f00000 ? 6 : 3;
    int ok = saturn_step(s);
    saturn_flush(s);
    ok = ok && saturn_step(s) && saturn_step(s);
    uint64_t elapsed = s->state.cycles + s->owed;
    free(s);
    if (ok && elapsed == expected) return 0;
    fprintf(stderr, "addr=%08x width=%u cycles=%llu expected=%u\n",
            addr, 1u << width, (unsigned long long)elapsed, expected);
    return 1;
}

int main(int argc, char **argv)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    if (argc != 2) return 1;
    int enabled = atoi(argv[1]);
    for (unsigned i = 0; i < 3; ++i)
        if (check(enabled, 1, 0x25e00000, i)) return 1;
    return check(enabled, 0, 0x25e00000, 1) || check(enabled, 1, 0x25f00000, 1);
}
