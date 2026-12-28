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
    // Status then peripherals, time-optimised: the scan the CONTINUE asks for waits for the frame end too.
    s->state.video_phase = saturn_line_cycles(s);
    s->state.smpc[0x01] = 0x01; s->state.smpc[0x03] = 0x08;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(s->state.intback_next, "status first");
    DP_SAT_IRQ_PENDING_M(&s->state) &= ~(1u << 7);
    s->state.video_phase = saturn_line_cycles(s);
    saturn_mmio_write(s, base + 1, 1, 1, 0x80);
    CHECK(s->state.smpc_done == s->state.smpc_sf_until && s->state.smpc_done - s->state.cycles > 100u * saturn_line_cycles(s),
          "optimised scan after CONTINUE waits for the frame end, %llu cycles",
          (unsigned long long)(s->state.smpc_done - s->state.cycles));
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles - 1);
    CHECK(s->state.smpc[0x63] && !(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)), "SF held until the scan");
    saturn_devices_tick(s, 1);
    CHECK(!s->state.smpc[0x63] && (DP_SAT_IRQ_PENDING_M(&s->state) & (1u << 7)), "report and SF release together");
    s->state.smpc[0x01] = 0x00;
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
    /* ST-169 table 3.16: SATURN mouse on port 1 in SMPC control mode: ID 0xE3, then YOver/XOver, signs,
       buttons (1 = pushed) and absolute X/Y deltas, clamped to 255 with the overflow bit. */
    memset(&s->smpc_port[0], 0, sizeof s->smpc_port[0]);
    s->smpc_port[0].slot[0].kind = SATURN_SMPC_SLOT_MOUSE;
    s->smpc_port[0].slot[0].buttons = 0x09;   /* Left + Start */
    s->smpc_port[0].slot[0].dx = 42;
    s->smpc_port[0].slot[0].dy = -300;
    s->state.smpc[0x01] = 0; s->state.smpc[0x03] = 8;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[0] == 0xf1 && o[2] == 0xe3, "mouse port header %02x id %02x", o[0], o[2]);
    CHECK(o[4] == 0xa9 && o[6] == 42 && o[8] == 255,
          "mouse report %02x %u %u", o[4], o[6], o[8]);
    /* ST-169 3.3, tables 3.7/3.21: SATURN 6P Multitap port status 0x16, then one ID per connector
       (0xFF when unconnected); a SATURN pad uses ID 0x02 and two data bytes. */
    memset(&s->smpc_port[0], 0, sizeof s->smpc_port[0]);
    s->smpc_port[0].multitap = SATURN_SMPC_TAP_6P;
    s->smpc_port[0].slot[0].kind = SATURN_SMPC_SLOT_PAD;
    s->smpc_port[0].slot[0].buttons = 0x08;   /* Right */
    s->smpc_port[0].slot[1].kind = SATURN_SMPC_SLOT_MOUSE;
    s->smpc_port[0].slot[1].buttons = 0x02;   /* Right button */
    s->smpc_port[0].slot[1].dx = 5; s->smpc_port[0].slot[1].dy = 7;
    s->state.smpc[0x03] = 8;
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[0] == 0x16, "6P multitap port status %02x", o[0]);
    CHECK(o[2] == 0x02 && o[4] == 0x7f && o[6] == 0xff, "6P slot 1 pad %02x %02x %02x", o[2], o[4], o[6]);
    CHECK(o[8] == 0xe3 && o[10] == 0x02 && o[12] == 5 && o[14] == 7,
          "6P slot 2 mouse %02x %02x %u %u", o[8], o[10], o[12], o[14]);
    CHECK(o[16] == 0xff && o[18] == 0xff && o[20] == 0xff && o[22] == 0xff,
          "6P unconnected slots %02x %02x %02x %02x", o[16], o[18], o[20], o[22]);
    /* SEGA Tap: ID 0 + four connectors = port status 0x04 (ST-169 table 3.17). */
    s->smpc_port[0].multitap = SATURN_SMPC_TAP_SEGA;
    memset(&s->smpc_port[0].slot[1], 0, sizeof s->smpc_port[0].slot[1]);
    saturn_mmio_write(s, base + 0x1f, 1, 0, 0x10);
    saturn_devices_tick(s, s->state.smpc_done - s->state.cycles);
    CHECK(o[0] == 0x04 && o[2] == 0x02 && o[8] == 0xff,
          "SEGA Tap port status and slots %02x %02x %02x", o[0], o[2], o[8]);
    free(s);
    puts(fail ? "FAIL" : "ok");
    return fail;
}
