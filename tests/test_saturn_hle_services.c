// Service-level Saturn HLE: no BIOS image, generated work area/stubs, system
// services, backup, CD/MPEG and direct disc boot.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "saturn.h"
#include "saturn_hle.h"
#include "saturn_devices.h"
#include "saturn_image.h"
#include "saturn_vdp.h"
#include "../src/mach/saturn_layout.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static unsigned synth_nonzero, synth_abs_l, synth_abs_r;
static void synth_audio(void *user, int16_t left, int16_t right)
{
    (void)user;
    if (left || right) synth_nonzero++;
    synth_abs_l += (unsigned)(left < 0 ? -(int)left : left);
    synth_abs_r += (unsigned)(right < 0 ? -(int)right : right);
}

static void p32(Saturn *s, uint32_t a, uint32_t v)
{
    for (unsigned i = 0; i < 4; i++) saturn_poke(s, a + i, (uint8_t)(v >> (24 - 8 * i)));
}

static void p16(Saturn *s, uint32_t a, uint16_t v)
{
    saturn_poke(s, a, (uint8_t)(v >> 8)); saturn_poke(s, a + 1, (uint8_t)v);
}

static uint32_t g32(const Saturn *s, uint32_t a)
{
    uint32_t v = 0;
    for (unsigned i = 0; i < 4; i++) v = (v << 8) | saturn_peek(s, a + i);
    return v;
}

static int call(Saturn *s, uint32_t pc, uint32_t r4, uint32_t r5, uint32_t r6)
{
    SaturnCpu *c = &DP_SAT_CPU_M(&s->state);
    c->pc = pc;
    c->pr = 0x06008000;
    c->r[4] = r4; c->r[5] = r5; c->r[6] = r6;
    for (unsigned i = 0; i < 8 && c->pc != c->pr; i++)
        if (!saturn_step(s)) return 0;
    return c->pc == c->pr && c->stop == SATURN_RUNNING;
}

/* A service that waits for the drive: as long as it needs, up to ten emulated seconds. */
static int32_t disc_call(Saturn *s, uint32_t pc, uint32_t r4, uint32_t r5, uint32_t r6)
{
    SaturnCpu *c = &DP_SAT_CPU_M(&s->state);
    const uint64_t until = s->state.frame + 600;
    c->pc = pc; c->pr = 0x06008000; c->r[4] = r4; c->r[5] = r5; c->r[6] = r6;
    c->sr = 0xf0;
    while (c->pc != c->pr && s->state.frame < until) if (!saturn_step(s)) return -9999;
    return c->pc == c->pr ? (int32_t)c->r[0] : -9998;
}

static void put16(uint8_t *p, unsigned off, uint16_t v)
{
    p[off] = (uint8_t)(v >> 8); p[off + 1] = (uint8_t)v;
}

static void put32be(uint8_t *p, unsigned off, uint32_t v)
{
    p[off] = (uint8_t)(v >> 24); p[off + 1] = (uint8_t)(v >> 16);
    p[off + 2] = (uint8_t)(v >> 8); p[off + 3] = (uint8_t)v;
}

static void put32le(uint8_t *p, unsigned off, uint32_t v)
{
    p[off] = (uint8_t)v; p[off + 1] = (uint8_t)(v >> 8);
    p[off + 2] = (uint8_t)(v >> 16); p[off + 3] = (uint8_t)(v >> 24);
}

/* A synthetic raw data disc: IP at lba 0, ISO root at lba 16, game file at lba 21. */
static void make_disc(uint8_t disc[24 * 2048])
{
    memset(disc, 0, 24 * 2048);
    memcpy(disc, "SEGA SEGASATURN ", 16);
    memcpy(disc + 0x40, "JTUE", 4);
    put32be(disc, 0xe0, 0x1000);          // IP size (16 user sectors)
    put32be(disc, 0xf0, 0x06004000);      // first root file load address
    put16(disc, 0xe00, 0xe02a);           // IP at entry $06002E00: mov #42,r0
    put16(disc, 0xe02, 0x0009);           // nop
    uint8_t *pvd = disc + 16 * 2048;
    memcpy(pvd + 1, "CD001", 5);
    put32le(pvd, 158, 20);                 // root directory LBA
    put32le(pvd, 166, 2048);               // root directory size
    uint8_t *dir = disc + 20 * 2048;
    dir[0] = 34; put32le(dir, 2, 20); put32le(dir, 10, 2048); dir[25] = 2;
    memcpy(dir + 34, dir, 34); dir[32] = dir[66] = 1; dir[67] = 1;   // "." and ".."
    uint8_t *rec = dir + 68;
    rec[0] = 44; put32le(rec, 2, 21); put32le(rec, 10, 64); rec[25] = 0; rec[32] = 8;
    memcpy(rec + 33, "GAME.BIN", 8);
    put16(disc, 21 * 2048, 0xe05a);       // game file: mov #90,r0
    put16(disc, 21 * 2048 + 2, 0x000b);   // rts
    put16(disc, 21 * 2048 + 4, 0x0009);
}

static void test_profiles(void)
{
    CHECK(saturn_hle_profile_count() >= 6);
    CHECK(saturn_hle_profile_parse("us-1.00a") == SATURN_BIOS_US_100A);
    CHECK(saturn_hle_profile_parse("jp-1.00") == SATURN_BIOS_JP_100);
    CHECK(saturn_hle_profile_parse("eu-1.01") == SATURN_BIOS_EU_101);
    CHECK(saturn_hle_profile_parse("jp-1.01") == SATURN_BIOS_JP_101);
    CHECK(saturn_hle_profile_exists("us-1.00"));
    CHECK(!saturn_hle_profile_exists("not-a-bios"));
    const char *name = NULL;
    int warn = 0;
    SaturnBiosProfile p = saturn_hle_select_profile(NULL, "jp-1.01", &name, &warn);
    CHECK(p == SATURN_BIOS_JP_101 && !warn && name && !strcmp(name, "jp-1.01"));
    CHECK(saturn_hle_select_profile(NULL, "bogus", &name, &warn) == SATURN_BIOS_US_100A && warn);
    for (unsigned i = 0; i < saturn_hle_profile_count(); i++)
        CHECK(saturn_hle_profile_at(i) != NULL);
}


