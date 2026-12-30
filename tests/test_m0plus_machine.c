/* The Pokitto machine of deepeel over m0boy's LPC11U68 board: pad, observers,
 * and a save state that restores the three RAM banks and the running timer. */
#include "core/dpmachine.h"
#include "core/dsy_capture.h"
#include "desync/cli.h"
#include "lpc11u68.h"
#include "m0_machine.h"
#include "samd21.h"
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

/* one DSY4 record of the machine, frame 1 */
static int capture(DpMachine *m, const char *path) {
    DpDsyWriter w;
    if (!dp_dsy_open(&w, path)) return 0;
    const int ok = dp_dsy_capture(&w, m, 1);
    dp_dsy_close(&w);
    return ok;
}

/* `desync` over two captures, its report in `text`; returns its exit code */
static int first_difference(const char *a, const char *b, char *text, size_t cap) {
    char *av[] = {"desync", (char *)a, (char *)b, NULL};
    fflush(stdout);
    FILE *out = tmpfile();
    if (!out) return -1;
    const int saved = dup(1);
    dup2(fileno(out), 1);
    const int rc = dp_desync_main(3, av);
    fflush(stdout);
    dup2(saved, 1);
    close(saved);
    rewind(out);
    text[fread(text, 1, cap - 1, out)] = 0;
    fclose(out);
    return rc;
}

static unsigned writes_seen;
static void on_write(void *user, uint32_t addr, uint8_t v) {
    (void)user; (void)v;
    if (addr >= 0x20004000u && addr < 0x20004800u) ++writes_seen;
}

/* Runs an image whose interrupt handler counts into RAM cell 0: it keeps
 * counting, and no faster than its source fires. */
static void counts_up(int pokitto, const uint8_t *image, size_t bytes) {
    DpMachine *m = dp_machine_m0plus(pokitto, image, bytes);
    CHECK(m != NULL);
    if (!m) return;
    DpDomain d[8];
    m->domains(m, d, 8);
    uint32_t first, second;
    for (int i = 0; i < 3000; ++i) m->run(m);
    memcpy(&first, d[0].data, 4);
    for (int i = 0; i < 3000; ++i) m->run(m);
    memcpy(&second, d[0].data, 4);
    CHECK(first >= 2 && first < 100);
    CHECK(second >= first + 2 && second < 200);
    m->close(m);
}

/* SysTick wakes a WFI loop: the handler counts into the first RAM cell, returns,
 * and is taken again.  `base` is where the board's image sits. */
static void systick_wakes(int pokitto, uint32_t base, uint32_t sp, uint32_t cell) {
    static const uint16_t code[] = {
        0x4806, 0x4907, 0x6041, /* ldr r0,=SYST_CSR ; ldr r1,=999 ; str r1,[r0,#4] */
        0x2100, 0x6081,         /* movs r1,#0 ; str r1,[r0,#8] */
        0x2107, 0x6001,         /* movs r1,#7 ; str r1,[r0] */
        0xbf30, 0xe7fd,         /* loop: wfi ; b loop */
        0x4a04, 0x6813,         /* handler: ldr r2,=cell ; ldr r3,[r2] */
        0x3301, 0x6013, 0x4770, /* adds r3,#1 ; str r3,[r2] ; bx lr */
    };
    const uint32_t pool[] = {0xE000E010u, 999u, cell};
    static uint8_t image[0x400];
    memset(image, 0, sizeof image);
    const uint32_t reset = base + 0x201u, handler = base + 0x213u;
    memcpy(image, &sp, 4);
    memcpy(image + 4, &reset, 4);
    memcpy(image + 60, &handler, 4);
    memcpy(image + 0x200, code, sizeof code);
    memcpy(image + 0x21c, pool, sizeof pool);
    counts_up(pokitto, image, sizeof image);
}

/* A board timer wakes a WFI loop through the NVIC: CT32B0 match 0 on the Pokitto
 * (IRQ 18), TC4 match 0 on the META (IRQ 19).  The handler clears the flag and
 * counts, so a flag left set would run the count away. */
