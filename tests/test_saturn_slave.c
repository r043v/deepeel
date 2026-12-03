// Slave SH-2: SMPC SSHON starts it, it runs its own registers, SSHOFF stops it.
#include <stdio.h>
#include <string.h>
#include "saturn.h"
#include "saturn_devices.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void) {
    static Saturn s;
    saturn_reset(&s, 0x06004000u, 0x06100000u);
    // master code at 0x06004000 and the slave entry both point at: mov #5,r1 ; add #2,r1 ; nop...
    const uint8_t code[] = {0xe1, 0x05, 0x71, 0x02, 0x00, 0x09, 0x00, 0x09};
    CHECK(saturn_load(&s, 0x06004000u, code, sizeof code));
    CHECK(saturn_step_slave(&s) == 0);                      // off after reset
    saturn_mmio_write(&s, SATURN_SMPC + 0x1f, 1, 0, 0x02);              // SSHON
    CHECK(s.state.slave_on == 1);
    CHECK(saturn_step_slave(&s) == 1);
    CHECK(saturn_step_slave(&s) == 1);
    CHECK(s.state.slave.r[1] == 7);
    CHECK(s.state.cpu.r[1] == 0);                           // the master's registers are untouched
    CHECK(s.state.cpu.pc == 0x06004000u);
    saturn_mmio_write(&s, SATURN_SMPC + 0x1f, 1, 0, 0x03);              // SSHOFF
    CHECK(saturn_step_slave(&s) == 0);
    printf(fails ? "saturn_slave: FAIL\n" : "saturn_slave: ok\n");
    return fails != 0;
}