static void test_all_profiles_boot(void)
{
    static uint8_t disc[24 * 2048];
    for (unsigned i = 0; i < saturn_hle_profile_count(); i++) {
        const char *name = saturn_hle_profile_desc_name(saturn_hle_profile_at(i));
        const SaturnBiosProfile id = saturn_hle_profile_desc_id(saturn_hle_profile_at(i));
        CHECK(saturn_hle_profile_exists(name) && saturn_hle_profile_parse(name) == id);
        make_disc(disc);
        SaturnImage image;
        memset(&image, 0, sizeof image);
        image.entry = SATURN_IP_ENTRY; image.stack = 0x06002000;
        image.sector_size = 2048; image.disc = disc; image.disc_size = sizeof disc;
        static Saturn s;
        saturn_reset(&s, image.entry, image.stack);
        CHECK(saturn_hle_boot(&s, &image, id));
        CHECK(saturn_hle_valid_state(&s) && saturn_hle_inventory_gaps(&s) == 0);
        CHECK(saturn_step(&s) && DP_SAT_CPU_M(&s.state).r[0] == 42);
        if (id == SATURN_BIOS_JP_100 || id == SATURN_BIOS_JP_101) {
            CHECK(saturn_hle_service_at(&s, 0x00002806) && saturn_hle_service_at(&s, 0x00002898) &&
                  saturn_hle_service_at(&s, 0x00001c40) && saturn_hle_service_at(&s, 0x00002924) &&
                  saturn_hle_service_at(&s, 0x000026a8) && saturn_hle_service_at(&s, 0x0000284a) &&
                  saturn_hle_service_at(&s, 0x00001da0));
            CHECK(call(&s, 0x00002806, 0, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 0);
        }
    }
    // Disc area selection: J -> JP, E -> EU, U -> US.
    static const struct { char zone; SaturnBiosProfile id; } areas[] = {
        {'J', SATURN_BIOS_JP_100}, {'E', SATURN_BIOS_EU_100}, {'U', SATURN_BIOS_US_100A},
    };
    for (unsigned i = 0; i < sizeof areas / sizeof areas[0]; i++) {
        make_disc(disc);
        memset(disc + 0x40, 0, 16); disc[0x40] = (uint8_t)areas[i].zone;
        SaturnImage image;
        memset(&image, 0, sizeof image);
        image.sector_size = 2048; image.disc = disc; image.disc_size = sizeof disc;
        int warning = 0;
        CHECK(saturn_hle_select_profile(&image, NULL, NULL, &warning) == areas[i].id && !warning);
    }
}

static void test_boot_services(void)
{
    static uint8_t disc[24 * 2048];
    make_disc(disc);
    SaturnImage image;
    memset(&image, 0, sizeof image);
    image.entry = SATURN_IP_ENTRY;
    image.stack = 0x06002000;
    image.sector_size = 2048;
    image.sector_header = 0;
    image.disc = disc;
    image.disc_size = sizeof disc;
    CHECK(saturn_hle_select_profile(&image, NULL, NULL, NULL) == SATURN_BIOS_US_100A);

    static Saturn s;
    saturn_reset(&s, image.entry, image.stack);
    CHECK(saturn_hle_boot(&s, &image, SATURN_BIOS_US_100A));
    CHECK(s.bios == NULL && saturn_hle_valid_state(&s));
    CHECK(g32(&s, 0x06002000) == 0x53454741u);         // "SEGA" copied from disc lba 0
    CHECK((saturn_peek(&s, 0x06000c00) << 24 | saturn_peek(&s, 0x06000c01) << 16 |
           saturn_peek(&s, 0x06000c02) << 8 | saturn_peek(&s, 0x06000c03)) == 0x53454741u);
    CHECK(g32(&s, 0x06004000) == 0xe05a000bu);          // first ISO root file loaded
    CHECK(DP_SAT_CPU_M(&s.state).pc == 0x06002e00 && DP_SAT_CPU_M(&s.state).vbr == 0x06000000 && DP_SAT_CPU_M(&s.state).sr == 0);
    CHECK(DP_SAT_CPU_M(&s.state).r[15] == 0x06002000);
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 0 && saturn_step(&s) && DP_SAT_CPU_M(&s.state).r[0] == 42);
    CHECK(saturn_hle_inventory_gaps(&s) == 0);
    // Generated sound-driver hand-off: valid 68000 vectors, program-area loop,
    // system interface table and active sound CPU.
    CHECK(s.state.snd.on && s.state.snd.pc == 0x1000);
    CHECK(g32(&s, 0x05a00000u) == 0x0000a000u && g32(&s, 0x05a00004u) == 0x00001000u);
    CHECK(saturn_peek(&s, 0x05a01000) == 0x4d && saturn_peek(&s, 0x05a01001) == 0xf9);
    CHECK(saturn_peek(&s, 0x05a00412) == 0 && saturn_peek(&s, 0x05a00413) == 0 &&
          saturn_peek(&s, 0x05a00414) == 0x04 && saturn_peek(&s, 0x05a00415) == 0x80);
    CHECK(g32(&s, 0x05a00440u) == 0x00001000u && g32(&s, 0x05a00444u) == 0x00005000u &&
          g32(&s, 0x05a00450u) == 0x00006000u && g32(&s, 0x05a00454u) == 0x00004000u);

    // Generated work-area pointers and stub words.
    CHECK(g32(&s, 0x06000310) == 0x06000784u);
    CHECK(g32(&s, 0x06000328) == 0x000004c8u && g32(&s, 0x0600032c) == 0x00001800u);
    // Values observed on a real US 1.00a run over the synthetic disc.
    CHECK(g32(&s, 0x06000240) == 0x32524459u && g32(&s, 0x06000248) == 0x00002000u);
    CHECK(g32(&s, 0x06000254) == 0x00001a18u && g32(&s, 0x06000260) == 0x06000d00u);
    CHECK(g32(&s, 0x06000290) == 3 && g32(&s, 0x06000338) == 0x0600083cu && g32(&s, 0x0600033c) == 0x0600083cu);
    CHECK(!memcmp(s.state.wram + SATURN_WRAM_SIZE + 0x3c0,
                  "COPYRIGHT(C) SEGA ENTERPRISES,LTD. 1994 ALL RIGHTS RESERVED     ", 64));
    // Complete published work-area pointer table observed on the real US 1.00a BIOS.
    static const struct { uint16_t off; uint32_t value; } observed[] = {
        {0x234,0x000002ac},{0x238,0x000002bc},{0x23c,0x00000350},
        {0x250,0x06000646},{0x254,0x00001a18},{0x258,0x0600083c},{0x25c,0x0600083c},
        {0x268,0x00001a18},{0x26c,0x0000186c},{0x270,0x000030dc},{0x274,0x00003174},
        {0x280,0x06000810},{0x284,0x00001c90},{0x288,0x000018a8},{0x28c,0x00001874},
        {0x290,0x00000003},{0x298,0x000031f4},{0x29c,0x00001904},
        {0x2c8,0x00001a3c},{0x2cc,0x00001912},{0x2d0,0x00002f48},{0x2d4,0x000018fe},
        {0x2d8,0x00003126},{0x2dc,0x00002650},
        {0x300,0x06000794},{0x304,0x0600077c},{0x308,0x0600083c},{0x30c,0x0600083c},
        {0x310,0x06000784},{0x314,0x06000774},{0x318,0x0600083c},{0x31c,0x0600083c},
        {0x320,0x060006b0},{0x328,0x000004c8},{0x32c,0x00001800},
        {0x330,0x060007f0},{0x334,0x060007fe},{0x338,0x0600083c},{0x33c,0x0600083c},
        {0x340,0x060007b0},{0x344,0x060007c0},{0x34c,0x06000664},
        {0x358,0x0007d600},{0x35c,0x0007d660},
    };
    for (unsigned i = 0; i < sizeof observed / sizeof observed[0]; i++)
        if (g32(&s, 0x06000000u + observed[i].off) != observed[i].value) {
            printf("published slot %03x: got %08x want %08x\n", observed[i].off,
                   g32(&s, 0x06000000u + observed[i].off), observed[i].value);
            fails++;
        }
    CHECK(g32(&s, 0x00000600 + 0x4b * 4) == 0x0600087cu);
    CHECK(saturn_peek(&s, 0x00000600 + 0x4b * 4) == 0x06 && saturn_peek(&s, 0x00000601) == 0x00);
    CHECK(saturn_peek(&s, 0x06000840) == 0x2f && saturn_peek(&s, 0x06000841) == 0x06);
    CHECK(saturn_peek(&s, 0x0600094a) == 0x00 && saturn_peek(&s, 0x0600094b) == 0x2b); // rte
    CHECK(saturn_peek(&s, 0x0600094e) == 0xe0 && saturn_peek(&s, 0x06000950) == 0x40);
    // Virtual ROM public table and default vectors.
    CHECK(saturn_peek(&s, 0x000005d8) == 0x00 && saturn_peek(&s, 0x000005d9) == 0x00 &&
          saturn_peek(&s, 0x000005da) == 0x03 && saturn_peek(&s, 0x000005db) == 0x60);
    CHECK(saturn_peek(&s, 0x00000600 + 0x4b * 4) == 0x06);
    CHECK(saturn_peek(&s, 0x00000804) == 0);

    // SYS_GETUINT / SYS_SETUINT use the SCU handler table at $06000900+vector*4.
    CHECK(call(&s, 0x06000794, 64, 0, 0) && g32(&s, 0x06000a00) == 0x0600083cu);
    CHECK(call(&s, 0x06000794, 64, 0x06007020, 0) && g32(&s, 0x06000a00) == 0x06007020u);
    CHECK(call(&s, 0x0600077c, 64, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 0x06007020u);
    // SYS_GETSINT / SYS_SETSINT use the current VBR table; $100 selects the slave table from the master.
    p32(&s, 0x06000100, 0x06007000);
    CHECK(call(&s, 0x06000774, 64, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 0x06007000);
    CHECK(call(&s, 0x06000784, 0x4b, 0, 0) && g32(&s, 0x0600012c) == 0x0600087c);
    CHECK(call(&s, 0x06000784, 70, 0x06007010, 0) && g32(&s, 0x06000118) == 0x06007010);
    CHECK(call(&s, 0x06000784, 0x100 + 64, 0, 0) && g32(&s, 0x06000500) == 0x06000840u);
    CHECK(call(&s, 0x06000774, 0x100 + 64, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 0x06000840u);
    CHECK(call(&s, 0x06000784, 0x100 + 64, 0x06007100, 0) && g32(&s, 0x06000500) == 0x06007100);
    CHECK(call(&s, 0x06000784, 0x100 + 64, 0, 0) && g32(&s, 0x06000500) == 0x06000840u);

    // SYS_TASSEM / SYS_CLRSEM.
    CHECK(call(&s, 0x060007fe, 0x20, 0, 0) && saturn_peek(&s, 0x06000b20) == 0);
    CHECK(call(&s, 0x060007f0, 0x20, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 1 && saturn_peek(&s, 0x06000b20) == 0x80);
    CHECK(call(&s, 0x060007f0, 0x20, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 0);
    CHECK(call(&s, 0x060007fe, 0x20, 0, 0) && saturn_peek(&s, 0x06000b20) == 0);

    // SYS_SETSCUIM / SYS_CHGSCUIM / SYS_GETSCUIM: shadow, IMS, IST and AIACK.
    p32(&s, 0x06000348, 0xffffffff);
    p32(&s, 0x25fe00a4, 0xffffffff);
    p32(&s, 0x25fe00a8, 0);
    CHECK(call(&s, 0x060007c0, 0xffffff00u, 0x12, 0));
    CHECK(g32(&s, 0x06000348) == 0xffffff12u && g32(&s, 0x25fe00a0) == 0xffffff12u);
    CHECK(g32(&s, 0x25fe00a4) == 0xffffff12u && g32(&s, 0x25fe00a8) == 0);
    CHECK(call(&s, 0x060007a8, 0, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 0xffffff12u);
    CHECK(call(&s, 0x060007b0, 0x00007fffu, 0, 0) && g32(&s, 0x06000348) == 0x00007fffu);
    CHECK(g32(&s, 0x25fe00a4) == 0x00007f12u && g32(&s, 0x25fe00a8) == 1);
    p32(&s, 0x06000348, 0xffffffff);
    CHECK(call(&s, 0x060007c0, 0x0000ffffu, 0x00000000u, 0));
    CHECK(g32(&s, 0x06000348) == 0x0000ffffu && g32(&s, 0x25fe00a4) == 0x00007f12u);
    {
        /* the service restores the caller's SR while serialising the writes */
        SaturnCpu *c = &DP_SAT_CPU_M(&s.state);
        c->pc = 0x060007b0; c->pr = 0x06008000; c->r[4] = 0xffffff00u; c->sr = 0x00000010u;
        CHECK(saturn_step(&s) && c->pc == c->pr && c->sr == 0x00000010u);
    }

    // Fill/copy helpers (R4=dst, R5=count/val, R6=val/count).
    CHECK(call(&s, 0x000002ac, 0x06005000, 16, 0x5a));
    for (unsigned i = 0; i < 16; i++) CHECK(saturn_peek(&s, 0x06005000 + i) == 0x5a);
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == 0x06005010u);
    CHECK(call(&s, 0x000002bc, 0x06005100, 0x06005000, 16));
    for (unsigned i = 0; i < 16; i++) CHECK(saturn_peek(&s, 0x06005100 + i) == 0x5a);
    CHECK(call(&s, 0x000002bc, 0x06005100, 0x00000001, 16) && DP_SAT_CPU_M(&s.state).r[0] == 0); // rejected pointer

    // CHGUIPR copies 32 words into the mask table; IST clear clears SCU IST and work slot.
    for (unsigned i = 0; i < 32; i++) p32(&s, 0x06006000 + i * 4, i * 0x101u);
    CHECK(call(&s, 0x06000810, 0x06006000, 0, 0));
    for (unsigned i = 0; i < 32; i++) CHECK(g32(&s, 0x06000a80 + i * 4) == i * 0x101u);
    p32(&s, 0x25fe00a4, 0xffffffffu);
    p32(&s, 0x06000664, 0xdeadbeefu);
    CHECK(call(&s, 0x00000350, 0, 0, 0) && g32(&s, 0x06000664) == 0 && g32(&s, 0x25fe00a4) == 0);

    // CHGSYSCK + GETSYSCK.
    CHECK(g32(&s, 0x06000328) == 0x000004c8u);
    CHECK(call(&s, g32(&s, 0x06000328), 1, 0, 0) && g32(&s, 0x06000324) == 1 && !s.state.slave_on);
    CHECK(call(&s, g32(&s, 0x06000328), 0, 0, 0) && g32(&s, 0x06000324) == 0);
    CHECK(call(&s, 0x00000354, 0, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 0);

    // CHKMPEG: absent by default; present when the profile/environment declares it.
    CHECK(call(&s, 0x00003174, 0, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == (uint32_t)-31);
    setenv("DEEPEEL_HLE_MPEG", "1", 1);
    saturn_reset(&s, image.entry, image.stack);
    CHECK(saturn_hle_boot(&s, &image, SATURN_BIOS_US_100A));
    CHECK(call(&s, 0x00003174, 0, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 0);
    setenv("DEEPEEL_HLE_MPEG", "0", 1);

    // Public ROM table/helper entries are all dispatched services, never BAD_FETCH.
    for (unsigned off = 0x234; off <= 0x35c; off += 4) {
        const uint32_t pc = g32(&s, 0x06000000 + off);
        if (pc >= 0x80000 || !pc) continue;
        if (!saturn_hle_service_at(&s, pc) && !saturn_hle_rom_read_byte(&s, pc, NULL)) {
            // data pointers are allowed; only published helper entries should resolve
            if (pc == 0x1000 || pc == 0x2000 || pc == 0x3 || pc == 0x0007d660u) continue;
            printf("unresolved published slot %03x -> %08x\n", off, pc);
            fails++;
        }
    }

    // LZSS uncompressed body and a literal-only compressed body.
    uint8_t body[] = { 0x00, 0x11, 'a', 'b', 'c', 'd' }; // header 1<<4 /5? use 4 bytes: size=(header>>4)
    body[0] = 0x00; body[1] = 0x40; // size 4, flag 0
    for (unsigned i = 0; i < 4; i++) saturn_poke(&s, 0x06007000 + i, body[i]);
    p32(&s, 0x06007010, 0x06007100);
    CHECK(call(&s, 0x00000370, 0x06007000, 0x06007010, 0x100));
    CHECK(g32(&s, 0x06007010) == 0x06007104u && saturn_peek(&s, 0x06007101) == 'b');
    uint8_t comp[] = { 0x00, 0x01, 0x00, 'Z' }; // header 1 (compressed), flags=0, token pair backref? use literal flags=1
    // Flags=1, then literal 'Z'; stream ends when cap=1 reached.
    comp[2] = 0x01; comp[3] = 'Z';
    for (unsigned i = 0; i < 4; i++) saturn_poke(&s, 0x06007020 + i, comp[i]);
    p32(&s, 0x06007030, 0x06007200);
    CHECK(call(&s, 0x00000370, 0x06007020, 0x06007030, 1));
    CHECK(g32(&s, 0x06007030) == 0x06007201u && saturn_peek(&s, 0x06007200) == 'Z');

    s.state.smem[3] = 0x12;
    s.state.smpc_rtc[5] = 0x42; s.state.smpc_rtc[6] = 0x31;
    p16(&s, 0x05f80000, 0x8000); p16(&s, 0x05f80020, 0x0004); p16(&s, 0x05d00000, 0x0003);
    // Sound helpers: returns observed on the real US 1.00a BIOS.
    memset(s.state.sound + 0xa000, 0, 0x1000);
    {   /* documented area-map unit 0 (tone) + unit 1 (sequence), end codes */
        uint8_t *m = s.state.sound + 0xa000;
        m[0] = 0x00; m[1] = 0x01; m[4] = 0x80; m[6] = 0x80;          /* tone 0 @010000/08000 loaded */
        m[8] = 0x10; m[9] = 0x01; m[10] = 0x80; m[12] = 0x80; m[14] = 0x40; /* sequence 0 */
        m[16] = 0xff; m[17] = 0xff;
    }
    // Sound driver command interface (published Sound Driver System
    // Interface): 8 blocks at $700, status at $780, timing flag at $4A0.
    for (unsigned i = 0; i < 0x100; i++) s.state.sound[0x700 + i] = 0;
    for (unsigned i = 0; i < 0x20; i++) s.state.sound[0x780 + i] = 0;
    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 3;  // sequence start, voice 3
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x700] == 0 && s.state.sound[0x786] == 1 && s.state.sound[0x787] == 0);
    s.state.sound[0x710] = 0x03; s.state.sound[0x712] = 3;  // pause
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x710] == 0 && s.state.sound[0x786] == 4);
    s.state.sound[0x720] = 0x04; s.state.sound[0x722] = 3;  // continue
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x720] == 0 && s.state.sound[0x786] == 1);
    s.state.sound[0x730] = 0x02; s.state.sound[0x732] = 3;  // stop
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x730] == 0 && s.state.sound[0x786] == 0);
    // CD-DA level/pan update SCSP slots 16/17 ($17 register: EFSDL[7:5],
    // EFPAN[4:0]); total volume updates the master level register.
    s.state.sound[0x740] = 0x80; s.state.sound[0x742] = 0xe0; s.state.sound[0x743] = 0xc0;
    s.state.sound[0x750] = 0x81; s.state.sound[0x752] = 31; s.state.sound[0x753] = 15;
    s.state.sound[0x760] = 0x82; s.state.sound[0x762] = 9;
    s.state.sound[0x770] = 0x89; s.state.sound[0x772] = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x740] == 0 && s.state.sound[0x750] == 0 && s.state.sound[0x760] == 0 && s.state.sound[0x770] == 0);
    CHECK(s.state.scsp[0x217] == 0xffu && s.state.scsp[0x237] == 0xcfu);
    CHECK((s.state.scsp[0x401] & 15u) == 9u);
    CHECK(s.state.sound[0x418] == 0x80 && s.state.sound[0x419] == 0x00);
    // Timing-flag handshake executes blocks in order and clears the flag.
    s.state.sound[0x700] = 0x08; s.state.sound[0x702] = 0;  // map change -> area map 0
    s.state.sound[0x710] = 0x01; s.state.sound[0x712] = 0;  // sequence start voice 0
    s.state.sound[0x4a0] = 0x80; s.state.sound[0x4a1] = 0x80;
    saturn_devices_tick(&s, 100000);
    CHECK(s.state.sound[0x4a0] == 0 && s.state.sound[0x700] == 0 && s.state.sound[0x710] == 0);
    CHECK(s.state.sound[0x780] == 1 && s.state.sound[0x500] == 0x00 &&
          s.state.sound[0x501] == 0x01 && s.state.sound[0x504] == 0x80 &&
          s.state.sound[0x508] == 0x10 && s.state.sound[0x510] == 0xff);
    // SNDOFF stops command service; SNDON resumes it with the generated loop.
    saturn_snd_command(&s, 0);
    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 1;
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x700] == 0x01);
    saturn_snd_command(&s, 1);
    CHECK(s.state.snd.on && s.state.snd.pc == 0x1000);
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x700] == 0 && s.state.sound[0x782] == 1);
    saturn_snd_command(&s, 0);
    // Reset handler table, video/audio helper, public tables.
    CHECK(call(&s, 0x0600082c, 0, 0, 0) && g32(&s, 0x06000a00) == 0x0600083c && g32(&s, 0x06000a7c) == 0x0600083c);
    p32(&s, 0x05f80000, 0x80000000u);
    CHECK(g32(&s, 0x05f80000) >> 16 == 0x8000u);
    CHECK(call(&s, 0x00000360, 0, 0, 0) && g32(&s, 0x05f80000) >> 16 == 0x8000u && DP_SAT_CPU_M(&s.state).r[15] == 0x06001ffcu);   // the processor only
    // Licence font (8 x 16, two cells a character) and notice: what the security code of a disc calls.
    CHECK(call(&s, 0x00000364, 0, 0, 0));
    unsigned ink = 0;
    for (unsigned i = 0; i < 64; i++) ink += saturn_peek(&s, 0x05e00000 + 'A' * 64 + i) != 0;
    CHECK(ink > 8);
    for (unsigned i = 0; i < 32; i++) saturn_poke(&s, 0x06007300 + i, (uint8_t)('A' + i % 26));
    saturn_poke(&s, 0x06007330, 'Z'); saturn_poke(&s, 0x06007331, 0);
    CHECK(call(&s, 0x00000368, 0x06007300, 0x06007330, 0));
    CHECK(saturn_peek(&s, 0x05e06989) == 'A' * 2 && saturn_peek(&s, 0x05e06a09) == 'A' * 2 + 1 && saturn_peek(&s, 0x05e06b15) == 'Z' * 2);
    // Default VBlank handler clears SCU source 0/IST; NMI return clears the pending edge.
    p32(&s, 0x25fe00a4, 0xffffffff); DP_SAT_IRQ_PENDING_M(&s.state) = 1;
    CHECK(call(&s, 0x00001cf4, 0, 0, 0) && !(DP_SAT_IRQ_PENDING_M(&s.state) & 1u) && g32(&s, 0x25fe00a4) == 0xfffffffeu);
    s.state.master_nmi_pending = 1;
    CHECK(call(&s, 0x00000420, 0, 0, 0) && !s.state.master_nmi_pending);

    // BUP still answers without a BIOS image.
    CHECK(call(&s, 0x0007d600, 0x06010000, 0x06014000, 0x06016002));
    CHECK(g32(&s, 0x06000354) == 0x06014000u && g32(&s, 0x06016002) != 0);
    CHECK(call(&s, g32(&s, 0x06014008), 0, 0, 0) && DP_SAT_CPU_M(&s.state).r[0] == 0);
    SaturnHleStats st;
    saturn_hle_stats(&s, &st);
    CHECK(st.service_calls >= 5 && st.unknown_fetches == 0);
    // SYS_EXECDMP ($186C, vector $0600026C) and $1A18 never return: the shell idles, and the disc
    // starts again at the next frame.
    CHECK(!saturn_hle_shell_entered(&s));
    DP_SAT_CPU_M(&s.state).pc = 0x0000186cu; DP_SAT_CPU_M(&s.state).pr = 0x06008000u;
    CHECK(saturn_step(&s) && DP_SAT_CPU_M(&s.state).pc == 0x06000646u && saturn_hle_shell_entered(&s));
}