static void timer_wakes(int pokitto, uint32_t base, uint32_t sp, uint32_t cell) {
    static const uint16_t pk_code[] = {0x4809, 0x490a, 0x6181, 0x2103, 0x6141, 0x2101, 0x6041, 0x4808, 0x4908, 0x6001, 0xbf30, 0xe7fd, 0x4a03, 0x2101, 0x6011, 0x4a06, 0x6813, 0x3301, 0x6013, 0x4770};
    static const uint32_t pk_pool[] = {0x40014000u, 0x000003E7u, 0xE000E100u, 0x00040000u, 0x10000000u};
    static const uint16_t meta_code[] = {0x4809, 0x490a, 0x6181, 0x490a, 0x60c1, 0x2102, 0x6001, 0x4809, 0x4909, 0x6001, 0xbf30, 0xe7fd, 0x4a03, 0x4908, 0x60d1, 0x4a08, 0x6813, 0x3301, 0x6013, 0x4770};
    static const uint32_t meta_pool[] = {0x42003000u, 0x000003E7u, 0x00001000u, 0xE000E100u, 0x00080000u, 0x00100000u, 0x20000000u};
    static uint8_t image[0x400];
    memset(image, 0, sizeof image);
    const uint32_t reset = base + 0x201u, handler = base + (pokitto ? 0x219u : 0x219u);
    memcpy(image, &sp, 4);
    memcpy(image + 4, &reset, 4);
    memcpy(image + 4 * (16 + (pokitto ? 18 : 19)), &handler, 4);
    if (pokitto) {
        memcpy(image + 0x200, pk_code, sizeof pk_code);
        memcpy(image + 0x228, pk_pool, sizeof pk_pool);
    } else {
        memcpy(image + 0x200, meta_code, sizeof meta_code);
        memcpy(image + 0x228, meta_pool, sizeof meta_pool);
    }
    counts_up(pokitto, image, sizeof image);
}
/* The Pokitto panel, driven pin by pin: register 0x22 then one red pixel, each
 * taken on the rising edge of WR.  The picture is the machine's render. */
static void panel_pixel(void) {
    static const uint16_t code[] = {
        0x480f, 0x4910, 0x4a10, 0x4b11, 0x6003, 0x4b11, 0x6043, 0x4b11,
        0x6083, 0x4b0f, 0x604b, 0x4b0d, 0x6013, 0x4b0e, 0x6093, 0x4b0e,
        0x608b, 0x4b0e, 0x6053, 0x4b0d, 0x604b, 0x4b08, 0x600b, 0x4b09,
        0x6093, 0x4b0b, 0x608b, 0x4b09, 0x6053, 0x4b08, 0x604b, 0xe7fe,
    };
    static const uint32_t pool[] = {
        0xA0002000u, 0xA0002200u, 0xA0002280u, 0x00000004u, 0x00001001u, 0x0007FFF8u, 0x00000110u, 0x00001000u,
        0x0007C000u,
    };
    static uint8_t image[0x400];
    static uint32_t argb[220 * 176];
    const uint32_t sp = 0x10008000u, reset = 0x201u;
    memcpy(image, &sp, 4);
    memcpy(image + 4, &reset, 4);
    memcpy(image + 0x200, code, sizeof code);
    memcpy(image + 0x240, pool, sizeof pool);
    DpMachine *m = dp_machine_m0plus(1, image, sizeof image);
    CHECK(m != NULL);
    if (!m) return;
    for (int i = 0; i < 100; ++i) m->run(m);
    int w = 0, h = 0;
    CHECK(m->render(m, argb, sizeof argb / sizeof *argb, &w, &h) == 1);
    CHECK(w == 220 && h == 176 && argb[0] == 0xfff80000u && argb[1] == 0xff000000u);
    m->close(m);
}

/* A software-triggered DMA channel copies four words from flash to RAM and
 * raises its interrupt (28) once. */
