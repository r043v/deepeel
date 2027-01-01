/* Included in a temporary gm0 build. Observe the unmodified linked firmware. */
#include "dsy4/writer.h"
#include "memory.h"
static unsigned lcd_draw_pc, lcd_feed_pc, lcd_send_pc, lcd_screen_addr, lcd_frames_addr, lcd_limit;
static unsigned lcd_frame, lcd_rows, lcd_pixels, lcd_start, lcd_feed_start, lcd_conversion;
static unsigned lcd_first, lcd_last, lcd_converting;
static unsigned lcd_wire_thirds, lcd_bytes;
static DpDsyWriter lcd_expected, lcd_actual;
static FILE *lcd_log;

static void lcd_probe_init(void) {
    memory_init();
    FILE *f = fopen("addresses", "r");
    if (!f || fscanf(f, "%x%x%x%x%x%u", &lcd_draw_pc, &lcd_feed_pc, &lcd_send_pc,
                     &lcd_screen_addr, &lcd_frames_addr, &lcd_limit) != 6) exit(2);
    fclose(f);
    lcd_log = fopen("cycles", "w");
    if (!lcd_log || !dp_dsy_open_capture(&lcd_expected, "source.dsy", 1) ||
        !dp_dsy_open_capture(&lcd_actual, "panel.dsy", 1)) exit(2);
}

static void lcd_record(DpDsyWriter *writer, uint16_t *image) {
    const char *names[] = {"rgb565"};
    const uint8_t *data[] = {(uint8_t *)image};
    uint32_t sizes[] = {128 * 128 * 2};
    if (!dp_dsy_frame(writer, lcd_frame, 1, names, data, sizes)) exit(2);
}

static void lcd_boundary(void) {
    static uint16_t image[128 * 128];
    static const unsigned palette[] = {
        0, 0x1d2b53, 0x7e2553, 0x008751, 0xab5236, 0x5f574f, 0xc2c3c7, 0xfff1e8,
        0xff004d, 0xffa300, 0xffec27, 0x00e436, 0x29adff, 0x83769c, 0xff77a8, 0xffccaa
    };
    if (lcd_frame) {
        if (lcd_rows != 128 || lcd_pixels != 16384 || lcd_bytes != 32768 || lcd_converting) {
            fprintf(stderr, "Expected default palette DMA, frame %u: %u rows, %u pixels\n",
                    lcd_frame, lcd_rows, lcd_pixels);
            exit(2);
        }
        for (unsigned i = 0; i < 16384; i++) {
            unsigned p = pix[i / 128 * 160 + 16 + i % 128];
            image[i] = (p >> 11) | (p & 0x7e0) | ((p & 31) << 11);
        }
        lcd_record(&lcd_actual, image);
        fprintf(lcd_log, "%u %u %u %u %u %u %u\n", lcd_frame, lcd_conversion,
                lcd_last - lcd_start, lcd_last - lcd_first, tickCount - lcd_start, lcd_wire_thirds / 3, emuTicksPerMs);
        if (lcd_frame == lcd_limit) {
            if (!dp_dsy_flush(&lcd_expected) || !dp_dsy_flush(&lcd_actual)) exit(2);
            dp_dsy_close(&lcd_expected);
            dp_dsy_close(&lcd_actual);
            memory_finish();
            exit(0);
        }
    }
    unsigned n;
    memcpy(&n, sram + lcd_frames_addr, 4);
    if (n != ++lcd_frame) exit(3);
    lcd_start = tickCount;
    lcd_rows = lcd_pixels = lcd_conversion = lcd_wire_thirds = lcd_bytes = 0;
    for (unsigned i = 0; i < 16384; i++) {
        unsigned c = palette[(sram[lcd_screen_addr + i / 2] >> (4 * (i & 1))) & 15];
        image[i] = ((c >> 8) & 0xf800) | ((c >> 5) & 0x7e0) | ((c >> 3) & 31);
    }
    lcd_record(&lcd_expected, image);
}

static inline void lcd_probe_pc(unsigned pc) {
    memory_step(pc);
    if (pc == lcd_draw_pc) lcd_boundary();
    if (!lcd_frame) return;
    if (pc == lcd_feed_pc) {
        if (lcd_converting) exit(4);
        lcd_converting = 1;
        lcd_feed_start = tickCount;
    } else if (pc == lcd_send_pc && lcd_converting) {
        lcd_conversion += tickCount - lcd_feed_start;
        lcd_converting = 0;
        lcd_rows++;
    }
}
