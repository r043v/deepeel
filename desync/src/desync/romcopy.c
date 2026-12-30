// romcopy: a memory dump of the candidate against the reference's, judged by the ROM.  Where the reference holds bytes
// copied from the ROM and the candidate holds something that is nowhere in it, a transfer lost or mixed up data.  Two
// runs that differ in time differ in their variables; this leaves them out.  Knows no machine.
#include "desync/cli.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HALF = 16, SHOWN = 8 };

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    long size = f && !fseek(f, 0, SEEK_END) ? ftell(f) : -1;
    uint8_t *d = size > 0 && !fseek(f, 0, SEEK_SET) ? malloc((size_t)size) : NULL;
    if (d && fread(d, 1, (size_t)size, f) != (size_t)size) { free(d); d = NULL; }
    if (f) fclose(f);
    if (!d) fprintf(stderr, "desync romcopy: cannot read %s\n", path);
    *n = d ? (size_t)size : 0;
    return d;
}

int dp_desync_romcopy(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: desync romcopy ROM REF.bin CAND.bin\n"); return 2; }
    size_t rom_n, a_n, b_n;
    uint8_t *rom = slurp(argv[0], &rom_n), *a = slurp(argv[1], &a_n), *b = slurp(argv[2], &b_n);
    int rc = 2;
    if (rom && a && b && a_n == b_n) {
        size_t differ = 0, zones = 0, altered = 0, last = 0;
        for (size_t i = 0; i < a_n; i++) {
            if (a[i] == b[i]) continue;
            const int opens = !differ || i - last > 2 * HALF;
            differ++; last = i;
            if (!opens) continue;
            zones++;
            if (i < HALF || i + HALF > a_n) continue;
            if (!memmem(rom, rom_n, a + i - HALF, 2 * HALF) || memmem(rom, rom_n, b + i - HALF, 2 * HALF)) continue;
            if (altered++ < SHOWN) printf("altered copy at %06zX: %02X in the reference, %02X in the candidate\n", i, a[i], b[i]);
        }
        printf("romcopy: %zu bytes differ in %zu zones; %zu zones hold altered ROM data\n", differ, zones, altered);
        rc = altered != 0;
    } else if (rom && a && b)
        fprintf(stderr, "desync romcopy: the dumps have different sizes\n");
    free(rom); free(a); free(b);
    return rc;
}
