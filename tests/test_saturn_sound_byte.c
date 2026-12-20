// Saturnus compatibility: only byte loads pay for the second 16-bit transfer.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    if (argc != 2) return 1;
    Saturn *s = calloc(1, sizeof *s);
    if (!s) return 1;
    // mov.b @r1,r3 ; mov.w @r1,r3 ; mov.l @r1,r3
    static const uint8_t code[] = {0x63,0x10, 0x63,0x11, 0x63,0x12};
    saturn_reset(s, 0x06004000, 0x06008000);
    saturn_load(s, 0x06004000, code, sizeof code);
    DP_SAT_CPU_M(&s->state).r[1] = 0x25a00000;
    int fail = 0;
    for (unsigned i = 0; i < 3; ++i) {
        uint64_t start = s->state.cycles + s->owed;
        int ok = saturn_step(s);
        uint64_t elapsed = s->state.cycles + s->owed - start;
        unsigned expected = i == 0 && atoi(argv[1]) ? 49 : 25;
        if (!ok || elapsed != expected) {
            fprintf(stderr, "width=%u cycles=%llu expected=%u\n", 1u << i,
                    (unsigned long long)elapsed, expected);
            fail = 1;
        }
    }
    free(s);
    return fail;
}
