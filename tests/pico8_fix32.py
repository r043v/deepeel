"""Boundary values of the PICO-8 fixed point runtime (targets/pico8/runtime/fix32.h)."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
RUNTIME = ROOT.parent / "m0boy/targets/pico8/runtime"

CASES = (
    # wrapping
    ("fix32_add(0x7fffffff, 1)", 0x80000000),
    ("fix32_sub(INT32_MIN, 1)", 0x7fffffff),
    ("fix32_neg(INT32_MIN)", 0x80000000),
    ("fix32_mul(fix32_from_int(256), fix32_from_int(128))", 0x80000000),
    ("fix32_mul(-1, 1)", 0xffffffff),
    # saturation
    ("fix32_div(FIX32_ONE, 0)", 0x7fffffff),
    ("fix32_div(-FIX32_ONE, 0)", 0x80000001),
    ("fix32_div(0, 0)", 0x7fffffff),
    ("fix32_div(fix32_from_int(100), 1)", 0x7fffffff),
    ("fix32_div(INT32_MIN, FIX32_ONE)", 0x80000000),
    ("fix32_div(INT32_MIN, -FIX32_ONE)", 0x7fffffff),
    ("fix32_idiv(fix32_from_int(-7), fix32_from_int(2))", 0xfffc0000),
    # remainder
    ("fix32_mod(fix32_from_int(-7), fix32_from_int(3))", 0x00020000),
    ("fix32_mod(fix32_from_int(7), fix32_from_int(-3))", 0x00010000),
    ("fix32_mod(12345, 0)", 0),
    ("fix32_mod(INT32_MIN, -1)", 0),
    # rounding
    ("fix32_flr(-1)", 0xffff0000),
    ("fix32_ceil(1)", 0x00010000),
    ("fix32_ceil(-1)", 0),
    ("fix32_abs(INT32_MIN)", 0x7fffffff),
    ("fix32_sgn(0)", 0x00010000),
    # shifts and rotations
    ("fix32_shl(1, 32)", 0),
    ("fix32_shl(0x100, -8)", 1),
    ("fix32_shr(INT32_MIN, 40)", 0xffffffff),
    ("fix32_shr(1, -4)", 16),
    ("fix32_lshr(INT32_MIN, 31)", 1),
    ("fix32_lshr(-1, 32)", 0),
    ("fix32_rotl(0x12345678, 0)", 0x12345678),
    ("fix32_rotl(0x12345678, 40)", 0x34567812),
    ("fix32_rotr(0x12345678, 8)", 0x78123456),
    ("fix32_rotr(0x12345678, 32)", 0x12345678),
    # order and conversion
    ("fix32_mid(5, 1, 3)", 3),
    ("fix32_mid(1, 5, 9)", 5),
    ("fix32_pow(fix32_from_int(2), fix32_from_int(10))", 0x04000000),
    ("fix32_pow(fix32_from_int(-1), FIX32_ONE / 2)", 0),
)


def main():
    checks = "".join(f'    bad += check("{e}", {e}, 0x{v:08x}u);\n' for e, v in CASES)
    source = f'''#include <stdio.h>
#include "fix32.h"
static int check(const char *what, fix32_t got, uint32_t want)
{{
    if ((uint32_t)got == want) return 0;
    printf("%s = %08x, expected %08x\\n", what, (uint32_t)got, want);
    return 1;
}}
int main(void)
{{
    int bad = 0;
{checks}    return bad != 0;
}}
'''
    with tempfile.TemporaryDirectory() as folder:
        c, exe = Path(folder) / "t.c", Path(folder) / "t"
        c.write_text(source)
        subprocess.run(["cc", "-std=c99", "-O1", "-fsanitize=undefined", "-fno-sanitize-recover=all",
                        f"-I{RUNTIME}", c, "-o", exe, "-lm"], check=True)
        subprocess.run([exe], check=True)
    print(f"{len(CASES)} boundary cases")


if __name__ == "__main__":
    main()
