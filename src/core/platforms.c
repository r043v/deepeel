#include "platforms.h"
#include <stdio.h>
#include <string.h>

// Columns after the extensions: bh_core, bh_wbx, bh_label, bh_extra, bh_play, wram_base, wram_mirror_base, wram_mirror_size,
// has_wram, then the `desync run` caps: bundled_reference timing batch resume boot compat apu.
// timing = the instruction trace (CPU rows) of both sides; the SNES one also carries bus rows.
#define NOBH NULL, NULL, NULL, NULL, 0
static const DpPlatInfo PLATFORMS[] = {
    { "gb",   { "explore" }, "GB,GBC", " .gb .gbc .sgb ", NULL, "gb", NULL, "BizHawk Gambatte", "", 0, 0xC000u, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1 },
    { "gbc",  { "explore" }, NULL, NULL, " .gbc ", NOBH, 0xC000u, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 1, 1 },
    { "snes", { "snes", "explore" }, "SNES", " .sfc .smc ", " .sfc .smc ", NOBH, 0x7E0000u, 0, 0x2000, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0 },
    { "nes",  { "nes", "explore" }, "NES", " .nes ", " .nes ", "nes", NULL, "BizHawk NesHawk", "", 1, 0x0000u, 0x0800u, 0x800, 1, 1, 1, 0, 0, 0, 0, 0 },
    { "pce",  { "pce", "explore" }, "PCE,SGX", " .pce .pcecd ", " .pce ", "pce", "turbo", NULL, "", 1, 0x2000u, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0 },
    { "md",   { "md", "explore" }, "Genesis", " .md .gen .bin .smd ", " .gen .md .smd ", "gen", "gpgx", "BizHawk Genesis Plus GX", "--max-total 2000000000", 0, 0xFF0000u, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0 },
    { "ngp",  { "ngp", "explore" }, "NGP", " .ngp .ngc .ngd ", " .ngp .ngc ", "ngp", "ngp", "BizHawk NeoPop", "--replay-only --no-sessions --no-event-probes --no-tas-ckpt --max-total 0", 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0 },
    { .id = "neogeo", .cli = { "neogeo", "explore" }, .systems = "Arcade", .exts = " .zip ",
      .wram_base = 0x100000, .has_wram = 1, .own_domains = 1, .side_crop = 8 },
    { "saturn", { "saturn", "explore" }, "Saturn", " .cue .mds .mdf .ccd ", NULL, "sat", "ss", "BizHawk Saturnus", "--replay-only --no-sessions --no-event-probes --no-tas-ckpt --max-total 0", 0, 0x06000000u, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, "--sh2-coverage" },   // BKM movies came from BizHawk 1.6.1 (Yabause): the Yabause libretro oracle (tools/lr_dsy, LR_SATURN=1) complements it
    { "dos",  { "dos", "explore" }, NULL, " .exe .com ", " .exe .com ", NOBH, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0 },
    { "ws",   { "ws", "explore" }, "WSWAN", " .ws .wsc ", " .ws .wsc ", "ws", NULL, "BizHawk Cygne", "", 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0 },
    { "gp32", { "gp32", "explore" }, NULL, " .fxe .gxb .zpk ", " .gp32 .fxe ", NOBH, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 },
    { "sms",  { "z80", "explore", "sms" }, "SMS", " .sms ", " .sms ", "sms", NULL, "BizHawk SMSHawk", "", 1, 0xC000u, 0, 0, 1, 1, 1, 0, 0, 0, 0, 0 },
    { "gg",   { "z80", "explore", "gg" }, "GG", " .gg ", " .gg ", NOBH, 0xC000u, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0 },
    { "sg",   { "z80", "explore", "sg" }, "SG1000", " .sg .sc ", " .sg ", NOBH, 0xC000u, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0 },
    { "msx",  { "z80", "explore", "msx" }, "MSX", " .rom .mx1 .mx2 ", NULL, NOBH, 0xC000u, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0 },
};

size_t dp_platform_count(void) { return sizeof PLATFORMS / sizeof *PLATFORMS; }
const DpPlatInfo *dp_platform_at(size_t i) { return i < dp_platform_count() ? &PLATFORMS[i] : NULL; }
const DpPlatInfo *dp_platform_find(const char *id) {
    for (size_t i = 0; id && i < dp_platform_count(); i++) if (!strcmp(PLATFORMS[i].id, id)) return &PLATFORMS[i];
    return NULL;
}
const DpPlatInfo *dp_platform_by_ext(const char *path) {
    const char *e = strrchr(path, '.'); char key[16];
    if (!e || strlen(e) > 8) return NULL;
    snprintf(key, sizeof key, " %s ", e);
    for (char *p = key; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    for (size_t i = 0; i < dp_platform_count(); i++) if (PLATFORMS[i].infer_exts && strstr(PLATFORMS[i].infer_exts, key)) return &PLATFORMS[i];
    return NULL;
}
