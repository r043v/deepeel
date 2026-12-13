// Saturn SMPC: INTBACK with peripheral-data acquisition returns the port-1 digital pad, active low.
#include "saturn.h"
#include "saturn_devices.h"
#include <stdio.h>
#include <stdlib.h>

static int fail;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); fail = 1; } } while (0)

int main(void)
{
    Saturn *s = calloc(1, sizeof *s);
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->state.pad[0] = 0x08 | 0x10 | 0x80 | 0x100 | 0x1000;   // Right, A, Start, X, R
    const uint32_t base = 0x20000000u | SATURN_SMPC;
    s->state.smpc[0x01] = 0x00; s->state.smpc[0x03] = 0x08;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);          // COMREG: INTBACK
    const uint8_t *o = &s->state.smpc[0x21];
    CHECK(s->state.smpc[0x61] & 0x80, "PDE set, SR=%02x", s->state.smpc[0x61]);
    CHECK(o[0] == 0xf1 && o[2] == 0x02, "port 1 header %02x %02x", o[0], o[2]);
    CHECK(o[4] == (uint8_t)~(0x80 | 0x08 | 0x04), "data1 %02x", o[4]);   // Right, Start, A pressed
    CHECK(o[6] == (uint8_t)~(0x80 | 0x40), "data2 %02x", o[6]);          // X, R pressed
    CHECK(o[8] == 0xf0, "port 2 empty %02x", o[8]);
    CHECK(!(s->state.irq_pending & (1u << 7)), "INTBACK has not interrupted while SF is busy");
    saturn_devices_tick(s, 300);
    CHECK(s->state.smpc[0x63] == 0 && (s->state.irq_pending & (1u << 7)),
          "INTBACK completion clears SF and requests the SMPC IRQ");
    s->state.pad[1] = 0x8000 | 0x20 | 0x800;              // Connected, B and L
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(o[8] == 0xf1 && o[10] == 0x02, "port 2 header %02x %02x", o[8], o[10]);
    CHECK(o[12] == 0xfe && o[14] == 0xf7, "port 2 data %02x %02x", o[12], o[14]);
    saturn_devices_tick(s, 300);
    s->state.pad[1] = 0x8000;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(o[8] == 0xf1 && o[12] == 0xff && o[14] == 0xff,
          "idle port 2 remains connected");
    saturn_devices_tick(s, 300);
    const uint8_t second[] = {0xbf, 0xdf, 0xef, 0xf7, 0x7f};  // X Y Z L R
    for (unsigned i = 0; i < sizeof second; ++i) {
        s->state.pad[0] = 0x100u << i;
        saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
        CHECK(o[4] == 0xff && o[6] == second[i], "button %u data2 %02x", i, o[6]);
        saturn_devices_tick(s, 300);
    }
    s->state.pad3d_enabled = 1;
    for (unsigned i = 0; i < 4; i++) s->state.pad3d_axes[i] = 50 * i;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(o[2] == 0x16 && o[8] == 0 && o[10] == 50 && o[12] == 100 && o[14] == 150,
          "3D pad returns X Y R L");
    CHECK(o[16] == 0xf1 && o[18] == 2, "digital pad follows analog report");
    saturn_devices_tick(s, 300);
    s->state.irq_pending &= ~(1u << 7);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x1a);
    saturn_devices_tick(s, 300);
    CHECK(s->state.smpc[0x63] == 0 && !(s->state.irq_pending & (1u << 7)),
          "RESDISA completes without requesting the SMPC IRQ");
    s->state.smpc[0x01] = 0x01; s->state.smpc[0x03] = 0x00;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(o[0] == 0x40, "cold INTBACK reports RESD, with STE clear, got %02x", o[0]);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x19);          // RESENAB
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(o[0] == 0x00, "RESENAB clears RESD, got %02x", o[0]);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x1a);          // RESDISA
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(o[0] == 0x40, "RESDISA restores RESD, got %02x", o[0]);
    CHECK(o[2] == 0x19 && o[4] == 0x93 && o[6] == 0x5c && o[14] == 0x59,
          "cold RTC starts on Friday 1993-12-31 just before midnight");
    const uint8_t leap_eve[] = { 0x19, 0x96, 0x32, 0x28, 0x23, 0x59, 0x59 };
    for (unsigned i = 0; i < sizeof leap_eve; i++) s->state.smpc[1 + 2 * i] = leap_eve[i];
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x16);          // SETTIME
    s->state.smpc[0x01] = 0x01; s->state.smpc[0x03] = 0;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(o[0] == 0xc0 && o[8] == 0x28 && o[14] == 0x59, "SETTIME reports STE and the entered date");
    s->state.cycles = s->state.smpc_rtc_next - 1;
    saturn_devices_tick(s, 1);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(o[6] == 0x42 && o[8] == 0x29 && o[10] == 0 && o[12] == 0 && o[14] == 0,
          "RTC rolls into leap day and advances the weekday");
    puts(fail ? "FAIL" : "ok");
    return fail;
}
