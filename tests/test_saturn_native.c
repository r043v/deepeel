#include "saturn.h"
#include "../src/mach/saturn_layout.h"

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
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    static Saturn native, interp;
    const uint32_t cart_alias = 0x20000000u + SATURN_CART_RAM_BASE;
    saturn_reset(&native, cart_alias, SATURN_WRAM_H + 0xfffc);
    saturn_poke(&native, cart_alias, 0xe1);
    if (saturn_peek(&native, SATURN_CART_RAM_BASE) != 0xff ||
        saturn_peek(&native, 0x24ffffff) != 0xff)
        return EXIT_FAILURE;
    native.cart_ram_enabled = 1;
    saturn_reset(&native, cart_alias, SATURN_WRAM_H + 0xfffc);
    saturn_poke(&native, cart_alias, 0xe1); // mov #1,r1
    saturn_poke(&native, cart_alias + 1, 0x01);
    saturn_poke(&native, cart_alias + SATURN_CART_RAM_SIZE - 1, 0x5a);
    if (saturn_peek(&native, SATURN_CART_RAM_BASE) != 0xe1 ||
        saturn_peek(&native, SATURN_CART_RAM_BASE + SATURN_CART_RAM_SIZE - 1) != 0x5a ||
        saturn_peek(&native, cart_alias + SATURN_CART_RAM_SIZE) != 0xff ||
        saturn_peek(&native, 0x24ffffff) != 0x5c ||
        !saturn_step(&native) || DP_SAT_CPU_M(&native.state).r[1] != 1) {
        fputs("4 MiB cartridge bus mapping diverged\n", stderr);
        return EXIT_FAILURE;
    }
    saturn_reset(&native, cart_alias, SATURN_WRAM_H + 0xfffc);
    if (!native.cart_ram_enabled || saturn_peek(&native, SATURN_CART_RAM_BASE) != 0)
        return EXIT_FAILURE;
    native.cart_ram_enabled = 0;

    static const uint8_t program[] = {
        0xe1, 0x01, // mov #1,r1 (native)
        0xa0, 0x00, // bra to +6 (interpreter)
        0x71, 0x01, // add #1,r1 (native delay slot)
        0x00, 0x09, // replaced with an uncovered word before execution
        0x62, 0x02, // mov.l @r0,r2 (native, faults on the odd address in r0)
    };
    saturn_reset(&native, SATURN_WRAM_H, SATURN_WRAM_H + 0xfffc);
    if (!saturn_load(&native, SATURN_WRAM_H, program, sizeof program)) return EXIT_FAILURE;
    DP_SAT_CPU_M(&native.state).r[0] = SATURN_WRAM_H + 1;
    interp = native;
    DP_SAT_RESYNC(&interp);   // a copy of the machine keeps the pointer into the original's SH-2 contexts
    interp.interp_only = 1;

    if (!compare_step(&native, &interp, 1) || !compare_step(&native, &interp, 1) ||
        native.native_steps != 2 || DP_SAT_CPU_M(&native.state).r[1] != 2) {
        fputs("native execution or branch delay diverged\n", stderr);
        return EXIT_FAILURE;
    }
    saturn_poke(&native, SATURN_WRAM_H + 6, 0xe3);
    saturn_poke(&interp, SATURN_WRAM_H + 6, 0xe3);
    if (!compare_step(&native, &interp, 1) || native.native_steps != 2 || DP_SAT_CPU_M(&native.state).r[3] != 9) {
        fputs("the rewritten opcode did not fall back\n", stderr);
        return EXIT_FAILURE;
    }
    // the misaligned mov.l performs its access at the aligned address and arms an address error (vector 9)
    if (!compare_step(&native, &interp, 1) || native.native_steps != 3 || interp.native_steps ||
        DP_SAT_CPU_M(&native.state).r[2] != 0xe101a000 || DP_SAT_CPU_M(&native.state).addr_err_pending != 1 ||
        DP_SAT_CPU_M(&native.state).addr_err_pc != SATURN_WRAM_H + 8 || DP_SAT_CPU_M(&native.state).stop != SATURN_RUNNING) {
        fputs("native misaligned access diverged\n", stderr);
        return EXIT_FAILURE;
    }
    // the address error is taken at the instruction boundary: SR and the PC of the next instruction are stacked (SH7604
    // manual 4.3.2), PC comes from VBR + $24
    const uint32_t sp = DP_SAT_CPU_M(&native.state).r[15];
    if (!compare_step(&native, &interp, 1) || DP_SAT_CPU_M(&native.state).addr_err_pending ||
        DP_SAT_CPU_M(&native.state).r[15] != sp - 8 || DP_SAT_CPU_M(&native.state).pc != 0 ||   // the vector read at VBR + $24 (empty ROM)
        saturn_peek(&native, sp - 8) != 0x06 || saturn_peek(&native, sp - 5) != 0x0a) {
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
        DP_SAT_CPU_M(&native.state).sr = (DP_SAT_CPU_M(&native.state).sr & ~1u) | taken;
        interp = native;
    DP_SAT_RESYNC(&interp);   // a copy of the machine keeps the pointer into the original's SH-2 contexts
        interp.interp_only = 1;
        if (!compare_step(&native, &interp, 1) ||
            native.state.cycles + native.owed != 2 + taken ||
            DP_SAT_CPU_M(&native.state).pc != SATURN_WRAM_H + 4 + 2 * taken ||
            DP_SAT_CPU_M(&native.state).r[1] != 1 || native.native_steps != 1) {
            fputs("conditional delay-slot timing diverged\n", stderr);
            return EXIT_FAILURE;
        }
    }
    static const uint8_t scsp_write[] = { 0x20, 0x11 }; // mov.w r1,@r0
    saturn_reset(&native, SATURN_WRAM_H, SATURN_WRAM_H + 0xfffc);
    if (!saturn_load(&native, SATURN_WRAM_H, scsp_write, sizeof scsp_write))
        return EXIT_FAILURE;
    DP_SAT_CPU_M(&native.state).r[0] = 0x25b0042e;
    DP_SAT_CPU_M(&native.state).r[1] = 0x40;
    saturn_poke(&native, 0x05b0042d, 0xc0);
    interp = native;
    DP_SAT_RESYNC(&interp);   // a copy of the machine keeps the pointer into the original's SH-2 contexts
    interp.interp_only = 1;
    if (!compare_step(&native, &interp, 1) ||
        saturn_peek(&native, 0x05b0042d) != 0x80) {
        fputs("MCIRE did not clear only the requested SCSP pending bit\n", stderr);
        return EXIT_FAILURE;
    }
    static const uint8_t frc_reads[] = {
        0x60, 0x10, // mov.b @r1,r0
        0x60, 0x20, // mov.b @r2,r0
    };
    saturn_reset(&native, SATURN_WRAM_H, SATURN_WRAM_H + 0xfffc);
    if (!saturn_load(&native, SATURN_WRAM_H, frc_reads, sizeof frc_reads))
        return EXIT_FAILURE;
    DP_SAT_CPU_M(&native.state).r[1] = 0xfffffe12u;
    DP_SAT_CPU_M(&native.state).r[2] = 0xfffffe13u;
    saturn_poke(&native, 0xfffffe16u, 3); // external clock, advance explicitly below
    saturn_poke(&native, 0xfffffe12u, 0x12);
    saturn_poke(&native, 0xfffffe13u, 0xff);
    if (!saturn_step(&native) || DP_SAT_CPU_M(&native.state).r[0] != 0x12)
        return EXIT_FAILURE;
    saturn_poke(&native, 0xfffffe12u, 0x13);
    saturn_poke(&native, 0xfffffe13u, 0);
    if (!saturn_step(&native) || DP_SAT_CPU_M(&native.state).r[0] != UINT32_MAX) {
        fputs("FRC low byte did not retain the value latched by the high byte read\n", stderr);
        return EXIT_FAILURE;
    }
    // A full TVSTAT polling lap, then loads in a branch slot and before an overwrite.
    static const uint8_t dependencies[] = {
        0x85, 0x22, // mov.w @(4,r2),r0
        0xc8, 0x08, // tst #8,r0
        0x89, 0xff, // bt to next instruction (taken during active display)
        0x51, 0xfa, // mov.l @(40,r15),r1
        0x71, 0x01, // add #1,r1
        0x1f, 0x1a, // mov.l r1,@(40,r15)
        0xa0, 0x00, 0x00, 0x09, // bra; nop
        0xa0, 0x00, 0x51, 0xfa, // bra; mov.l @(40,r15),r1
        0x71, 0x01, 0x51, 0xfa, 0xe1, 0x01, 0x71, 0x01,
    };
    // Cumulative states with the current B-bus model: the first VDP2 word
    // read pays 2 x 20 bus cycles + 1 state (41), then each instruction adds
    // its own state cost (3 for BRA/delay-slot pairs).
    static const unsigned elapsed[] = {41, 42, 45, 46, 47, 48, 51, 54, 55, 56, 57, 58};
    saturn_reset(&native, SATURN_WRAM_H, SATURN_WRAM_H + 0x8000);
    if (!saturn_load(&native, SATURN_WRAM_H, dependencies, sizeof dependencies))
        return EXIT_FAILURE;
    DP_SAT_CPU_M(&native.state).r[2] = 0x20000000u | SATURN_VDP2_REGS;
    interp = native;
    DP_SAT_RESYNC(&interp);   // a copy of the machine keeps the pointer into the original's SH-2 contexts
    interp.interp_only = 1;
    const uint64_t hits = native.native_steps;
    for (unsigned i = 0; i < sizeof elapsed / sizeof *elapsed; i++) {
        if (!compare_step(&native, &interp, 1) ||
            native.state.cycles + native.owed != elapsed[i] ||
            interp.state.cycles + interp.owed != elapsed[i]) {
            fprintf(stderr, "load interlock timing at step %u\n", i);
            return EXIT_FAILURE;
        }
    }
    if (native.native_steps - hits != 10) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