static void dma_copy(void) {
    static const uint16_t code[] = {
        0x480e, 0x4b0f, 0x6043, 0x4b0f, 0x6083, 0x490f, 0x4b0f, 0x600b,
        0x4b0a, 0x608b, 0x4b0d, 0x620b, 0x4b0c, 0x648b, 0x4a0c, 0x4b0d,
        0x6013, 0x4a0d, 0x4b0d, 0x6093, 0xbf30, 0xe7fd, 0x4b07, 0x658b,
        0x4a08, 0x6813, 0x3301, 0x6013, 0x4770,
    };
    static const uint32_t pool[] = {
        0x10000200u, 0x0000042Cu, 0x1000010Cu, 0x50004000u, 0x00000001u, 0xE000E100u, 0x10000000u, 0x50004400u,
        0x00035215u,
    };
    static const uint32_t words[4] = {0x11223344u, 0x55667788u, 0x99aabbccu, 0xddeeff00u};
    static uint8_t image[0x430];
    const uint32_t sp = 0x10008000u, reset = 0x201u, handler = 0x22du;
    memcpy(image, &sp, 4);
    memcpy(image + 4, &reset, 4);
    memcpy(image + 4 * (16 + 28), &handler, 4);
    memcpy(image + 0x200, code, sizeof code);
    memcpy(image + 0x23c, pool, sizeof pool);
    memcpy(image + 0x420, words, sizeof words);
    DpMachine *m = dp_machine_m0plus(1, image, sizeof image);
    CHECK(m != NULL);
    if (!m) return;
    for (int i = 0; i < 3000; ++i) m->run(m);
    DpDomain d[8];
    m->domains(m, d, 8);
    uint32_t taken;
    memcpy(&taken, d[0].data, 4);
    CHECK(taken == 1);
    CHECK(!memcmp(d[0].data + 0x100, words, sizeof words));
    m->close(m);
}

/* Every button of both boards, read where the firmware reads it. */
static void all_buttons(void) {
    static uint8_t flash[0x400];
    static uint16_t pixels[220 * 176];
    static const struct { uint8_t button, port, pin; } wiring[] = {
        {LPC_BTN_A, 1, 9}, {LPC_BTN_B, 1, 4}, {LPC_BTN_C, 1, 10}, {LPC_BTN_UP, 1, 13},
        {LPC_BTN_DOWN, 1, 3}, {LPC_BTN_LEFT, 1, 25}, {LPC_BTN_RIGHT, 1, 7}, {LPC_BTN_D, 0, 1}
    };
    static Lpc11u68 pokitto;
    CHECK(!lpc11u68_init(&pokitto, flash, sizeof flash));
    for (unsigned i = 0; i < 8; ++i)    /* IOCON: pull-down */
        m0_machine_write(&pokitto.m, 0x40044000u + (wiring[i].port ? 0x60u : 0u) + 4u * wiring[i].pin, 0x88u, 4);
    for (unsigned i = 0; i < 8; ++i) {
        lpc11u68_buttons(&pokitto, wiring[i].button);
        for (unsigned j = 0; j < 8; ++j) {
            const uint32_t port = m0_machine_read(&pokitto.m, 0xA0002100u + 4u * wiring[j].port, 4);
            CHECK(((port >> wiring[j].pin) & 1u) == (i == j));
        }
    }

    static Samd21 meta;
    CHECK(!samd21_init(&meta, flash, sizeof flash, 0x4000u, pixels));
    m0_machine_write(&meta.m, 0x41004418u, 1u << 27, 4);   /* SD card deselected */
    m0_machine_write(&meta.m, 0x41004488u, 1u << 3, 4);    /* PB03: the pad's select, driven */
    m0_machine_write(&meta.m, 0x41004494u, 1u << 3, 4);    /* low */
    m0_machine_write(&meta.m, 0x4200180Cu, 3u, 1);         /* slow clock: the pad's bit order */
    for (unsigned i = 0; i < 8; ++i) {
        samd21_buttons(&meta, (uint8_t)(1u << i));
        m0_machine_write(&meta.m, 0x42001828u, 0xffu, 1);
        meta.m.cpu.cycles += 100000u;
        CHECK(m0_machine_read(&meta.m, 0x42001828u, 1) == (uint8_t)~(1u << i));
    }
}

