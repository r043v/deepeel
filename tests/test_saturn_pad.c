// Saturn SMPC: INTBACK with peripheral-data acquisition returns the port-1 digital pad, active low.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); fail = 1; } } while (0)

int main(void)
{
    Saturn *s = calloc(1, sizeof *s);
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->state.pad[0] = 0x08 | 0x10 | 0x80 | 0x100 | 0x1000;   // Right, A, Start, X, R
    const uint32_t base = 0x20000000u | SATURN_SMPC;
    s->state.smpc[0x01] = 0x00; s->state.smpc[0x03] = 0x08;   // IREG1 bit 1 clear: time-optimised read
    s->state.pad[0] = 0;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(s->state.smpc_sf_until && s->state.smpc_done == s->state.smpc_sf_until, "optimised read waits for the frame end");
    s->state.pad[0] = 0x08 | 0x10 | 0x80 | 0x100 | 0x1000;   // pressed after the command, before the scan
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles - 1);
    CHECK(s->state.smpc[0x63] && !(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)) && s->state.smpc[0x25] == 0, "no report before the scan");
    saturn_devices_tick(s, 1);
    CHECK((DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)) && !s->state.smpc[0x63], "report, IRQ and SF release together");
    CHECK(s->state.smpc[0x25] == (uint8_t)~(0x80 | 0x08 | 0x04), "the scan reads the pad of its own time");
    DP_SAT_IRQ_PENDING_M(&s->state) &= ~(1u << 7);
    memset(&s->state.smpc[0x21], 0, 16);
    s->state.smpc[0x03] = 0x0a;                               // plain read: scans at once
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);          // COMREG: INTBACK
    const uint8_t *o = &s->state.smpc[0x21];
    CHECK(!(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)), "INTBACK has not interrupted while SF is busy");
    CHECK(s->state.smpc_done - s->state.cycles == 9636, "two-port scan duration");
    saturn_devices_tick(s, 9635);
    CHECK(s->state.smpc[0x63] && !(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)), "scan still busy");
    CHECK(o[0] == 0, "no early port report");
    saturn_devices_tick(s, 1);
    CHECK((DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)) && !s->state.smpc[0x63], "plain read completes at its scan duration");
    saturn_mmio_write(s, base + 0x63, 1, 0, 1);           // SF port: the software holds the SMPC busy
    CHECK(s->state.smpc[0x63] == 1, "SF port write asserts busy");
    s->state.smpc[0x63] = 0;
    CHECK(s->state.smpc[0x61] & 0x80, "PDE set, SR=%02x", s->state.smpc[0x61]);
    CHECK(o[0] == 0xf1 && o[2] == 0x02, "port 1 header %02x %02x", o[0], o[2]);
    CHECK(o[4] == (uint8_t)~(0x80 | 0x08 | 0x04), "data1 %02x", o[4]);   // Right, Start, A pressed
    CHECK(o[6] == (uint8_t)~(0x80 | 0x40), "data2 %02x", o[6]);          // X, R pressed
    CHECK(o[8] == 0xf0, "port 2 empty %02x", o[8]);
    s->state.pad[1] = 0x8000 | 0x20 | 0x800;              // Connected, B and L
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[8] == 0xf1 && o[10] == 0x02, "port 2 header %02x %02x", o[8], o[10]);
    CHECK(o[12] == 0xfe && o[14] == 0xf7, "port 2 data %02x %02x", o[12], o[14]);
    s->state.pad[1] = 0x8000;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[8] == 0xf1 && o[12] == 0xff && o[14] == 0xff,
          "idle port 2 remains connected");
    const uint8_t second[] = {0xbf, 0xdf, 0xef, 0xf7, 0x7f};  // X Y Z L R
    for (unsigned i = 0; i < sizeof second; ++i) {
        s->state.pad[0] = 0x100u << i;
        saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
        saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
        CHECK(o[4] == 0xff && o[6] == second[i], "button %u data2 %02x", i, o[6]);
    }
    s->state.pad3d_enabled = 1;
    for (unsigned i = 0; i < 4; i++) s->state.pad3d_axes[i] = 50 * i;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(s->state.smpc_done - s->state.cycles == 16617, "3D and digital port duration");
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[2] == 0x16 && o[8] == 0 && o[10] == 50 && o[12] == 100 && o[14] == 150,
          "3D pad returns X Y R L");
    CHECK(o[16] == 0xf1 && o[18] == 2, "digital pad follows analog report");
    DP_SAT_IRQ_PENDING_M(&s->state) &= ~(1u << 7);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x1a);
    CHECK(s->state.smpc_done - s->state.cycles == 620, "RESDISA dispatch duration");
    saturn_devices_tick(s, 620);
    CHECK(s->state.smpc[0x63] == 0 && !(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)),
          "RESDISA completes without requesting the SMPC IRQ");
    s->state.smpc[0x01] = 0x01; s->state.smpc[0x03] = 0x00;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[0] == 0x40, "cold INTBACK reports RESD, with STE clear, got %02x", o[0]);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x19);          // RESENAB
    saturn_devices_tick(s, 619);
    CHECK(s->state.smpc[0x63] && s->state.smpc_reset_disabled, "RESENAB still pending");
    saturn_devices_tick(s, 1);
    CHECK(!s->state.smpc[0x63] && !s->state.smpc_reset_disabled, "RESENAB completion");
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[0] == 0x00, "RESENAB clears RESD, got %02x", o[0]);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x1a);          // RESDISA
    saturn_devices_tick(s, 619);
    CHECK(s->state.smpc[0x63] && !s->state.smpc_reset_disabled, "RESDISA still pending");
    saturn_devices_tick(s, 1);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[0] == 0x40, "RESDISA restores RESD, got %02x", o[0]);
    CHECK(o[2] == 0x19 && o[4] == 0x93 && o[6] == 0x5c && o[14] == 0x59,
          "cold RTC starts on Friday 1993-12-31 just before midnight");
    const uint8_t leap_eve[] = { 0x19, 0x96, 0x32, 0x28, 0x23, 0x59, 0x59 };
    for (unsigned i = 0; i < sizeof leap_eve; i++) s->state.smpc[1 + 2 * i] = leap_eve[i];
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x16);          // SETTIME
    s->state.smpc[0x01] = 0x01; s->state.smpc[0x03] = 0;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[0] == 0xc0 && o[8] == 0x28 && o[14] == 0x59, "SETTIME reports STE and the entered date");
    s->state.cycles = s->state.smpc_rtc_next - 1;
    saturn_devices_tick(s, 1);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[6] == 0x42 && o[8] == 0x29 && o[10] == 0 && o[12] == 0 && o[14] == 0,
          "RTC rolls into leap day and advances the weekday");
    DP_SAT_IRQ_PENDING_M(&s->state) &= ~(1u << 7);
    s->state.smpc[0x03] = 8;  // Status followed by a peripheral scan.
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    CHECK(s->state.smpc_done - s->state.cycles == 6415, "status duration");
    saturn_devices_tick(s, 6415);
    CHECK(s->state.intback_next && (DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)), "status IRQ");
    DP_SAT_IRQ_PENDING_M(&s->state) &= ~(1u << 7);
    saturn_mmio_write(s, base + 1, 1, 1, 0x80);
    CHECK(!s->state.intback_next && s->state.smpc[0x63] && !(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)),
          "CONTINUE starts a separate scan");
    CHECK(o[0] == 0xc0, "CONTINUE keeps the status until the scan completes");
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(!s->state.smpc[0x63] && (DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)), "peripheral IRQ");
    s->state.video_phase = 262u * saturn_line_cycles(s);
    s->state.smpc[1] = 0;
    s->state.smpc[3] = 0x2a;  // Skip port 1, scan port 2.
    s->state.pad[1] = 0x8020;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    s->state.smpc[3] = 8;     // Changing IREG1 must not change the running scan.
    CHECK(s->state.smpc_done - s->state.cycles == saturn_line_cycles(s) + 8787u,
          "one blank line plus one enabled digital port");
    saturn_devices_tick(s, saturn_line_cycles(s));
    CHECK(s->state.smpc[0x63] && o[2] == 0x16, "VBlank ends before scanning");
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[2] == 2 && o[4] == 0xfe && s->state.smpc[0x61] == 0xc2,
          "only port 2 is reported, with latched modes");
    free(s);
    puts(fail ? "FAIL" : "ok");
    return fail;
}