// The disc services drive the CD block and answer what the console answers (US and JP images, measured on two discs).
static void test_disc_services(void)
{
    static uint8_t disc[24 * 2048];
    static Saturn s;
    make_disc(disc);
    SaturnImage image;
    memset(&image, 0, sizeof image);
    image.entry = SATURN_IP_ENTRY; image.stack = 0x06002000;
    image.sector_size = 2048; image.disc = disc; image.disc_size = sizeof disc;
    for (unsigned jp = 0; jp < 2; jp++) {
        const uint32_t ready = 0x1874, ip_start = 0x1904, ip_poll = 0x1912, ip_check = 0x1a3c;
        const uint32_t file = jp ? 0x26a8 : 0x2f48, auth = jp ? 0x2806 : 0x30dc, auth_wait = jp ? 0x284a : 0x3126;
        const uint32_t reset = jp ? 0x1da0 : 0x2650, load = jp ? 0x1c40 : 0x1c90, card = jp ? 0x2924 : 0x31f4;
        saturn_reset(&s, image.entry, image.stack);
        CHECK(saturn_hle_boot(&s, &image, jp ? SATURN_BIOS_JP_100 : SATURN_BIOS_US_100A));
        CHECK(disc_call(&s, reset, 0, 0, 0) == 0 && s.state.cdb.fad == 150);
        CHECK(disc_call(&s, auth, 0, 0, 0) == 0);
        int32_t r = 0;
        const uint64_t known = s.state.frame + 60;
        while (!r && s.state.frame < known) r = disc_call(&s, auth, 0xffffffffu, 0, 0);
        CHECK(r == 1);
        CHECK(disc_call(&s, auth_wait, 0, 0, 0) == 0);
        // the first file of the directory, by its number of bytes, at the next multiple of four
        CHECK(disc_call(&s, file, 0, 0, 0) == 0);
        CHECK(disc_call(&s, file, 0x06010001, 0, 0) == 64 && g32(&s, 0x06010004) == 0xe05a000bu);
        if (!jp) CHECK(disc_call(&s, file, 0x25e00000, 0, 0) == -79);
        // the system area: nothing yet, then its size; checked against the area of the console
        CHECK(disc_call(&s, ip_start, 0, 0, 0) == 0);
        r = disc_call(&s, ip_poll, 0, 0, 0);
        CHECK(r == 0);
        const uint64_t until = s.state.frame + 120;
        while (!r && s.state.frame < until) r = disc_call(&s, ip_poll, 0, 0, 0);
        CHECK(r == 0x8000);
        CHECK(disc_call(&s, ip_check, 0, 0, 0x800) == -1);
        CHECK(disc_call(&s, ip_check, 0, 0, 0x8000) == 0 && g32(&s, 0x06000254) == 0x06002100u && g32(&s, 0x060002b0) == 0x06004000u);
        saturn_poke(&s, 0x06002040, 'E'); saturn_poke(&s, 0x06002041, 'E'); saturn_poke(&s, 0x06002042, 'E');
        CHECK(disc_call(&s, ip_check, 0, 0, 0x8000) == -8);
        CHECK(disc_call(&s, ip_start, 0, 0, 0) == 0);
        for (r = 1; r == 1 && s.state.frame < until + 120;) r = disc_call(&s, ready, 0, 0, 0);
        CHECK(r == 0);
        // the first file where the system area wants it
        p32(&s, 0x06004000, 0);
        CHECK(disc_call(&s, file, 0, 0, 0) == 0 && disc_call(&s, load, 0, 0, 0) == 0 && g32(&s, 0x06004000) == 0xe05a000bu);
        CHECK(disc_call(&s, card, 0, 2, 0x06010000) == -92);
    }
}