/* META: the DMA copies four words at once when nothing paces it, and a byte
 * sequence on the SPI bus lands as a pixel on the panel. */
static void meta_dma_screen(void) {
    static uint8_t flash[0x400] = {0x00, 0x80, 0x00, 0x20, 0x09, 0x40, 0x00, 0x00,   /* stack, reset */
                                   0xfe, 0xe7, 0xbb, 0xcc, 0xdd, 0xee, 0xf0, 0x0f};  /* b . */
    static uint16_t pixels[220 * 176];
    static Samd21 meta;
    CHECK(!samd21_init(&meta, flash, sizeof flash, 0x4000u, pixels));
    void *m = &meta.m;
    const uint32_t desc = 0x20000000u, dst = 0x20000100u;
    m0_machine_write(m, desc, 1u | 2u << 8 | 3u << 10, 2);   /* valid, words, both increment */
    m0_machine_write(m, desc + 2, 4, 2);
    m0_machine_write(m, desc + 4, 0x4000u + 16u, 4);         /* ends, as the hardware counts */
    m0_machine_write(m, desc + 8, dst + 16u, 4);
    m0_machine_write(m, desc + 12, 0, 4);
    m0_machine_write(m, 0x41004834u, desc, 4);
    m0_machine_write(m, 0x4100483Cu, 0, 4);                  /* channel 0 */
    m0_machine_write(m, 0x41004840u, 2u, 1);
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t word;
        memcpy(&word, flash + 4 * i, 4);
        CHECK(m0_machine_read(m, dst + 4 * i, 4) == word);
    }

    m0_machine_write(m, 0x41004488u, 3u << 22, 4);           /* PB22 CS, PB23 D/C */
    m0_machine_write(m, 0x41004494u, 3u << 22, 4);           /* selected, command */
    static const uint8_t script[] = {0x3a, 1, 0x05, 0x2a, 4, 0, 0, 0, 159, 0x2b, 4, 0, 0, 0, 127,
                                     0x36, 1, 0x08, 0x2c, 2, 0xf8, 0x00};
    for (unsigned i = 0; i < sizeof script;) {
        m0_machine_write(m, 0x41004494u, 1u << 23, 4);
        m0_machine_write(m, 0x42001828u, script[i++], 1);
        const unsigned n = script[i++];
        m0_machine_write(m, 0x41004498u, 1u << 23, 4);       /* data */
        for (unsigned j = 0; j < n; ++j) m0_machine_write(m, 0x42001828u, script[i++], 1);
    }
    CHECK(pixels[0] == 0xf800 && pixels[1] == 0);

    /* the next pixel by a channel that SERCOM4 paces, while the CPU loops */
    m0_machine_write(m, 0x20000200u, 0xe007u, 2);            /* green, high byte first */
    m0_machine_write(m, desc + 16, 1u | 1u << 10, 2);
    m0_machine_write(m, desc + 18, 2, 2);
    m0_machine_write(m, desc + 20, 0x20000202u, 4);
    m0_machine_write(m, desc + 24, 0x42001828u, 4);
    m0_machine_write(m, desc + 28, 0, 4);
    m0_machine_write(m, 0x4100483Cu, 1u << 24, 4);           /* channel 1 */
    m0_machine_write(m, 0x41004844u, 0x0au << 8, 4);         /* trigger: SERCOM4 TX */
    m0_machine_write(m, 0x41004840u, 2u, 1);
    CHECK(pixels[1] == 0);
    samd21_frame(&meta, NULL);
    CHECK(pixels[1] == 0x07e0);
}

/* CMD24 then CMD17 of one sector through `xfer`: what is written must reach the
 * card's store and read back. */
