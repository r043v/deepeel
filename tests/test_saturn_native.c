#include "saturn.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int compare_step(Saturn *native, Saturn *interp, int expected)
{
    const int native_ok = saturn_step(native);
    const int interp_ok = saturn_step(interp);
    return native_ok == expected && interp_ok == expected &&
           !memcmp(&native->state, &interp->state, sizeof native->state);
}

int main(void)
{
    static Saturn native, interp;
    static const uint8_t program[] = {
        0xe1, 0x01, // mov #1,r1 (native)
        0xa0, 0x00, // bra to +6 (interpreter)
        0x71, 0x01, // add #1,r1 (native delay slot)
        0x00, 0x09, // replaced with an uncovered word before execution
        0x62, 0x02, // mov.l @r0,r2 (native, faults on the odd address in r0)
    };
    saturn_reset(&native, SATURN_WRAM_H, SATURN_WRAM_H + 0xfffc);
    if (!saturn_load(&native, SATURN_WRAM_H, program, sizeof program)) return EXIT_FAILURE;
    native.state.cpu.r[0] = SATURN_WRAM_H + 1;
    interp = native;
    interp.interp_only = 1;

    if (!compare_step(&native, &interp, 1) || !compare_step(&native, &interp, 1) ||
        native.native_steps != 2 || native.state.cpu.r[1] != 2) {
        fputs("native execution or branch delay diverged\n", stderr);
        return EXIT_FAILURE;
    }
    saturn_poke(&native, SATURN_WRAM_H + 6, 0xe3);
    saturn_poke(&interp, SATURN_WRAM_H + 6, 0xe3);
    if (!compare_step(&native, &interp, 1) || native.native_steps != 2 || native.state.cpu.r[3] != 9) {
        fputs("the rewritten opcode did not fall back\n", stderr);
        return EXIT_FAILURE;
    }
    if (!compare_step(&native, &interp, 0) || native.native_steps != 3 ||
        native.state.cpu.stop != SATURN_ADDRESS_ERROR || interp.native_steps) {
        fputs("native address error diverged\n", stderr);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