static void test_sound_synth(void)
{
    static uint8_t disc[24 * 2048];
    make_disc(disc);
    SaturnImage image;
    memset(&image, 0, sizeof image);
    image.entry = SATURN_IP_ENTRY;
    image.stack = 0x06002000;
    image.sector_size = 2048;
    image.disc = disc;
    image.disc_size = sizeof disc;
    static Saturn s;
    saturn_reset(&s, image.entry, image.stack);
    CHECK(saturn_hle_boot(&s, &image, SATURN_BIOS_US_100A));
    s.audio = synth_audio;
    s.user = NULL;
    saturn_snd_command(&s, 1);
    memset(s.state.scsp, 0, 0x400);
    s.state.scsp[0x401] = 0x0f;
    memset(s.state.sound + 0x700, 0, 0x100);
    memset(s.state.sound + 0x780, 0, 0x20);

    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 0;   /* sequence start voice 0 */
    saturn_devices_tick(&s, 10000);
    synth_nonzero = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(synth_nonzero > 0);
    CHECK((s.state.snd.slot_on & 1u) && (s.state.scsp[0] & 0x08u) && !(s.state.scsp[0] & 1u) &&
          s.state.scsp[0x16] == 0xe0 && s.state.scsp[2] == 0xb2 && s.state.scsp[3] == 0x00 &&
          s.state.sound[0x780] == 1);

    s.state.sound[0x700] = 0x0d;   /* ST-166 SOUND ALL OFF: every play voice stops */
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x780] == 0 && s.state.sound[0x700] == 0);
    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 0;
    saturn_devices_tick(&s, 10000);

    memset(s.state.sound + 0x700, 0, 0x80);
    s.state.sound[0x700] = 0x05; s.state.sound[0x702] = 0; s.state.sound[0x703] = 0;   /* voice volume 0 */
    saturn_devices_tick(&s, 10000);
    synth_nonzero = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(synth_nonzero == 0 && (s.state.scsp[0x16] >> 5) == 0 && s.state.sound[0xb120] == 0);

    s.state.sound[0x700] = 0x05; s.state.sound[0x702] = 0; s.state.sound[0x703] = 112;
    saturn_devices_tick(&s, 10000);
    synth_nonzero = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(synth_nonzero > 0 && (s.state.scsp[0x16] >> 5) == 7 && s.state.sound[0xb120] == 112);

    /* 0E pan: 15 pans right, 31 pans left, 0 recentres; mixer 87 bit0 swaps. */
    s.state.sound[0x700] = 0x0e; s.state.sound[0x702] = 0; s.state.sound[0x703] = 15;
    saturn_devices_tick(&s, 10000);
    synth_abs_l = synth_abs_r = 0; saturn_devices_tick(&s, 10000);
    CHECK(synth_abs_l == 0 && synth_abs_r > 0 && (s.state.scsp[0x16] & 0x10u) == 0 &&
          (s.state.scsp[0x16] & 0x0fu) == 15 && s.state.sound[0xb148] == 15);
    s.state.sound[0x700] = 0x0e; s.state.sound[0x702] = 0; s.state.sound[0x703] = 31;
    saturn_devices_tick(&s, 10000);
    synth_abs_l = synth_abs_r = 0; saturn_devices_tick(&s, 10000);
    CHECK(synth_abs_l > 0 && synth_abs_r == 0 && (s.state.scsp[0x16] & 0x1fu) == 0x1fu);
    s.state.sound[0x700] = 0x0e; s.state.sound[0x702] = 0; s.state.sound[0x703] = 0;
    saturn_devices_tick(&s, 10000);
    synth_abs_l = synth_abs_r = 0; saturn_devices_tick(&s, 10000);
    CHECK(synth_abs_l > 0 && synth_abs_l == synth_abs_r && (s.state.scsp[0x16] & 0x1fu) == 0);
    s.state.sound[0x700] = 0x0e; s.state.sound[0x702] = 0; s.state.sound[0x703] = 15;
    s.state.sound[0x710] = 0x87; s.state.sound[0x712] = 1;
    saturn_devices_tick(&s, 10000);
    synth_abs_l = synth_abs_r = 0; saturn_devices_tick(&s, 10000);
    CHECK(synth_abs_l > 0 && synth_abs_r == 0 && s.state.sound[0xb150] == 1 &&
          (s.state.scsp[0x16] & 0x10u) != 0);
    s.state.sound[0x700] = 0x87; s.state.sound[0x702] = 0;
    s.state.sound[0x710] = 0x0e; s.state.sound[0x712] = 0; s.state.sound[0x713] = 0;
    saturn_devices_tick(&s, 10000);

    /* 83 effect bank selects another generated waveform (start address moves). */
    s.state.sound[0x700] = 0x83; s.state.sound[0x702] = 1;
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0xb151] == 1 && s.state.scsp[2] == 0xb2 && s.state.scsp[3] == 0x40);
    s.state.sound[0x700] = 0x83; s.state.sound[0x702] = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.scsp[3] == 0x00);

    /* 88 trims the voice send level; restore afterwards. */
    s.state.sound[0x700] = 0x88; s.state.sound[0x702] = 3;
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0xb152] == 3 && (s.state.scsp[0x16] >> 5) == 4);
    s.state.sound[0x700] = 0x88; s.state.sound[0x702] = 0;
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.scsp[0x16] >> 5) == 7);

    s.state.sound[0x700] = 0x82; s.state.sound[0x702] = 0;   /* master volume 0 */
    saturn_devices_tick(&s, 10000);
    synth_nonzero = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(synth_nonzero == 0 && (s.state.scsp[0x401] & 15u) == 0);
    s.state.sound[0x700] = 0x82; s.state.sound[0x702] = 15;
    saturn_devices_tick(&s, 10000);
    synth_nonzero = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(synth_nonzero > 0 && (s.state.scsp[0x401] & 15u) == 15);

    s.state.sound[0x700] = 0x03; s.state.sound[0x702] = 0;   /* pause voice 0 */
    saturn_devices_tick(&s, 10000);
    synth_nonzero = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(!(s.state.snd.slot_on & 1u) && synth_nonzero == 0 && s.state.sound[0x780] == 4);
    s.state.sound[0x700] = 0x04; s.state.sound[0x702] = 0;   /* continue voice 0 */
    saturn_devices_tick(&s, 10000);
    synth_nonzero = 0;
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.snd.slot_on & 1u) && synth_nonzero > 0);

    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 1;   /* start voice 1 too */
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.snd.slot_on & 3u) == 3u);
    s.state.sound[0x700] = 0x02; s.state.sound[0x702] = 0;   /* stop voice 0 only */
    saturn_devices_tick(&s, 10000);
    CHECK(!(s.state.snd.slot_on & 1u) && (s.state.snd.slot_on & 2u));
    s.state.sound[0x700] = 0x06;                              /* stop all */
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.snd.slot_on & 0xffu) == 0);

    /* Sequence start P2 bank / P3 song / P4 priority reach the voice mailbox;
       the generated sequence bank table advances the note every 400k cycles. */
    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 2;
    s.state.sound[0x703] = 5; s.state.sound[0x704] = 17; s.state.sound[0x705] = 7;
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.snd.slot_on & 4u) && s.state.sound[0xb130] == 5 &&
          s.state.sound[0xb131] == 17 && s.state.sound[0xb132] == 7);
    CHECK(s.state.sound[0xc000 + (5u * 16u + 1u) * 4u] == 4);
    CHECK(s.state.scsp[2 * 0x20 + 0x10] == 1 && s.state.scsp[2 * 0x20 + 0x11] == 0x7f);
    saturn_devices_tick(&s, 500000);
    CHECK(s.state.scsp[2 * 0x20 + 0x10] == 2 && s.state.scsp[2 * 0x20 + 0x11] == 0x97);
    s.state.sound[0x700] = 0x06;
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.snd.slot_on & 0xffu) == 0);

    /* DSP delay effect (83 bit 3): after stopping the source the echo tail
       remains audible; disabling the effect returns immediate silence. */
    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 0;
    saturn_devices_tick(&s, 10000);
    s.state.sound[0x700] = 0x83; s.state.sound[0x702] = 8;
    saturn_devices_tick(&s, 10000);
    saturn_devices_tick(&s, 700000);
    s.state.sound[0x700] = 0x06;
    saturn_devices_tick(&s, 10000);
    synth_nonzero = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(synth_nonzero > 0);
    s.state.sound[0x700] = 0x83; s.state.sound[0x702] = 0;
    saturn_devices_tick(&s, 10000);
    synth_nonzero = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(synth_nonzero == 0);

    s.audio = NULL;
    saturn_snd_command(&s, 0);
}