static uint8_t sd_store[512];
static uint32_t sd_written = UINT32_MAX;
static int sd_put(void *context, uint32_t sector, const uint8_t *in) {
    (void)context;
    memcpy(sd_store, in, sizeof sd_store);
    sd_written = sector;
    return 1;
}
static int sd_get(void *context, uint32_t sector, uint8_t *out) {
    (void)context;
    if (sector != sd_written) return 0;
    memcpy(out, sd_store, sizeof sd_store);
    return 1;
}
static int sd_answer(uint8_t (*xfer)(void *, uint8_t), void *board, uint8_t wanted) {
    for (unsigned i = 0; i < 16; ++i)
        if (xfer(board, 0xff) == wanted) return 1;
    return 0;
}
static void sd_write_read(uint8_t (*xfer)(void *, uint8_t), void *board) {
    static const uint8_t init[] = {0x41, 0, 0, 0, 0, 0xff};   /* out of the idle state */
    static const uint8_t write3[] = {0x58, 0, 0, 0, 3, 0xff}, read3[] = {0x51, 0, 0, 0, 3, 0xff};
    for (unsigned i = 0; i < sizeof init; ++i) xfer(board, init[i]);
    CHECK(sd_answer(xfer, board, 0x00));
    for (unsigned i = 0; i < sizeof write3; ++i) xfer(board, write3[i]);
    CHECK(sd_answer(xfer, board, 0x00));
    xfer(board, 0xfe);
    for (unsigned i = 0; i < 512; ++i) xfer(board, (uint8_t)(i * 7));
    xfer(board, 0xff);
    xfer(board, 0xff);
    CHECK((xfer(board, 0xff) & 0x1f) == 0x05);
    for (unsigned i = 0; i < 16 && xfer(board, 0xff) != 0xff; ++i) {}
    CHECK(sd_written == 3 && sd_store[2] == 14);
    for (unsigned i = 0; i < sizeof read3; ++i) xfer(board, read3[i]);
    CHECK(sd_answer(xfer, board, 0xfe));
    for (unsigned i = 0; i < 4; ++i) CHECK(xfer(board, 0xff) == (uint8_t)(i * 7));
}

/* META: the SD card answers on SERCOM4 when PA27 is low, and DAC writes come
 * out as samples. */
static int sd_read(void *context, uint32_t sector, uint8_t *out) {
    (void)context;
    for (unsigned i = 0; i < 512; ++i) out[i] = (uint8_t)(i + sector);
    return 1;
}
static uint8_t spi(void *m, uint8_t out) {
    m0_machine_write(m, 0x42001828u, out, 1);
    return (uint8_t)m0_machine_read(m, 0x42001828u, 1);
}
static void meta_sd_sound(void) {
    static uint8_t flash[0x400];
    static uint16_t pixels[220 * 176];
    static Samd21 meta;
    CHECK(!samd21_init(&meta, flash, sizeof flash, 0x4000u, pixels));
    samd21_sd(&meta, sd_read, NULL, NULL, 2048);
    void *m = &meta.m;
    m0_machine_write(m, 0x41004408u, 1u << 27, 4);           /* PA27 output */
    m0_machine_write(m, 0x41004414u, 1u << 27, 4);           /* low: the card */
    static const uint8_t read1[] = {0x51, 0, 0, 0, 1, 0xff};
    for (unsigned i = 0; i < sizeof read1; ++i) spi(m, read1[i]);
    unsigned n = 0;
    while (n++ < 16 && spi(m, 0xff) != 0xfe) {}
    CHECK(n <= 16);
    for (unsigned i = 0; i < 4; ++i) CHECK(spi(m, 0xff) == i + 1);

    samd21_sd(&meta, sd_get, sd_put, NULL, 2048);
    sd_written = UINT32_MAX;
    sd_write_read(spi, m);

    samd21_audio_rate(&meta, 11025);
    m0_machine_write(m, 0x42004808u, 1023, 2);
    uint8_t sample = 0;
    samd21_audio(&meta, &sample, 1);
    CHECK(sample > 200);
}

