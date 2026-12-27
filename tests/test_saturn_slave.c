// Slave SH-2: SSHON starts it through the HLE-BIOS pointer at $06000250, it runs
// concurrently with the master on its own context, MINIT reaches the master, SSHOFF stops it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void poke32(Saturn *s, uint32_t a, uint32_t v) { for (int i = 0; i < 4; i++) saturn_poke(s, a + i, (uint8_t)(v >> (24 - 8 * i))); }

int main(void) {
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);   // focused fixture: the shared-bus test covers that model
    static Saturn s;
    saturn_reset(&s, 0x06004000u, 0x06100000u);
    const uint8_t nops[] = {0x00, 0x09, 0x00, 0x09, 0x00, 0x09, 0x00, 0x09, 0x00, 0x09, 0x00, 0x09, 0x00, 0x09, 0x00, 0x09, 0x00, 0x09, 0x00, 0x09};
    const uint8_t slave_code[] = {0xe1, 0x05, 0x71, 0x02, 0xaf, 0xfe, 0x00, 0x09};   // r1=5; r1+=2; bra . ; nop
    CHECK(saturn_load(&s, 0x06004000u, nops, sizeof nops));
    CHECK(saturn_load(&s, 0x06005000u, slave_code, sizeof slave_code));
    poke32(&s, 0x06000250u, 0x06005000u);
    poke32(&s, 0x060002acu, 0x06080000u);
    for (int i = 0; i < 4; i++) saturn_step(&s);
    CHECK(DP_SAT_CPU_S(&s.state).r[1] == 0);                      // off: nothing runs
    saturn_mmio_write(&s, SATURN_SMPC + 0x1f, 1, 0, 0x02);   // SSHON
    CHECK(s.state.slave_on == 1 && s.state.slave_wait == 0);
    DP_SAT_CPU_M(&s.state).pc = 0x06004000u;
    for (int i = 0; i < 8; i++) saturn_step(&s);
    CHECK(DP_SAT_CPU_S(&s.state).r[1] == 7);                      // the slave ran concurrently
    CHECK(DP_SAT_CPU_S(&s.state).r[15] == 0x06080000u);
    CHECK(DP_SAT_CPU_M(&s.state).r[1] == 0);                            // the master's context is untouched
    CHECK(s.state.in_slave == 0);
    saturn_flush(&s);                                        // device time may be owed between steps
    CHECK(s.state.slave_cycles >= s.state.cycles - 8);       // caught up with the master clock
    saturn_ici(&s, 1);                                       // SINIT on the running slave
    CHECK(DP_SAT_ONCHIP_S(&s.state)[0x11] & 0x80);
    saturn_ici(&s, 0);                                       // MINIT reaches the master's FRT
    CHECK(DP_SAT_ONCHIP_M(&s.state)[0x11] & 0x80);
    saturn_mmio_write(&s, SATURN_SMPC + 0x1f, 1, 0, 0x03);   // SSHOFF
    const uint64_t c = s.state.slave_cycles;
    DP_SAT_CPU_M(&s.state).pc = 0x06004000u;
    for (int i = 0; i < 4; i++) saturn_step(&s);
    CHECK(s.state.slave_cycles == c);
    poke32(&s, 0x06000250u, 0x06000646u);
    saturn_mmio_write(&s, SATURN_SMPC + 0x1f, 1, 0, 0x02);   // SSHON with the default entry
    CHECK(s.state.slave_wait == 1);
    poke32(&s, 0x06000250u, 0x06005000u);
    saturn_ici(&s, 1);
    CHECK(s.state.slave_wait == 0 && DP_SAT_CPU_S(&s.state).pc == 0x06005000u);
    // A slave instruction between a master load and its use must not drain the master pipeline.
    saturn_reset(&s, 0x06004000u, 0x06008000u);
    const uint8_t load_add[] = {0x51, 0xfa, 0x71, 0x01};
    CHECK(saturn_load(&s, 0x06004000u, load_add, sizeof load_add));
    CHECK(saturn_load(&s, 0x06005000u, nops, sizeof nops));
    poke32(&s, 0x06000250u, 0x06005000u);
    poke32(&s, 0x060002acu, 0x06080000u);
    saturn_mmio_write(&s, SATURN_SMPC + 0x1f, 1, 0, 0x02);
    CHECK(saturn_step(&s));
    CHECK(DP_SAT_CPU_S(&s.state).pc == 0x06005002u);
    CHECK(saturn_step(&s));
    // Two 1-state instructions on each CPU: the slave running between the
    // master's load and add does not add pipeline drain to the master.
    CHECK(s.state.cycles + s.owed == 2 && s.state.slave_cycles == 2);
    printf(fails ? "saturn_slave: FAIL\n" : "saturn_slave: ok\n");
    return fails != 0;
}