static void test_area_map(void)
{
    static uint8_t disc[24 * 2048];
    make_disc(disc);
    SaturnImage image;
    memset(&image, 0, sizeof image);
    image.entry = SATURN_IP_ENTRY;
    image.stack = 0x06002000;
    image.sector_size = 2048;
    image.disc = disc;
    image.disc_size = sizeof disc;
    static Saturn s;
    saturn_reset(&s, image.entry, image.stack);
    CHECK(saturn_hle_boot(&s, &image, SATURN_BIOS_US_100A));
    uint8_t *m = s.state.sound + 0xa000;
    memset(m, 0, 0x1000);
    /* Area map 0: tone bank 0 + sequence bank 0. */
    m[0] = 0x00; m[1] = 0x01; m[4] = 0x80; m[6] = 0x80;
    m[8] = 0x10; m[9] = 0x01; m[10] = 0x80; m[12] = 0x80; m[14] = 0x40;
    m[16] = 0xff;
    /* Area map 1: sequence bank 2 + DSP program 3 (not loaded). */
    m[17] = 0x12; m[18] = 0x02; m[19] = 0x80; m[21] = 0x80; m[23] = 0x10;
    m[25] = 0x23; m[26] = 0x02; m[27] = 0x60; m[29] = 0x00; m[31] = 0x20;
    m[33] = 0xff; m[34] = 0xff;
    /* Synthetic sequence bank 2 at $28000, song 1 step 0 note byte = 5. */
    s.state.sound[0x28004] = 5;
    memset(s.state.sound + 0x700, 0, 0x100);
    memset(s.state.sound + 0x780, 0, 0x20);

    s.state.sound[0x700] = 0x08; s.state.sound[0x702] = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x500] == 0x00 && s.state.sound[0x501] == 0x01 &&
          s.state.sound[0x504] == 0x80 && s.state.sound[0x508] == 0x10 &&
          s.state.sound[0x50c] == 0x80 && s.state.sound[0x510] == 0xff &&
          s.state.sound[0x511] == 0x00);

    s.state.sound[0x700] = 0x08; s.state.sound[0x702] = 1;
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x500] == 0x12 && s.state.sound[0x501] == 0x02 &&
          s.state.sound[0x502] == 0x80 && s.state.sound[0x504] == 0x80 &&
          s.state.sound[0x506] == 0x10 && s.state.sound[0x508] == 0x23 &&
          s.state.sound[0x50a] == 0x60 && s.state.sound[0x50c] == 0x00 &&
          s.state.sound[0x50e] == 0x20 && s.state.sound[0x510] == 0xff);

    /* Real ST-066 sequence bank layout: count, 4-byte offsets, song header,
       tempo track then a regular track with Rest/Program/Note On/End. */
    {
        uint8_t *bank = s.state.sound + 0x18000;
        memset(bank, 0, 0x200);
        bank[0] = 0; bank[1] = 1;                         /* one song */
        bank[5] = 6;                                      /* offset 6 */
        uint8_t *song = bank + 6;
        song[0] = 0x01; song[1] = 0xe0;                   /* resolution 480 */
        song[2] = 2; song[3] = 0;                         /* tracks, flags */
        song[4] = 0x01; song[5] = 0x00;
        song[6] = 0x00; song[7] = 0x36;                   /* song bytes */
        song[8] = 0x00; song[9] = 0x0c;                   /* tempo track */
        song[10] = 0x00; song[11] = 0x14;                 /* regular track */
        static const uint8_t track[] = {
            0x95, 0x40, 0x01,                             /* pitch bend 64, step 1 */
            0x82, 0x02,                                   /* reserve next two events */
            0x42, 0x05,                                   /* reserved pitch bend 66, step 5 */
            0x50, 0x08,                                   /* reserved pitch bend 80, step 8 */
            0x81, 0x21,                                   /* rest 33 */
            0x92, 0x0d, 0x02,                             /* program 13, step 2 */
            0x00, 0x48, 0x48, 0x54, 0x25,                 /* note 72 vel 72 */
            0x00, 0x54, 0x55, 0x70, 0x10,                 /* note 84 vel 85 */
            0x00, 0x3c, 0x40, 0x50, 0x10,                 /* note 60 vel 64 (index 24) */
            0x83, 0x00, 0x18, 0x01,                       /* reference index 24: 1 event */
            0x8e,                                         /* end of track */
        };
        memcpy(song + 0x14, track, sizeof track);
    }
    s.state.sound[0x700] = 0x08; s.state.sound[0x702] = 0;
    saturn_devices_tick(&s, 10000);
    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 0;
    s.state.sound[0x703] = 0; s.state.sound[0x704] = 0;
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.snd.slot_on & 1u) && s.state.scsp[0x10] == 3 && s.state.scsp[0x11] == 0x40);
    saturn_devices_tick(&s, 500000);
    CHECK((s.state.snd.slot_on & 1u) && s.state.scsp[0x10] == 1 && s.state.scsp[0x11] == 0x20);
    saturn_devices_tick(&s, 500000);
    CHECK((s.state.snd.slot_on & 1u) && s.state.scsp[0x10] == 1 && s.state.scsp[0x11] == 0x60);
    saturn_devices_tick(&s, 500000);
    CHECK((s.state.snd.slot_on & 1u) && s.state.scsp[0x10] == 1 && s.state.scsp[0x11] == 0x60);
    s.state.sound[0x700] = 0x06;
    saturn_devices_tick(&s, 10000);

    /* Public SCSPBIN tone bank at map bank 0: two 18-byte mixers, a VL
       conversion, PEG/PLFO entries, voice/layer (including the SCSP direct
       level/pan register $16, base note and signed fine tune). */
    {
        uint8_t *t = s.state.sound + 0x10000;
        memset(t, 0, 0x200);
        t[0] = 0; t[1] = 0x0a;                            /* mixer offset */
        t[2] = 0; t[3] = 0x2e;                            /* VL offset (+36 = 2 mixers) */
        t[4] = 0; t[5] = 0x38;                            /* PEG offset (+10) */
        t[6] = 0; t[7] = 0x42;                            /* PLFO offset (+10) */
        t[8] = 0; t[9] = 0x46;                            /* voice 0 offset (+4) */
        t[0x0a] = 0x6e;                                   /* mixer 0 ch0: send 3 pan 14 */
        t[0x1c] = 0x51;                                   /* mixer 1 ch0: send 2 pan 17 */
        t[0x2e] = 0; t[0x2f] = 0x00; t[0x30] = 0x30;       /* VL: point0=0, level0=48 */
        t[0x31] = 0; t[0x32] = 0x40; t[0x33] = 0x30;       /* point1=64, level1=48 */
        t[0x34] = 0; t[0x35] = 0x7f; t[0x36] = 0x30;       /* point2=127, level2=48 */
        t[0x37] = 0;                                       /* slope3 */
        t[0x46] = 0; t[0x47] = 0; t[0x48] = 0; t[0x49] = 0; /* voice: 1 layer */
        uint8_t *layer = t + 0x4a;
        layer[0] = 0; layer[1] = 127;
        layer[3] = 0x20;                                   /* SCSP $01: loop mode, SA[19:16]=0 */
        layer[4] = 0x01; layer[5] = 0x00;                  /* SCSP $02/$03: SA $0100 in bank */
        layer[6] = 0x00; layer[7] = 0x00;                  /* LSA 0 */
        layer[8] = 0x00; layer[9] = 16;                    /* LEA 16 samples */
        for (unsigned i = 0; i < 32u; i += 2u) {
            t[0x100 + i] = 0x20; t[0x101 + i] = 0x00;      /* wave data in tone bank */
        }
        layer[24] = 0x8f;                                 /* SCSP $16: DISDL 4, DIPAN 15 */
        layer[25] = 65;                                   /* base note */
        layer[26] = 0xfc;                                 /* signed -4 */
        layer[29] = 0; layer[30] = 0; layer[31] = 0;      /* VL/PEG/PLFO 0 */
    }
    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 0;
    s.state.sound[0x703] = 0; s.state.sound[0x704] = 0;
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.snd.slot_on & 1u) && s.state.scsp[0x10] == 3 && s.state.scsp[0x11] == 0x64 &&
          s.state.scsp[0x16] == 0x6f && s.state.scsp[0x17] == 0x6e);
    CHECK(s.state.scsp[1] == 0x21 && s.state.scsp[2] == 0x01 && s.state.scsp[3] == 0x00 &&
          s.state.scsp[7] == 16);
    /* Nonzero PEG (levels 0x50 -> +16) and PLFO (depth 8) change the pitch;
       restoring zero entries returns the base pitch. */
    {
        uint8_t *t = s.state.sound + 0x10000;
        for (unsigned i = 0; i < 10u; i++) t[0x38 + i] = 0;
        t[0x39] = t[0x3b] = t[0x3d] = t[0x3f] = t[0x41] = 0x50;
        t[0x42] = 0; t[0x43] = 8; t[0x44] = 0; t[0x45] = 0x1f;
    }
    s.state.sound[0x700] = 0x87; s.state.sound[0x702] = 1;  /* select mixer 1 */
    saturn_devices_tick(&s, 10000);
    const unsigned mod_pitch = ((unsigned)(s.state.scsp[0x10] & 3u) << 8) | s.state.scsp[0x11];
    CHECK(s.state.scsp[0x17] == 0x51 && s.state.scsp[0x16] == 0x6f && mod_pitch != 0x364);
    memset(s.state.sound + 0x10000 + 0x38, 0, 14);
    s.state.sound[0x700] = 0x87; s.state.sound[0x702] = 0;
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.scsp[0x17] == 0x6e && s.state.scsp[0x16] == 0x6f &&
          s.state.scsp[0x10] == 3 && s.state.scsp[0x11] == 0x64);
    saturn_devices_tick(&s, 500000);
    CHECK((s.state.snd.slot_on & 1u) && s.state.scsp[0x10] == 1 && s.state.scsp[0x11] == 0x44);
    s.state.sound[0x700] = 0x06;
    saturn_devices_tick(&s, 10000);

    s.state.sound[0x700] = 0x08; s.state.sound[0x702] = 9;   /* absent area map */
    saturn_devices_tick(&s, 10000);
    CHECK(s.state.sound[0x500] == 0 && s.state.sound[0x510] == 0);

    s.state.sound[0x700] = 0x08; s.state.sound[0x702] = 1;
    saturn_devices_tick(&s, 10000);
    s.state.sound[0x700] = 0x01; s.state.sound[0x702] = 0;
    s.state.sound[0x703] = 2; s.state.sound[0x704] = 1;      /* bank 2 song 1 */
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.snd.slot_on & 1u) && s.state.scsp[0x10] == 0 && s.state.scsp[0x11] == 0xee);
    s.state.sound[0x700] = 0x06;
    saturn_devices_tick(&s, 10000);
    CHECK((s.state.snd.slot_on & 0xffu) == 0);
}

