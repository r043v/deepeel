// Saturn SMPC: INTBACK with peripheral-data acquisition returns the port-1 digital pad, active low.
#include "saturn.h"
#include "saturn_devices.h"
#include <stdio.h>
#include <stdlib.h>

static int fail;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); fail = 1; } } while (0)

int main(void)
{
    Saturn *s = calloc(1, sizeof *s);
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->state.pad[0] = 0x08 | 0x10 | 0x80 | 0x100 | 0x1000;   // Right, A, Start, X, R
    const uint32_t base = 0x20000000u | SATURN_SMPC;
    s->state.smpc[0x01] = 0x00; s->state.smpc[0x03] = 0x08;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);          // COMREG: INTBACK
    const uint8_t *o = &s->state.smpc[0x21];
    CHECK(s->state.smpc[0x61] & 0x80, "PDE set, SR=%02x", s->state.smpc[0x61]);
    CHECK(o[0] == 0xf1 && o[2] == 0x02, "port 1 header %02x %02x", o[0], o[2]);
    CHECK(o[4] == (uint8_t)~(0x80 | 0x08 | 0x04), "data1 %02x", o[4]);   // Right, Start, A pressed
    CHECK(o[6] == (uint8_t)~(0x80 | 0x10), "data2 %02x", o[6]);          // X, R pressed
    CHECK(o[8] == 0xf0, "port 2 empty %02x", o[8]);
    puts(fail ? "FAIL" : "ok");
    return fail;
}
