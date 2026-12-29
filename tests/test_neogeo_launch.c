#include "neogeo_bios_hle.h"
#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

/* Stop at the next service boundary without running any cartridge code. */
static int reach(NgMachine *m, unsigned start, unsigned end, unsigned count)
{
    NgMainState cpu;
    ng_set_pc(m, start);
    ng_main_state(m, &cpu);
    while (count--) {
        unsigned before = cpu.instructions;
        CHECK(ng_bios_hle_step(m, cpu.pc, 0));
        ng_main_state(m, &cpu);
        CHECK(cpu.instructions == before + 1);
    }
    CHECK(cpu.pc == end);
    return 0;
}

/* Cycle deltas between service boundaries from desync events --exec. */
static int timed(NgMachine *m, unsigned end, unsigned count, unsigned cycles)
{
    NgMainState before, after;
    ng_main_state(m, &before);
    CHECK(!reach(m, before.pc, end, count));
    ng_main_state(m, &after);
    CHECK(after.cycles - before.cycles == cycles);
    return 0;
}

int main(void)
{
    static uint8_t cart[0x20000];
    static const uint8_t blank[0x20000];
    NgRom stub = {blank, sizeof blank};
    NgRoms roms = {.p = {cart, sizeof cart}, .bios = stub, .m = stub};
    const unsigned handlers[] = {0xc11174, 0xc111a0, 0xc111ea};
    for (unsigned i = 0; i < 3; ++i) {
        cart[0x114] = i;
        NgMachine *m = ng_create(&roms);
        CHECK(m && ng_bios_hle_enable(m, ng_bios_variant("euro")));
        NgState *s = ng_state(m);
        NgMainState cpu;
        s->wram[0xfd80] = 0x85;
        s->wram[0xfd81] = i;
        CHECK(!reach(m, 0xc11142, handlers[i], 9));
        ng_main_state(m, &cpu);
        CHECK(cpu.a[7] == 0x10f300 && cpu.a[5] == cpu.a[7]);
        CHECK(s->wram[0xfd80] == 5 && cpu.d[0] == 4 * i);

        /* The slot scan either retries or calls the next service. */
        s->sram[0x109] = 8;
        CHECK(!reach(m, 0xc11182, 0xc11368, 2));
        s->sram[0x109] = 0;
        CHECK(!reach(m, 0xc11182, 0xc11612, 3));
        CHECK(!reach(m, 0xc11192, 0xc11286, 4));
        ng_main_state(m, &cpu);
        CHECK(!(cpu.d[0] & 255) && !(cpu.d[1] & 255));

        /* Header values 0, 1 and 2 select three different continuations. */
        if (!i) {
            CHECK(!reach(m, 0xc111a0, 0xc17e26, 8));
            CHECK(s->wram[0xfd80] == 1);
            CHECK(!reach(m, 0xc17e26, 0xc1870c, 8));
            s->wram[0xfdbe] = 0;
            s->wram[0xfdbf] = 0x10;
            s->wram[0xfdc0] = 0xff;
            s->wram[0xfdc1] = 0;
            CHECK(!reach(m, 0xc17e4c, 0xc1870c, 6));
            CHECK(s->wram[0xfdc2] == 0 && s->wram[0xfdc1] == 4);
            CHECK(s->wram[0xff00] == 0 && s->wram[0xff01] == 0xc1 &&
                  s->wram[0xff02] == 0x7e && s->wram[0xff03] == 0xf0);
        } else if (i == 1) {
            CHECK(!reach(m, 0xc111a0, 0xc11286, 10));
            ng_main_state(m, &cpu);
            CHECK((cpu.d[0] & 255) == 1 && (cpu.d[1] & 255) == 1);
        } else {
            CHECK(!reach(m, 0xc111a0, 0xc11142, 9));
            CHECK(s->wram[0xfd80] == 0 && s->wram[0xfd81] == 2);
        }
        /* A second SYSTEM_RETURN after initialization bypasses the parked menu. */
        ng_bios_hle_wait_start(m, 1);
        s->wram[0xfd81] = 0;
        CHECK(!reach(m, 0xc00444, 0xc112d2, 1));
        s->wram[0xfd81] = 2;
        CHECK(!reach(m, 0xc00444, 0xc112d2, 1));
        CHECK(s->wram[0xfd81] == 2);

        /* Request 2 saves before selecting the next occupied slot. */
        CHECK(!reach(m, 0xc11368, 0xc1149a, 6));
        CHECK(!timed(m, 0xc12322, 3, 50));
        CHECK(s->wram[0xfebf] == 1 && s->wram[0xfd81] == 2);
        ng_bios_hle_return(m);
        CHECK(!timed(m, 0xc123c4, 1, 18));
        CHECK(!timed(m, 0xc184ec, 3, 50));
        s->sram[0x47] = 2;
        s->sram[0x108] = 0;
        s->sram[0x128] = s->sram[0x129] = 0;
        s->sram[0x124] = 1;
        ng_bios_hle_return(m);
        CHECK(!timed(m, 0xc123de, 2, 20));
        CHECK(!timed(m, 0xc123de, 9, 66));
        ng_main_state(m, &cpu);
        CHECK(cpu.d[0] == 4 && (cpu.d[5] & 255) == 1);
        CHECK(!timed(m, 0xc123f6, 10, 66));
        ng_main_state(m, &cpu);
        CHECK(cpu.d[0] == 0 && cpu.d[5] == 0);
        CHECK(!timed(m, 0xc11f94, 7, 90));
        ng_bios_hle_return(m);
        CHECK(!timed(m, 0xc1241e, 1, 20));
        s->sram[0x58] = i;
        ng_bios_hle_return(m);
        CHECK(!timed(m, 0xc11142, i ? 5 : 6, i ? 74 : 88));
        CHECK(!s->wram[0xfebf] && s->wram[0xfd81] == (i ? 2 : 1));
        ng_destroy(m);
    }
    return 0;
}
