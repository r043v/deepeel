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
    // the misaligned mov.l performs its access at the aligned address and arms an address error (vector 9)
    if (!compare_step(&native, &interp, 1) || native.native_steps != 3 || interp.native_steps ||
        native.state.cpu.r[2] != 0xe101a000 || native.state.cpu.addr_err_pending != 1 ||
        native.state.cpu.addr_err_pc != SATURN_WRAM_H + 8 || native.state.cpu.stop != SATURN_RUNNING) {
        fputs("native misaligned access diverged\n", stderr);
        return EXIT_FAILURE;
    }
    // the address error is taken at the instruction boundary: SR and the faulting PC are stacked, PC comes from VBR + $24
    const uint32_t sp = native.state.cpu.r[15];
    if (!compare_step(&native, &interp, 1) || native.state.cpu.addr_err_pending ||
        native.state.cpu.r[15] != sp - 8 || native.state.cpu.pc != 0 ||   // the vector read at VBR + $24 (empty ROM)
        saturn_peek(&native, sp - 8) != 0x06 || saturn_peek(&native, sp - 5) != 0x08) {
        fputs("the address error exception diverged\n", stderr);
        return EXIT_FAILURE;
    }

    static const uint8_t conditional[] = {
        0x8d, 0x01, // bt/s to +6
        0x71, 0x01, // add #1,r1 (native delay slot)
    };
    for (unsigned taken = 0; taken <= 1; ++taken) {
        saturn_reset(&native, SATURN_WRAM_H, SATURN_WRAM_H + 0xfffc);
        if (!saturn_load(&native, SATURN_WRAM_H, conditional, sizeof conditional)) return EXIT_FAILURE;
        native.state.cpu.sr = (native.state.cpu.sr & ~1u) | taken;
        interp = native;
        interp.interp_only = 1;
        if (!compare_step(&native, &interp, 1) ||
            native.state.cycles + native.owed != 2 + taken ||
            native.state.cpu.pc != SATURN_WRAM_H + 4 + 2 * taken ||
            native.state.cpu.r[1] != 1 || native.native_steps != 1) {
            fputs("conditional delay-slot timing diverged\n", stderr);
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
