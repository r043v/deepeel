// CD block (HLE): Play Disc counts frames from the start, Calculate/Get Actual Size and Get Sector Info use the
// commands 0x52/0x53/0x54, Get Buffer Size reports free/total blocks, sector data commands raise EHST.
#include <stdio.h>
#include <string.h>
#include "saturn.h"
#include "saturn_devices.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

enum { SECTORS = 64 };
static uint8_t disc[SECTORS * 2048];

static void command(Saturn *s, uint16_t cr1, uint16_t cr2, uint16_t cr3, uint16_t cr4)
{
    const uint16_t v[4] = { cr1, cr2, cr3, cr4 };
    for (unsigned i = 0; i < 4; i++) {
        s->state.cd[0x18 + 4 * i] = (uint8_t)(v[i] >> 8);
        s->state.cd[0x19 + 4 * i] = (uint8_t)v[i];
    }
    saturn_cd_write(s, SATURN_CD_REGS + 0x24, 2, cr4);
    CHECK(!(s->state.cdb.hirq & 1));
    CHECK(s->state.cdb.cmd_cycles > 1);
    saturn_cd_advance(s, s->state.cdb.cmd_cycles - 1);
    CHECK(!(s->state.cdb.hirq & 1));
    saturn_cd_advance(s, 1);
    CHECK(s->state.cdb.hirq & 1);
}

static uint16_t cr(const Saturn *s, unsigned i) { return (uint16_t)(s->state.cd[0x18 + 4 * i] << 8 | s->state.cd[0x19 + 4 * i]); }

static void poke32(Saturn *s, uint32_t address, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) saturn_poke(s, address + i, value >> (24 - 8 * i));
}

int main(void)
{
    static Saturn s;
    saturn_reset(&s, 0x06004000u, 0x06100000u);
    s.disc = disc; s.disc_size = sizeof disc; s.disc_sector = 2048; s.disc_header = 0;
    saturn_cd_reset(&s);

    command(&s, 0x5000, 0, 0, 0);                              // Get Buffer Size
    CHECK(cr(&s, 1) == SATURN_CD_BUFFER && cr(&s, 3) == SATURN_CD_BUFFER);
    CHECK((cr(&s, 2) >> 8) == 24);

    command(&s, 0x1080, 0x0000 + 160, 0x0080, 3);             // Play Disc: frame address 160, 3 frames
    for (unsigned i = 0; i < 2; i++) saturn_cd_tick(&s);       // the first sector is there, one more per tick
    command(&s, 0x5100, 0, 0, 0);                              // Get Sector Number
    CHECK(cr(&s, 3) == 3);
    command(&s, 0x5200, 1, 0x0000, 2);                         // Calculate Actual Size: 2 sectors from the second
    command(&s, 0x5300, 0, 0, 0);                              // Get Actual Size
    CHECK(cr(&s, 1) == 2 * 1024);                              // 2048-byte sectors counted in words
    command(&s, 0x5400, 2, 0, 0);                              // Get Sector Info of the third sector
    CHECK((cr(&s, 0) & 0xff) == 0 && cr(&s, 1) == 162);
    command(&s, 0x6100, 0, 0, 1);                              // Get Sector Data
    CHECK(s.state.cdb.hirq & 0x0080);                          // EHST
    const uint32_t dst = 0x06008000u;
    for (unsigned i = 0; i < 20; i++) disc[10 * 2048 + i] = 0x40 + i;
    saturn_poke(&s, dst + 17, 0x99);
    poke32(&s, SATURN_SCU, 0x25818000u);
    poke32(&s, SATURN_SCU + 4, dst);
    poke32(&s, SATURN_SCU + 8, 17);
    poke32(&s, SATURN_SCU + 0x0c, 2);
    poke32(&s, SATURN_SCU + 0x14, 7);
    poke32(&s, SATURN_SCU + 0x10, 0x101);
    saturn_mmio_write(&s, SATURN_SCU + 0x10, 4, 0, 0x101);
    CHECK(s.state.dma_unsupported == 0);
    CHECK(s.state.cdb.xfer_pos == 17);
    for (unsigned i = 0; i < 17; i++) CHECK(saturn_peek(&s, dst + i) == 0x40 + i);
    CHECK(saturn_peek(&s, dst + 17) == 0x99);
    s.state.cdb.hirq = 0;
    command(&s, 0x6200, 0, 0, 0xffff);                         // Delete Sector Data
    CHECK(s.state.cdb.hirq & 0x0080);
    command(&s, 0x5100, 0, 0, 0);
    CHECK(cr(&s, 3) == 0);
    printf(fails ? "saturn_cd: FAIL\n" : "saturn_cd: ok\n");
    return fails != 0;
}
