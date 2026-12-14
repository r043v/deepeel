// Saturnus replay: a posted sound RAM store overlaps instructions up to the next store.
#include "saturn.h"
#include <stdio.h>
#include <stdlib.h>

static int check(int posted, int flush)
{
    Saturn *s = calloc(1, sizeof *s);
    if (!s) return 1;
    // mov.b r3,@r2 ; nop ; bt/s +0 (not taken) ; mov.l r2,@r1 ; mov.l r2,@r1
    static const uint8_t code[] = {0x22,0x30, 0,9, 0x8d,0, 0x21,0x22, 0x21,0x22};
    saturn_reset(s, 0x06004000, 0x06008000);
    saturn_load(s, 0x06004000, code, sizeof code);
    s->reference_sound_write = posted;
    s->state.cpu.r[2] = 0x25a0bce0;
    s->state.cpu.r[1] = 0x06010000;
    s->state.cpu.sr &= ~1u;
    const unsigned expected[] = {1, 2, posted ? 20 : 4, posted ? 21 : 5};
    int fail = 0;
    for (unsigned i = 0; i < 4; ++i) {
        int ok = saturn_step(s);
        if (flush) saturn_flush(s);
        uint64_t elapsed = s->state.cycles + s->owed;
        if (!ok || elapsed != expected[i]) {
            fprintf(stderr, "posted=%d flush=%d step=%u cycles=%llu expected=%u\n",
                    posted, flush, i, (unsigned long long)elapsed, expected[i]);
            fail = 1;
            break;
        }
    }
    free(s);
    return fail;
}

int main(void)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    return check(0, 0) || check(1, 0) || check(1, 1);
}
