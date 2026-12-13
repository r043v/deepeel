#include "neogeo_bios_hle.h"
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "failed: %s\n", #expr); return 1; } } while (0)

int main(void)
{
    static const uint8_t blank[0x20000] = {0};
    NgRom stub = {blank, sizeof blank};
    NgRoms roms = {.p = stub, .bios = stub, .m = stub};
    NgMachine *m = ng_create(&roms);
    CHECK(m && ng_bios_hle_enable(m, ng_bios_variant("us-v2")));
    NgState *s = ng_state(m);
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
    CHECK(ng_bios_hle_step(m, 0xc0044a, 0));
    CHECK(s->wram[0xFDB4] == 2 && s->input.starts == 0);
    CHECK(ng_bios_hle_step(m, 0xc11752, 0));
    CHECK(s->wram[0xFD81] == 3 && balance[1] == 7 && s->sram[0x25] == 1);
    ng_destroy(m);
    return 0;
}
