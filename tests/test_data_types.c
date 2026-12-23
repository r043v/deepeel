// test_data_types: the data of a ROM is told apart by the hardware it ends up in.  A small 6502 program feeds each
// destination its own way: straight from the ROM, through a RAM buffer, transformed on the way, by a DMA from RAM.
#include "../src/core/dpmachine.h"
#include "../src/mach/nesmach.h"
#include "../src/explore/core.h"
#include "../src/report/report.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); return 1; } } while (0)

static uint8_t rom[16 + 0x8000 + 0x2000], *pc;
static void lda(uint8_t v) { *pc++ = 0xA9; *pc++ = v; }
static void op3(uint8_t op, uint16_t a) { *pc++ = op; *pc++ = (uint8_t)a; *pc++ = (uint8_t)(a >> 8); }
#define LDA_X 0xBD
#define STA_X 0x9D
#define STA 0x8D
static void ppu(uint16_t a) { lda((uint8_t)(a >> 8)); op3(STA, 0x2006); lda((uint8_t)a); op3(STA, 0x2006); }
static void loop(uint16_t src, uint8_t store, uint16_t dst, uint8_t n, uint8_t mask) {
    *pc++ = 0xA2; *pc++ = 0;                  // ldx #0
    uint8_t *top = pc;
    op3(LDA_X, src);
    if (mask) { *pc++ = 0x49; *pc++ = mask; } // eor #mask
    op3(store, dst);
    *pc++ = 0xE8; *pc++ = 0xE0; *pc++ = n;    // inx ; cpx #n (0: 256)
    *pc++ = 0xD0; *pc = (uint8_t)(top - pc - 1); pc++;
}
static int all(const DpCoreResult *r, size_t from, size_t n, int dest) {
    for (size_t i = from; i < from + n; i++)
        if (r->dest[i] != dest) { fprintf(stderr, "ROM %zx: destination %d, expected %d\n", i, r->dest[i], dest); return 0; }
    return 1;
}

int main(void) {
    char err[128] = "";
    memcpy(rom, "NES\x1a\x02\x01", 6);
    for (unsigned i = 0; i < 0x8000; i++) rom[16 + i] = (uint8_t)(i * 37 + (i >> 8) * 11 + 5);
    pc = rom + 16;
    *pc++ = 0x78; *pc++ = 0xD8;
    ppu(0x0000); loop(0x9000, STA, 0x2007, 64, 0);        // tiles, straight
    ppu(0x3F00); loop(0x9100, STA, 0x2007, 32, 0);        // palette, same port
    loop(0x9200, STA_X, 0x0200, 0, 0);                    // sprites, by a buffer and its DMA
    lda(2); op3(STA, 0x4014);
    loop(0x9300, STA_X, 0x4000, 4, 0);                    // notes
    loop(0x9400, STA_X, 0x0300, 48, 0x5A);                // tiles, decoded to a buffer
    ppu(0x0400); loop(0x0300, STA, 0x2007, 48, 0);
    loop(0x9500, STA_X, 0x0400, 16, 0);                   // a buffer nobody shows
    loop(0x9600, STA_X, 0x0300, 16, 0);                   // over the tiles already sent
    const uint16_t end = (uint16_t)(0x8000 + (pc - rom - 16));
    op3(0x4C, end);
    memcpy(rom + 16 + 0x7FFA, "\x00\x80\x00\x80\x00\x80", 6);

    DpMachine *m = dp_machine_nes(rom, sizeof rom, -1, err, sizeof err);
    CHECK(m);
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.hooks = dp_machine_nes_hooks();
    cfg.max_total = 200000; cfg.no_sessions = 1; cfg.attract_frames = 0;
    cfg.visits_per_pc = 0;   // the one natural path runs its 256-byte loops to their end
    cfg.rom_image = rom + 16; cfg.rom_image_size = 0x8000;
    DpCoreResult r;
    CHECK(dp_core_explore(m, dp_machine_nes_prg_size(m), &cfg, &r));
    CHECK(all(&r, 0x1000, 64, DP_DEST_VRAM));
    CHECK(all(&r, 0x1100, 32, DP_DEST_CRAM));
    CHECK(all(&r, 0x1200, 256, DP_DEST_OAM));
    CHECK(all(&r, 0x1300, 4, DP_DEST_MUSIC));
    CHECK(all(&r, 0x1400, 48, DP_DEST_VRAM));
    CHECK(all(&r, 0x1500, 16, DP_DEST_NONE));
    CHECK(all(&r, 0x1600, 16, DP_DEST_NONE));

    uint64_t cls[DP_MAP_COUNT], count[DP_DT_COUNT];
    dp_core_typed_classes(&r, cls);
    CHECK(dp_data_types_count(cls, count) > 0);
    CHECK(count[DP_DT_GRAPHICS] >= 112 && count[DP_DT_PALETTE] >= 32 && count[DP_DT_SPRITES] >= 256 && count[DP_DT_MUSIC] >= 4);
    DpBuf text;
    dp_buf_init(&text);
    dp_data_types_text(cls, &text);
    fwrite(text.p, 1, text.len, stdout);
    dp_buf_free(&text);
    dp_core_result_free(&r);
    m->close(m);
    printf("data_types: ok\n");
    return 0;
}
