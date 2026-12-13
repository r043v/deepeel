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
    CHECK(crc32(0, table, 256) == 0x05774a7fu);
    ng_destroy(m);
    return 0;
}