static uint32_t screen_hash(Saturn *s)
{
    static uint32_t pixels[SATURN_VDP_MAX_W * SATURN_VDP_MAX_H];
    unsigned w = 0, h = 0;
    if (saturn_render(s, pixels, &w, &h) < 0 || w != 320 || h != 224) return 0;
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < w * h; i++) {
        const uint32_t p = pixels[i];
        if (p & 0x00ffffffu) hash ^= p;
        hash *= 16777619u;
    }
    return hash;
}

static void test_full_boot(void)
{
    static uint8_t disc[24 * 2048];
    make_disc(disc);
    SaturnImage image;
    memset(&image, 0, sizeof image);
    image.entry = SATURN_IP_ENTRY;
    image.stack = 0x06002000;
    image.sector_size = 2048;
    image.disc = disc;
    image.disc_size = sizeof disc;

    static Saturn direct;
    saturn_reset(&direct, image.entry, image.stack);
    CHECK(saturn_hle_boot(&direct, &image, SATURN_BIOS_US_100A));
    const uint32_t entry_pc = DP_SAT_CPU_M(&direct.state).pc;
    const uint32_t entry_sp = DP_SAT_CPU_M(&direct.state).r[15];
    /* Bring the quick-boot machine to the same frame-boundary beam/image state. */
    saturn_devices_tick(&direct, saturn_frame_cycles(&direct));

    static Saturn s;
    saturn_reset(&s, image.entry, image.stack);
    CHECK(saturn_hle_boot_mode(&s, &image, SATURN_BIOS_US_100A, SATURN_HLE_BOOT_FULL));
    /* DSY-calibrated timeline (US 1.00a, RTC set): dark frames 1..104,
       intro 105..560, security 561..687, hand-off at 688. */
    CHECK(saturn_hle_valid_state(&s) && saturn_hle_boot_phase(&s) == SATURN_HLE_BOOT_PHASE_DARK);
    CHECK(DP_SAT_CPU_M(&s.state).pc == 0x06000646u && s.state.frame == 0);
    CHECK(s.state.vdp2_regs[0] == 0 && s.state.vdp2_regs[1] == 0);
    CHECK(screen_hash(&s) == 0);
    for (unsigned f = 1; f <= 104; f++) {
        saturn_devices_tick(&s, saturn_frame_cycles(&s));
        CHECK(saturn_hle_boot_phase(&s) == SATURN_HLE_BOOT_PHASE_DARK &&
              saturn_hle_boot_frame(&s) == f && DP_SAT_CPU_M(&s.state).pc == 0x06000646u &&
              screen_hash(&s) == 0);
    }
    saturn_devices_tick(&s, saturn_frame_cycles(&s));   /* frame 105: intro screen */
    CHECK(saturn_hle_boot_phase(&s) == SATURN_HLE_BOOT_PHASE_INTRO &&
          saturn_hle_boot_frame(&s) == 105 && DP_SAT_CPU_M(&s.state).pc == 0x06000646u);
    CHECK(s.state.vdp2_regs[0] == 0x80 && s.state.vdp2_regs[0x20] == 0 && s.state.vdp2_regs[0x21] == 1 &&
          s.state.vdp2_regs[0x28] == 0 && s.state.vdp2_regs[0x29] == 0x32);
    const uint32_t intro_hash = screen_hash(&s);
    CHECK(intro_hash != 0);
    for (unsigned f = 106; f <= 135; f++)
        saturn_devices_tick(&s, saturn_frame_cycles(&s));
    const uint32_t intro_scrolled = screen_hash(&s);
    CHECK(intro_scrolled != 0 && intro_scrolled != intro_hash);
    for (unsigned f = 136; f <= 560; f++)
        saturn_devices_tick(&s, saturn_frame_cycles(&s));
    CHECK(saturn_hle_boot_phase(&s) == SATURN_HLE_BOOT_PHASE_INTRO &&
          saturn_hle_boot_frame(&s) == 560);
    saturn_devices_tick(&s, saturn_frame_cycles(&s));   /* frame 561: security screen */
    CHECK(saturn_hle_boot_phase(&s) == SATURN_HLE_BOOT_PHASE_SECURITY &&
          saturn_hle_boot_frame(&s) == 561 && DP_SAT_CPU_M(&s.state).pc == 0x06000646u);
    const uint32_t security_hash = screen_hash(&s);
    CHECK(security_hash != 0 && security_hash != intro_scrolled);
    saturn_devices_tick(&s, saturn_frame_cycles(&s));   /* progress bar advances */
    const uint32_t security_progress = screen_hash(&s);
    CHECK(security_progress != 0 && security_progress != security_hash);
    for (unsigned f = 563; f <= 687; f++)
        saturn_devices_tick(&s, saturn_frame_cycles(&s));
    CHECK(saturn_hle_boot_phase(&s) == SATURN_HLE_BOOT_PHASE_SECURITY &&
          saturn_hle_boot_frame(&s) == 687);
    saturn_devices_tick(&s, saturn_frame_cycles(&s));   /* frame 688: hand-off */
    CHECK(saturn_hle_boot_phase(&s) == SATURN_HLE_BOOT_PHASE_NONE &&
          saturn_hle_boot_frame(&s) == 0);
    CHECK(DP_SAT_CPU_M(&s.state).pc == entry_pc && DP_SAT_CPU_M(&s.state).r[15] == entry_sp &&
          DP_SAT_CPU_M(&s.state).sr == 0 && DP_SAT_CPU_M(&s.state).vbr == DP_SAT_CPU_M(&direct.state).vbr);
    CHECK(!memcmp(s.state.vdp2_regs, direct.state.vdp2_regs, sizeof s.state.vdp2_regs));
    CHECK(!saturn_peek(&s, SATURN_VDP2) && !saturn_peek(&s, SATURN_VDP2 + 1));
    CHECK(saturn_step(&s) && DP_SAT_CPU_M(&s.state).r[0] == 42);
}

