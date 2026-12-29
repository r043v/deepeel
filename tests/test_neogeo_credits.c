#include "neogeo_bios_hle.h"
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "failed: %s\n", #expr); return 1; } } while (0)

int main(void)
{
    static const uint8_t blank[0x20000] = {0};
    NgRom stub = {blank, sizeof blank};
    NgRoms roms = {.p = stub, .bios = stub, .m = stub};
    /* Exercise SYSTEM_RETURN through the parked menu. Seeding the repeat
     * counters directly in the timing test below bypasses this hand-off. */
    static const struct { const char *variant; unsigned repeat; } cases[] = {
        {"us-v2", 5}, {"euro", 6}
    };
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        NgMachine *menu = ng_create(&roms);
        CHECK(menu && ng_bios_hle_enable(menu, ng_bios_variant(cases[i].variant)));
        ng_bios_hle_wait_start(menu, 1);
        NgState *state = ng_state(menu);
        CHECK(ng_bios_hle_step(menu, 0xc00444, 0));
        /* the first return dispatches the menu initialisation on the guest CPU; the game coming back parks it,
         * without restarting the logo deadline */
        CHECK(ng_bios_hle_step(menu, 0xc00444, 0));
        state->frame += 242;
        CHECK(!ng_bios_hle_step(menu, 0xc1ff00, 0));
        ++state->frame;
        CHECK(ng_bios_hle_step(menu, 0xc1ff00, 0));
        CHECK(state->wram[0xFD99] == cases[i].repeat);
        CHECK(state->wram[0xFD9F] == cases[i].repeat);
        ng_destroy(menu);
    }
    NgMachine *m = ng_create(&roms);
    CHECK(m && ng_bios_hle_enable(m, ng_bios_variant("us-v2")));
    NgState *s = ng_state(m);
    NgMainState cpu;
    uint8_t *request = s->wram + 0xFDB0, *balance = s->sram + 0x34;
    s->wram[0xFD82] = 1;
    s->input.dips = 0xff;
    balance[0] = 0x10;
    balance[1] = 0x20;
    request[0] = 1;
    request[1] = 0x21;
    CHECK(ng_bios_hle_step(m, 0xc00450, 0));
    CHECK(request[0] == 1 && request[1] == 0);
    CHECK(ng_bios_hle_step(m, 0xc00456, 0));
    CHECK(balance[0] == 9 && balance[1] == 0x20);
    request[0] = 0x10;
    request[1] = 0x12;
    CHECK(ng_bios_hle_step(m, 0xc00456, 0));
    CHECK(balance[0] == 0 && balance[1] == 8);
    s->input.dips &= ~0x40;
    request[1] = 9;
    CHECK(ng_bios_hle_step(m, 0xc00450, 0));
    CHECK(request[1] == 9);
    CHECK(ng_bios_hle_step(m, 0xc00456, 0));
    CHECK(balance[1] == 8);
    /* Both Start buttons, but only P2 can pay. Return from the cartridge
     * callback with P2 accepted, preserving the partial coin counter. */
    s->input.dips = 0xff;
    s->input_vblank = s->input;
    s->input_vblank.starts = 5;
    s->wram[0xFD80] = 0x82;
    s->wram[0xFD81] = 2;
    s->wram[0xFDAF] = 1;
    s->sram[0x25] = 1;
    ng_bios_hle_set_a7(m, 0x10f200);
    s->wram[0xf202] = 0x12;
    s->wram[0xf203] = 0x34;
    CHECK(ng_bios_hle_step(m, 0xc0044a, 0));
    CHECK(s->wram[0xFDB4] == 2 && s->input.starts == 0);
    ng_main_state(m, &cpu);
    CHECK(cpu.pc == 0x128 && cpu.a[7] == 0x10f1f4);
    CHECK(ng_bios_hle_peek(m, cpu.a[7] + 8, 2) == 0xc1);
    CHECK(ng_bios_hle_peek(m, cpu.a[7] + 10, 2) == 0x16ae);
    ng_bios_hle_return(m);
    ng_main_state(m, &cpu);
    CHECK(cpu.pc == 0xc11752);
    CHECK(ng_bios_hle_step(m, cpu.pc, 0));
    ng_main_state(m, &cpu);
    CHECK(cpu.pc == 0x1234 && cpu.a[7] == 0x10f204);
    CHECK(s->wram[0xFD81] == 3 && balance[1] == 7 && s->sram[0x25] == 1);
    /* US v2 checks both remainders even without a new coin. */
    s->input_vblank.starts = 0;
    s->wram[0xFDAF] = 2;
    s->wram[0xFDBA] = 1;
    s->wram[0xFDBB] = 2;
    s->sram[0x3A] = 2;
    s->sram[0x3B] = 3;
    s->sram[0x3E] = 3;
    s->sram[0x3F] = 2;
    s->sram[0x24] = 5;
    s->sram[0x25] = 4;
    balance[0] = 0x95;
    balance[1] = 0x09;
    CHECK(ng_bios_hle_step(m, 0xc0044a, 0));
    CHECK(s->sram[0x24] == 1 && s->sram[0x25] == 1);
    CHECK(balance[0] == 0x99 && balance[1] == 0x11);
    ng_destroy(m);
    /* US v2 SYSTEM_IO with P2 active and held, both slots below threshold.
     * P2 repeats on the first call, P1 on the second, neither on the third. */
    m = ng_create(&roms);
    CHECK(m && ng_bios_hle_enable(m, ng_bios_variant("us-v2")));
    s = ng_state(m);
    s->input_vblank.dips = 0xff;
    s->input_vblank.p2 = 8;
    s->wram[0xFD80] = 0x82;
    s->wram[0xFD81] = 3;
    s->wram[0xFD82] = 0x80;
    s->wram[0xFD99] = 1;
    s->wram[0xFD9C] = 8;
    s->wram[0xFDAF] = 2;
    s->wram[0xFDB7] = s->wram[0xFDBB] = 1;
    s->sram[0x3A] = 1;
    s->sram[0x4C] = s->sram[0x5D] = 10;
    static const unsigned expected[] = {4018, 4000, 3988, 3970};
    ng_main_state(m, &cpu);
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t before = cpu.cycles;
        CHECK(ng_bios_hle_step(m, 0xc0044a, 0));
        ng_main_state(m, &cpu);
        CHECK(cpu.cycles - before == expected[i]);
    }
    /* A held coin crosses both the frame hook and SYSTEM_IO. */
    s->sram[0x3B] = 1;
    s->sram[0x34] = 0;
    s->input.coins = s->input_vblank.coins = 1;
    for (unsigned i = 0; i < 3; ++i) {
        ++s->frame;
        ng_bios_hle_frame(m);
        CHECK(ng_bios_hle_step(m, 0xc0044a, 0));
        CHECK(s->sram[0x34] == 1);
    }
    /* Without a callback the attract check returns inside SYSTEM_IO.
     * Only the nested return address is left below the caller frame. */
    ng_bios_hle_set_a7(m, 0x10f200);
    s->wram[0xf203] = 0x42;
    s->wram[0xfd82] = 0;
    s->wram[0xfdaf] = 0;
    s->wram[0xfee1] = 0;
    CHECK(ng_bios_hle_step(m, 0xc0044a, 0));
    ng_main_state(m, &cpu);
    CHECK(cpu.pc == 0x42 && cpu.a[7] == 0x10f204);
    CHECK(ng_bios_hle_peek(m, 0x10f1fc, 2) == 0xc1);
    CHECK(ng_bios_hle_peek(m, 0x10f1fe, 2) == 0x16b2);
    ng_destroy(m);
    return 0;
}