/* Pokitto: the card on SSP0 (P0_7 low), the DAC on P1_28..31 and P2_20..23. */
static uint8_t pk_spi(void *m, uint8_t out) {
    m0_machine_write(m, 0x40040008u, out, 1);
    return (uint8_t)m0_machine_read(m, 0x40040008u, 1);
}
static void pokitto_sd_sound(void) {
    static uint8_t flash[0x400];
    static Lpc11u68 pk;
    CHECK(!lpc11u68_init(&pk, flash, sizeof flash));
    lpc11u68_sd(&pk, sd_get, sd_put, NULL, 2048);
    void *m = &pk.m;
    m0_machine_write(m, 0xA0002000u, 1u << 7, 4);           /* P0_7 output */
    m0_machine_write(m, 0xA0002280u, 1u << 7, 4);           /* low: the card */
    m0_machine_write(m, 0x40040000u, 7, 4);                 /* 8-bit frames */
    m0_machine_write(m, 0x40040004u, 2, 4);                 /* SSE */
    sd_write_read(pk_spi, m);

    m0_machine_write(m, 0xA0002004u, 0xF0000000u, 4);
    m0_machine_write(m, 0xA0002008u, 0x00F00000u, 4);
    m0_machine_write(m, 0xA0002204u, 0xF0000000u, 4);
    m0_machine_write(m, 0xA0002208u, 0x00F00000u, 4);
    uint8_t sample = 0;
    lpc11u68_audio(&pk, 11025, &sample, 1);
    CHECK(sample > 200);
}