static void test_interrupt_stubs(void)
{
    static uint8_t disc[24 * 2048];
    make_disc(disc);
    SaturnImage image;
    memset(&image, 0, sizeof image);
    image.entry = SATURN_IP_ENTRY; image.stack = 0x06002000;
    image.sector_size = 2048; image.disc = disc; image.disc_size = sizeof disc;
    static Saturn s;
    saturn_reset(&s, image.entry, image.stack);
    CHECK(saturn_hle_boot(&s, &image, SATURN_BIOS_JP_100));
    CHECK(g32(&s, 0x06000208) == 0x44313934u);

    // Handler for vector 64 stores its R0 (the offset of its table entry, as on the console) at a fixed guest address.
    const uint32_t handler = 0x06005000;
    saturn_poke(&s, handler, 0xd1); saturn_poke(&s, handler + 1, 0x01); // mov.l @(1,pc),r1 -> literal at +8
    saturn_poke(&s, handler + 2, 0x21); saturn_poke(&s, handler + 3, 0x02); // mov.l r0,@r1
    put16((uint8_t *)s.state.wram + SATURN_WRAM_SIZE + 0x5000, 4, 0x000b); // rts
    put16((uint8_t *)s.state.wram + SATURN_WRAM_SIZE + 0x5000, 6, 0x0009); // nop
    p32(&s, handler + 8, 0x06008000u); // literal
    p32(&s, 0x06000a00, handler);
    const uint32_t old_pc = 0x06004000, old_r0 = 0x12345678u, old_r1 = 0x06008000u;
    p32(&s, 0x0607fff8, old_pc);      // exception stack: PC
    p32(&s, 0x0607fffc, 0x00000000);  // SR
    DP_SAT_CPU_M(&s.state).r[0] = old_r0;
    DP_SAT_CPU_M(&s.state).r[1] = old_r1;
    DP_SAT_CPU_M(&s.state).r[15] = 0x0607fff8u;
    DP_SAT_CPU_M(&s.state).sr = 0x00000000u;
    DP_SAT_CPU_M(&s.state).pc = 0x06000840u;
    for (unsigned i = 0; i < 256 && DP_SAT_CPU_M(&s.state).pc != old_pc; i++) {
        const int ok = saturn_step(&s);
        if (!ok) { printf("stub step %u pc=%08x stop=%d op=%04x sp=%08x\n", i, DP_SAT_CPU_M(&s.state).pc,
                         DP_SAT_CPU_M(&s.state).stop, saturn_peek(&s, DP_SAT_CPU_M(&s.state).pc) << 8 | saturn_peek(&s, DP_SAT_CPU_M(&s.state).pc + 1), DP_SAT_CPU_M(&s.state).r[15]); break; }
    }
    CHECK(DP_SAT_CPU_M(&s.state).pc == old_pc);
    CHECK(g32(&s, 0x06008000) == 64 * 4);
    CHECK(DP_SAT_CPU_M(&s.state).r[0] == old_r0 && DP_SAT_CPU_M(&s.state).r[1] == old_r1);
    CHECK(DP_SAT_CPU_M(&s.state).sr == 0);
}

int main(void)
{
    setenv("DEEPEEL_SAT_BUS_CACHE", "0", 1);
    test_profiles();
    test_all_profiles_boot();
    test_boot_services();
    test_full_boot();
    test_disc_services();
    test_sound_synth();
    test_area_map();
    test_interrupt_stubs();
    printf(fails ? "saturn_hle_services: FAIL (%d)\n" : "saturn_hle_services: ok\n", fails);
    return fails != 0;
}
