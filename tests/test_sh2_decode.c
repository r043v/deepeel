// SH-2 decoder completeness: the valid opcode set must be exactly the SH7604 instruction set
// (53 752 of the 65 536 encodings, computed from the manual's bit patterns), and every branch
// with a delay slot must report it.
#include "saturn.h"
#include <stdio.h>

int main(void)
{
    int valid = 0, fail = 0;
    for (int op = 0; op < 65536; op++)
        if (saturn_decode((uint16_t)op).kind != SATURN_INVALID) valid++;
    if (valid != 53752) { printf("FAIL: %d valid opcodes, expected 53752\n", valid); fail = 1; }
    static const struct { uint16_t op; int delay; } d[] = {
        { 0xA000, 1 }, { 0xB000, 1 }, { 0x8B00, 0 }, { 0x8F00, 1 }, { 0x400B, 1 }, { 0x402B, 1 },
        { 0x000B, 1 }, { 0x002B, 1 }, { 0x0003, 1 }, { 0x0023, 1 }, { 0x8900, 0 },
    };
    for (unsigned i = 0; i < sizeof d / sizeof *d; i++)
        if (saturn_decode(d[i].op).delay != d[i].delay) {
            printf("FAIL: opcode %04x delay %d expected %d\n", d[i].op, saturn_decode(d[i].op).delay, d[i].delay);
            fail = 1;
        }
    puts(fail ? "sh2 decode: FAIL" : "sh2 decode: ok (53752 opcodes)");
    return fail;
}
