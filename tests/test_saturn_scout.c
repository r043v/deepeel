// A state written by the recompiled game (saturn_scout_write) becomes a state of the explorer: same memory and
// registers, and the code the game had copied to work RAM is found again in the ROM space.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "../src/platform/saturn/saturn_platform.h"

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "line %d: %s\n", __LINE__, #test); return 1; } } while (0)

enum { BASE = 0x06004000, COPY = 0x06050002, OTHER = 0x06060000, SIZE = 512 };

int main(void)
{
    static uint8_t disc[2048], code[SIZE];
    uint32_t seed = 1;
    for (unsigned i = 0; i < SIZE; i++) code[i] = (uint8_t)((seed = seed * 1103515245u + 12345u) >> 16);
    const SaturnImage image = {
        .entry = BASE, .base = BASE, .size = SIZE, .bytes = code,
        .sector_size = sizeof disc, .disc = disc, .disc_size = sizeof disc,
    };
    static Saturn game;
    saturn_reset(&game, BASE, 0x06100000);
    game.disc = disc; game.disc_size = sizeof disc;
    for (unsigned i = 0; i < SIZE; i++) saturn_poke(&game, BASE + i, code[i]);
    for (unsigned i = 0; i < SIZE; i++) {
        saturn_poke(&game, COPY + i, code[i]);
        saturn_poke(&game, OTHER + i, (uint8_t)(code[i] ^ 0x5a));   // bytes of no file
    }
    saturn_poke(&game, COPY + 100, (uint8_t)~code[100]);   // a relocated byte
    DP_SAT_CPU_M(&game.state).pc = OTHER;
    DP_SAT_CPU_M(&game.state).r[3] = 0x12345678;
    char path[] = "deepeel-scout.XXXXXX";
    const int fd = mkstemp(path);
    CHECK(fd >= 0);
    close(fd);
    CHECK(saturn_scout_write(&game, path));

    DpMachine *m = dp_machine_saturn(&image);
    CHECK(m && m->scout_load);
    CHECK(m->rom_index(m, COPY) < 0);
    CHECK(m->scout_load(m, path));
    DpRegState regs;
    CHECK(m->pc(m) == OTHER && m->get_regs(m, &regs) && regs.v[3] == 0x12345678);
    const int64_t first = m->rom_index(m, BASE);
    CHECK(first >= 0);
    for (unsigned i = 0; i < SIZE; i++) {
        CHECK(m->rom_index(m, BASE + i) == first + i);
        CHECK(m->fetch(m, COPY + i) == saturn_peek(&game, COPY + i));
        CHECK(m->rom_index(m, OTHER + i) < 0);
        const int64_t at = m->rom_index(m, COPY + i);
        if (i == 100) CHECK(at < 0);
        else CHECK(at == first + i);
    }

    // a cut file, a longer one and a missing one are refused, and the machine stays as it was
    m->poke(m, OTHER, 0x77);
    FILE *f = fopen(path, "ab");
    CHECK(f && fputc(0, f) == 0 && !fclose(f));
    CHECK(!m->scout_load(m, path));
    CHECK(!truncate(path, 4096));
    CHECK(!m->scout_load(m, path));
    CHECK(!unlink(path));
    CHECK(!m->scout_load(m, path));
    CHECK(m->fetch(m, OTHER) == 0x77 && m->rom_index(m, COPY) == first);
    m->close(m);
    return 0;
}
