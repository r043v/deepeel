#include "neogeo_bios_hle.h"
#include <zlib.h>
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "failed: %s\n", #expr); return 1; } } while (0)

int main(void)
{
    static const uint8_t blank[0x20000] = {0};
    NgRom stub = {blank, sizeof blank};
    NgRoms roms = {.p = stub, .bios = stub, .m = stub};
    NgMachine *m = ng_create(&roms);
    CHECK(m && ng_bios_hle_enable(m, ng_bios_variant("us-v2")));
    uint8_t distance[4096];
    for (unsigned i = 0; i < sizeof distance; i += 2) {
        uint16_t word = ng_peek16(m, 0xc03000 + i);
        distance[i] = (uint8_t)(word >> 8);
        distance[i + 1] = (uint8_t)word;
    }
    CHECK(distance[0xfa] == 0x3a);
    CHECK(crc32(0, distance, sizeof distance) == 0x6ccf872cu);
    uint8_t table[512];
    for (unsigned i = 0; i < sizeof table; i += 2) {
        uint16_t word = ng_peek16(m, 0xc04000 + i);
        table[i] = (uint8_t)(word >> 8);
        table[i + 1] = (uint8_t)word;
    }
    CHECK(ng_peek16(m, 0xc04080) == 1);
    CHECK(ng_peek16(m, 0xc04180) == 1);
    CHECK(crc32(0, table, sizeof table) == 0x97591b31u);
    for (unsigned i = 0; i < 256; i += 2) {
        uint16_t word = ng_peek16(m, 0xc04200 + i);
        table[i] = (uint8_t)(word >> 8);
        table[i + 1] = (uint8_t)word;
    }
    /* no BIOS image here: our own permutation, not SNK's */
    uint8_t seen[256] = {0};
    for (unsigned i = 0; i < 256; ++i) CHECK(!seen[table[i]]++);
    CHECK(crc32(0, table, 256) != 0x05774a7fu);
    CHECK(ng_bios_hle_boot(m));
    const uint16_t *vram = ng_state(m)->vram;
    CHECK(vram[0x4f5f] == 0xffff);
    CHECK(vram[0x4f60] == 0);
    CHECK(vram[0x4f61] == 0x4f61);
    ng_destroy(m);
    return 0;
}
