/* SNES bridge: every header-detected mapper attaches its runtime state and
 * the DSY4 domain map declares it with a non-empty payload. */
#include "../src/core/domain_map.h"
#include "../src/core/dpmachine.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "test_snes_machine: FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

extern DpMachine *dp_machine_snes(const uint8_t *, uint32_t, const void *, unsigned,
                                  int, unsigned, uint32_t, int, int, int, int);

static int has_domain(DpMachine *m, const char *name, uint32_t *len) {
    DpDomain d[64];
    const unsigned n = dp_dm_domains(m->dmap, d, 64, NULL);
    for (unsigned i = 0; i < n; i++)
        if (!strcmp(d[i].name, name)) {
            if (len) *len = d[i].len;
            return 1;
        }
    return 0;
}

static void need(DpMachine *m, const char *name) {
    uint32_t len = 0;
    if (!has_domain(m, name, &len)) {
        fprintf(stderr, "test_snes_machine: missing domain %s\n", name);
        exit(1);
    }
    CHECK(len > 0);
}

static uint8_t *make_rom(int map, uint8_t chipset, const char *title, int rtc) {
    const uint32_t size = 0x200000;
    uint8_t *rom = calloc(1, size);
    CHECK(rom);
    const uint32_t base = map ? 0xFFC0u : 0x7FC0u;
    const unsigned mode = map ? (rtc ? 0x0A : 0x0A) : 0x20;
    rom[base + 0x15] = (uint8_t)mode;
    rom[base + 0x16] = (uint8_t)(chipset | (rtc ? 0 : 0));
    rom[base + 0x17] = 0;
    if (title) memcpy(rom + base, title, strlen(title) < 16 ? strlen(title) : 16);
    rom[0x7FFC] = 0x00; rom[0x7FFD] = 0x80;
    rom[0xFFFC] = 0x00; rom[0xFFFD] = 0x80;
    return rom;
}

static void common_domains(DpMachine *m) {
    static const char *const names[] = {
        "wram", "vram", "aram", "oam", "cgram", "scpu_regs", "smp_regs", "ppu_regs",
        "dsp_regs", "dma_regs", "apu_in", "apu_out", "scpu_state", "smp_state",
        "dsp_state", "ppu_state", "dma_state", "io_state", "mapper_state"
    };
    for (unsigned i = 0; i < sizeof names / sizeof *names; i++) need(m, names[i]);
}

static void check_attached(DpMachine *m, const char *domain, const char *absent) {
    common_domains(m);
    need(m, domain);
    if (absent && has_domain(m, absent, NULL)) {
        fprintf(stderr, "test_snes_machine: unexpected domain %s\n", absent);
        exit(1);
    }
}

int main(void) {
    DpMachine *m;
    uint8_t *rom;

    /* SPC7110 with Epson RTC: HiROM map $0A, chipset $F9. */
    rom = make_rom(1, 0xF9, "SPC7110 TEST", 1);
    CHECK((rom[0xFFD6] & 0xF0) == 0xF0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    common_domains(m);
    need(m, "spc7110"); need(m, "spc7110_ram"); need(m, "epsonrtc"); need(m, "sram");
    CHECK(!has_domain(m, "dsp1", NULL));
    free(rom);

    /* SPC7110 without the RTC. */
    rom = make_rom(1, 0xF0, "SPC7110 TEST", 0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    common_domains(m);
    need(m, "spc7110"); need(m, "spc7110_ram");
    CHECK(!has_domain(m, "epsonrtc", NULL));
    free(rom);

    /* OBC-1: LoROM chipset $25. */
    rom = make_rom(0, 0x25, "METAL COMBAT", 0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    check_attached(m, "obc1", "dsp1");
    free(rom);

    /* Sharp S-RTC: HiROM chipset $55. */
    rom = make_rom(1, 0x55, "DAIKAIJUU", 0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    check_attached(m, "srtc", "dsp1");
    free(rom);

    /* Cx4: LoROM $F0, Mega Man X title. */
    rom = make_rom(0, 0xF0, "MEGAMAN X", 0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    check_attached(m, "cx4", "dsp1");
    free(rom);

    /* DSP-2 and DSP-4 are split from DSP-1 by title. */
    rom = make_rom(0, 0x03, "DUNGEON MASTER", 0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    check_attached(m, "upd", "dsp1");
    free(rom);
    rom = make_rom(0, 0x03, "TOP GEAR 3000", 0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    check_attached(m, "upd", "dsp1");
    free(rom);
    rom = make_rom(0, 0x03, "DSP1 GAME", 0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    check_attached(m, "dsp1", "upd");
    free(rom);

    /* SETA ST010 and ST011 run on the same NEC core, with their own RAM. */
    rom = make_rom(0, 0xF6, "ST010 GAME", 0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    check_attached(m, "upd", "dsp1");
    free(rom);
    rom = make_rom(0, 0xF6, "ST011 GAME", 0);
    rom[0x7FD7] = 0x09;
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    check_attached(m, "upd", "dsp1");
    free(rom);

    /* A plain LoROM keeps the mapper domains absent. */
    rom = make_rom(0, 0x00, "PLAIN LO ROM", 0);
    m = dp_machine_snes(rom, 0x200000, NULL, 0, 0, 0, 0, -1, 0, 0, 0);
    common_domains(m);
    CHECK(!has_domain(m, "spc7110", NULL) && !has_domain(m, "cx4", NULL) &&
          !has_domain(m, "obc1", NULL) && !has_domain(m, "dsp1", NULL));
    free(rom);

    puts("test_snes_machine: ok");
    return 0;
}