int main(void) {
    /* 0x200: pull-down on P1_9, then reads PIN1 and counts in the banks, for ever */
    static const uint16_t code[] = {
        0x4c06, 0x2188, 0x6021, /* ldr r4,=IOCON1_9 ; movs r1,#0x88 ; str r1,[r4] */
        0x4806, 0x6801,         /* loop: ldr r0,=PIN1 ; ldr r1,[r0] */
        0x4a06, 0x6011,         /* ldr r2,=0x10000000 ; str r1,[r2] */
        0x3301,                 /* adds r3,#1 */
        0x4a05, 0x6013,         /* ldr r2,=0x20000000 ; str r3,[r2] */
        0x4a05, 0x6013,         /* ldr r2,=0x20004000 ; str r3,[r2] */
        0xe7f5,                 /* b loop */
    };
    static const uint32_t pool[] = {0x40044084u, 0xA0002104u, 0x10000000u, 0x20000000u, 0x20004000u};
    static uint8_t image[0x400];
    const uint32_t sp = 0x10008000u, reset = 0x201u;
    memcpy(image, &sp, 4);
    memcpy(image + 4, &reset, 4);
    memcpy(image + 0x200, code, sizeof code);
    memcpy(image + 0x21c, pool, sizeof pool);

    DpMachine *m = dp_machine_m0plus(1, image, sizeof image);
    if (!m) return 1;
    static const DpObservers observers = {.on_write = on_write};
    m->observe(m, &observers, NULL);
    CHECK(m->work_ram_len == 0x8000u);
    CHECK(m->ram_index(m, 0x10008000u) < 0);

    DpDomain d[8];
    CHECK(m->domains(m, d, 8) >= 1 && d[0].len == 0x8000u);
    const uint8_t *ram = d[0].data;

    for (int i = 0; i < 40; ++i) m->run(m);
    CHECK((ram[1] & 2) == 0);             /* pulled down, nothing pressed */
    CHECK(writes_seen > 0);
    m->set_input(m, 16);                 /* A: P1_9 */
    for (int i = 0; i < 40; ++i) m->run(m);
    CHECK((ram[1] & 2) == 2);

    uint8_t *state = malloc(m->state_bytes(m));
    m->save(m, state);
    const uint64_t hash = m->state_hash(m);
    for (int i = 0; i < 200; ++i) m->run(m);
    const uint64_t later = m->state_hash(m);
    CHECK(later != hash);
    m->poke(m, 0x10000100u, 0x5a);
    m->poke(m, 0x20000100u, 0x5a);
    m->poke(m, 0x20004100u, 0x5a);
    CHECK(m->state_hash(m) != later);
    m->load(m, state);
    CHECK(m->state_hash(m) == hash);
    for (int i = 0; i < 200; ++i) m->run(m);
    CHECK(m->state_hash(m) == later);    /* banks and execution are back */

    /* a restored machine still reports the CPU's writes */
    writes_seen = 0;
    for (int i = 0; i < 40; ++i) m->run(m);
    CHECK(writes_seen > 0);

    /* desync's domains: two identical runs agree everywhere, then a fault
     * injected in a bank is the only difference */
    DpMachine *other = dp_machine_m0plus(1, image, sizeof image);
    CHECK(other != NULL);
    m->load(m, state);
    other->load(other, state);
    for (int i = 0; i < 50; ++i) { m->run(m); other->run(other); }
    DpDomain mine[8], theirs[8];
    const unsigned n = m->domains(m, mine, 8);
    CHECK(n == 8 && other->domains(other, theirs, 8) == n);
    for (unsigned i = 0; i < n; ++i)
        CHECK(mine[i].len == theirs[i].len && !memcmp(mine[i].data, theirs[i].data, mine[i].len));
    other->poke(other, 0x20004100u, 0xa5);
    for (unsigned i = 0; i < n; ++i)
        CHECK((memcmp(mine[i].data, theirs[i].data, mine[i].len) != 0) == (strcmp(mine[i].name, "usbsram") == 0));
    other->close(other);

    free(state);
    m->close(m);

    /* META: flash at 0x4000; counts into RAM for ever */
    static const uint16_t loop[] = {0x4a02, 0x3301, 0x6013, 0xe7fc}; /* ldr r2 ; adds r3 ; str r3,[r2] ; b */
    static uint8_t meta[0x400];
    const uint32_t meta_sp = 0x20008000u, meta_reset = 0x4201u, cell = 0x20000000u;
    memcpy(meta, &meta_sp, 4);
    memcpy(meta + 4, &meta_reset, 4);
    memcpy(meta + 0x200, loop, sizeof loop);
    memcpy(meta + 0x20c, &cell, 4);
    DpMachine *a = dp_machine_m0plus(0, meta, sizeof meta), *b = dp_machine_m0plus(0, meta, sizeof meta);
    CHECK(a && b);
    for (int i = 0; i < 100; ++i) { a->run(a); b->run(b); }
    DpDomain da[8], db[8];
    const unsigned count = a->domains(a, da, 8);
    CHECK(count == 6 && b->domains(b, db, 8) == count);
    for (unsigned i = 0; i < count; ++i)
        CHECK(da[i].len == db[i].len && !memcmp(da[i].data, db[i].data, da[i].len));
    CHECK(da[0].data[0] != 0);           /* the loop ran */
    char report[4096];
    CHECK(capture(a, "m0plus_a.dsy") && capture(b, "m0plus_same.dsy"));
    CHECK(first_difference("m0plus_a.dsy", "m0plus_same.dsy", report, sizeof report) == 0);
    b->poke(b, 0x20000100u, 0x5a);
    CHECK(capture(b, "m0plus_fault.dsy"));
    CHECK(first_difference("m0plus_a.dsy", "m0plus_fault.dsy", report, sizeof report) == 1);
    CHECK(strstr(report, "wram") != NULL);
    for (unsigned i = 0; i < count; ++i)
        CHECK((memcmp(da[i].data, db[i].data, da[i].len) != 0) == (strcmp(da[i].name, "wram") == 0));
    a->close(a);
    b->close(b);
    systick_wakes(1, 0, 0x10008000u, 0x10000000u);
    systick_wakes(0, 0x4000u, 0x20008000u, 0x20000000u);
    timer_wakes(1, 0, 0x10008000u, 0x10000000u);
    timer_wakes(0, 0x4000u, 0x20008000u, 0x20000000u);
    panel_pixel();
    dma_copy();
    all_buttons();
    meta_dma_screen();
    meta_sd_sound();
    pokitto_sd_sound();
    if (!failures) puts("m0plus machine ok");
    return failures != 0;
}
