// Saturn VDP renderer: back screen, an NBG0 cell layer (flips, scroll, palette), priorities, a VDP1 sprite.
#include "saturn.h"
#include "../src/mach/saturn_layout.h"
#include "saturn_devices.h"
#include "saturn_vdp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL " __VA_ARGS__); printf("\n"); fail = 1; } } while (0)

static void w16(uint8_t *p, unsigned o, unsigned v) { p[o] = v >> 8; p[o + 1] = v; }

// The VDP1 walk advances in 263-cycle slices (the reference's VDP1 event), so a time jump feeds it in pieces.
static void tick(Saturn *s, uint64_t cycles)
{
    while (cycles) {
        unsigned c = cycles > 263u ? 263u : (unsigned)cycles;
        saturn_devices_tick(s, c);
        cycles -= c;
    }
}

// Advances exactly to the first horizontal sync after VBlank OUT, where the buffers exchange and the
// automatic VDP1 drawing starts (nine lines into the frame).
static void tick_to_exchange(Saturn *s)
{
    const unsigned target = 9u * saturn_line_cycles(s);
    const unsigned phase = s->state.video_phase;
    tick(s, phase < target ? target - phase : saturn_frame_cycles(s) - phase + target);
}

// Publishes the current command list drawing the way a VBlank exchange does: the VDP1 rasterises into its draw-side
// framebuffer, then the two buffers swap and the drawing becomes visible.
static void exchange(Saturn *s)
{
    saturn_vdp1_execute(s);
    s->state.vdp1_draw_fb ^= 1;
}

static void test_command_link(Saturn *s)
{
    saturn_reset(s, 0x06004000u, 0x06008000u);
    memset(s->state.vdp1, 0, sizeof s->state.vdp1);
    memset(s->state.framebuffer, 0, sizeof s->state.framebuffer);
    uint8_t *m = s->state.vdp1;
    // SKIP + ASSIGN. A link ending in 0x10 must reach the start of the command.
    w16(m, 0, 0x5000);
    w16(m, 2, 0x50 / 8);
    w16(m, 0x40, 6);
    w16(m, 0x46, 0x83e0);
    w16(m, 0x4c, 0x1fff); // -1, clipped
    w16(m, 0x50, 0x8001); // +1, not an END command
    w16(m, 0x60, 0x8000);
    exchange(s);
    const uint8_t *fb = s->state.framebuffer[s->state.vdp1_draw_fb ^ 1u];
    CHECK(fb[0] == 0x83 && fb[1] == 0xe0 && fb[2] == 0x83 && fb[3] == 0xe0 && !fb[4] && !fb[5],
          "VDP1 aligns the link and clips a signed 13-bit line to x=0..1");
}

static void test_two_word_palette(Saturn *s, uint32_t *pixels)
{
    unsigned width, height;
    saturn_reset(s, 0x06004000u, 0x06008000u);
    uint8_t *regs = s->state.vdp2_regs;
    w16(regs, 0x00, 0x8000);
    w16(regs, 0x20, 0x0004);  // NBG2.
    w16(regs, 0x2a, 0x0003);  // 16x16, 256 colors.
    w16(regs, 0x0e, 0x1000);  // 2048 RGB555 colors.
    w16(regs, 0xfa, 1);
    w16(s->state.vdp2, 0, 0x0013);       // Palette 1; the low nibble is ignored.
    w16(s->state.vdp2, 2, 0x0008);
    s->state.vdp2[0x100] = 1;
    w16(s->state.cram, 0x101 * 2, 0x001f);
    w16(s->state.cram, 0x301 * 2, 0x7c00);
    saturn_render(s, pixels, &width, &height);
    CHECK(pixels[0] == 0xfff80000u, "NBG2 256-color palette uses bits 6:4, got %08x", pixels[0]);
}

static void test_sprite_end_codes(Saturn *s, uint32_t *pixels)
{
    unsigned width, height;
    saturn_reset(s, 0x06004000u, 0x06008000u);
    memset(s->state.vdp1, 0, sizeof s->state.vdp1);
    memset(s->state.framebuffer, 0, sizeof s->state.framebuffer);
    w16(s->state.vdp2_regs, 0, 0x8000);
    w16(s->state.vdp2_regs, 0xf0, 1);
    w16(s->state.vdp1, 0x08, 0x100 / 8);
    w16(s->state.vdp1, 0x0a, 0x0101);
    w16(s->state.vdp1, 0x20, 0x8000);
    w16(s->state.vdp1, 0x100, 0x1f1f);
    w16(s->state.vdp1, 0x102, 0x1111);
    w16(s->state.cram, 2, 0x001f);
    w16(s->state.cram, 30, 0x7fff);

    exchange(s);
    saturn_render(s, pixels, &width, &height);
    CHECK(pixels[0] == 0xfff80000u && pixels[1] == 0xff000000u &&
          pixels[2] == 0xfff80000u && pixels[4] == 0xff000000u,
          "VDP1 skips end code pixels and ends the span on the second code");

    w16(s->state.vdp1, 0x04, 0x0080);
    exchange(s);
    saturn_render(s, pixels, &width, &height);
    CHECK(pixels[1] == 0xfff8f8f8u && pixels[4] == 0xfff80000u,
          "VDP1 ECD treats the same texture codes as colors");
}

static void test_manual_framebuffer_change(Saturn *s)
{
    const unsigned frame_cycles = saturn_frame_cycles(s);
    saturn_reset(s, 0x06004000u, 0x06008000u);
    tick(s, 1000);                                // settle at a known phase before the exchange edge
    const unsigned draw = s->state.vdp1_draw_fb;
    saturn_poke(s, 0x25c80003u, 0x55);
    CHECK(saturn_peek(s, 0x05cc0003u) == 0x55 && s->state.framebuffer[draw][3] == 0x55,
          "VDP1 mirrors the draw buffer across both halves of the CPU window");
    CHECK(saturn_peek(s, 0x25d00003u) == 2 && s->state.framebuffer[draw ^ 1][3] == 0xff,
          "framebuffer writes leave FBCR and the displayed buffer alone");
    saturn_mmio_write(s, 0x25d00002u, 2, 2, 2);
    tick_to_exchange(s);
    CHECK(s->state.vdp1_draw_fb == draw, "FCM without FCT holds the displayed buffer");
    saturn_mmio_write(s, 0x25d00002u, 2, 2, 3);
    saturn_mmio_write(s, 0x05d00004u, 2, 0, 2);
    s->state.vdp1_regs[0x11] = 2;
    // A 120x15 sprite costs ~2 000 cycles: the exchange starts the walk but still leaves it running.
    w16(s->state.vdp1, 0x0a, 0x0f0f);
    w16(s->state.vdp1, 0x20, 0x8000);

    tick_to_exchange(s);
    CHECK(s->state.vdp1_regs[3] == 3, "manual swap preserves FBCR");
    CHECK(s->state.vdp1_regs[0x11] == 1, "swap moves CEF to BEF");
    CHECK(s->state.vdp1_drawing, "swap starts automatic drawing");

    tick(s, 40000);
    CHECK(s->state.vdp1_regs[0x11] == 3, "draw end sets CEF and preserves BEF");
    CHECK(!s->state.vdp1_drawing, "the command list ends once");

    saturn_mmio_write(s, 0x05d00002u, 2, 3, 3);
    tick_to_exchange(s);
    CHECK(s->state.vdp1_drawing, "rewriting the same FBCR rearms a manual swap");
}

static void test_draw_abort(Saturn *s)
{
    const unsigned frame_cycles = saturn_frame_cycles(s);
    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_mmio_write(s, 0x05d00002u, 2, 2, 0);   // leave manual change mode: the test exercises the automatic exchange
    saturn_mmio_write(s, 0x05d00004u, 2, 0, 1);
    saturn_mmio_write(s, 0x05d0000cu, 2, 0, 0);
    tick(s, 8000);
    CHECK(!(s->state.vdp1_regs[0x11] & 2), "ENDR suppresses draw completion");
    CHECK(!(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << SATURN_IRQ_SPRITE)), "ENDR suppresses Draw End interrupt");

    w16(s->state.vdp1, 0, 0x8000);            // a list that would finish at once
    saturn_mmio_write(s, 0x05d00004u, 2, 0, 1);
    CHECK(s->state.vdp1_drawing, "a manual start begins a walk");
    saturn_mmio_write(s, 0x05d0000cu, 2, 0, 0);
    tick(s, 16);
    CHECK(!s->state.vdp1_drawing, "ENDR aborts the walk");
    CHECK(!(DP_SAT_IRQ_PENDING_M(&s->state) & (1u << SATURN_IRQ_SPRITE)), "an aborted walk never interrupts");
}

#ifdef SATURN_HAS_DEVICE_READ
static unsigned command_bytes;
static void watch_command(void *user, SaturnAccess access, uint32_t addr, uint8_t value)
{
    if (access != SATURN_DEVICE_READ) return;
    if (addr != SATURN_VDP1 + command_bytes || value != saturn_peek(user, addr)) abort();
    ++command_bytes;
}
#endif

int main(void)
{
    Saturn *s = calloc(1, sizeof *s);
#ifdef SATURN_HAS_DEVICE_READ
    saturn_reset(s, 0x06004000u, 0x06008000u);
    s->observe = watch_command;
    s->user = s;
    w16(s->state.vdp1, 0, 0x8000);
    saturn_mmio_write(s, 0x05d00004u, 2, 0, 1);
    tick(s, 263);
    CHECK(command_bytes == 4, "VDP1 control and link read exactly once");
    s->observe = NULL;
#endif
    uint32_t *px = malloc(SATURN_VDP_MAX_W * SATURN_VDP_MAX_H * 4);
    unsigned w, h;
    uint8_t *r = s->state.vdp2_regs;
    saturn_reset(s, 0x06004000u, 0x06008000u);

    CHECK(saturn_render(s, px, &w, &h) == -1 && w == 320 && h == 224 && px[0] == 0, "display off must be black");

    w16(r, 0x00, 0x8000);                              // DISP on, 320x224
    w16(s->state.vdp2, 0x10, 0x001f);                  // back screen word at VRAM $10: pure red
    w16(r, 0xac, 0); w16(r, 0xae, 8);                  // BKTA = $10 / 2
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xfff80000u && px[w * h - 1] == 0xfff80000u, "back screen red, got %08x", px[0]);

    // NBG0: 16-colour cells, 1-word pattern names, 1x1 characters, plane A at VRAM $0.
    w16(r, 0x20, 0x0001); w16(r, 0x28, 0x0000); w16(r, 0x30, 0x8000);
    w16(r, 0xf8, 0x0003);                              // NBG0 priority 3
    w16(r, 0x0e, 0x0000);                              // CRAM mode 0 (RGB555, 1024 colours)
    w16(s->state.cram, 2 * 1, 0x03e0);                 // palette 0, colour 1 = green
    w16(s->state.cram, 2 * 17, 0x7c00);                // palette 1, colour 1 = blue
    // character 1 at $20: row 0 pixels 1,0,0,0,0,0,0,0 (colour 1 at the left dot); everything else transparent
    s->state.vdp2[0x20] = 0x10;
    w16(s->state.vdp2, 0, 0x0001);                     // cell (0,0) uses character 1, palette 0
    w16(s->state.vdp2, 2, 0x1001);                     // cell (1,0): character 1, palette 1
    w16(s->state.vdp2, 4, 0x0401);                     // cell (2,0): character 1, horizontal flip
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xff00f800u, "NBG0 dot (0,0) green, got %08x", px[0]);
    CHECK(px[1] == 0xfff80000u, "transparent dot shows the back screen, got %08x", px[1]);
    CHECK(px[8] == 0xff0000f8u, "palette 1 gives blue, got %08x", px[8]);
    CHECK(px[16 + 7] == 0xff00f800u && px[16] == 0xfff80000u, "horizontal flip moves the dot to x=7");

    w16(r, 0x110, 0x0021);                             // Enable offsets on NBG0 and the back screen.
    w16(r, 0x112, 0x0020);                             // Back screen uses bank B.
    w16(r, 0x114, 0x0020); w16(r, 0x116, 0x01c0);     // A: R +32, G -64.
    w16(r, 0x11a, 0x0100); w16(r, 0x11e, 0x00ff);     // B: R -256, B +255.
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xff20b800u && px[1] == 0xff0000ffu, "independent signed color offsets for NBG0 and back screen");
    w16(r, 0x110, 0);

    w16(r, 0x70, 8);                                   // SCXIN0 = 8: the layer scrolls left by one cell
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xff0000f8u, "scroll by 8 shows cell 1, got %08x", px[0]);
    w16(r, 0x70, 0);

    w16(r, 0x9a, 0x0016);                              // X and Y entries for each pair of output rows.
    w16(r, 0xa2, 0x8000);                              // Line scroll table at VRAM $10000.
    w16(s->state.vdp2, 0x10000, 8);
    w16(s->state.vdp2, 0x10004, 7);
    s->state.vdp2[0x20 + 7 * 4] = 0x10;
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xff0000f8u && px[w] == 0xfff80000u && px[2 * w] == 0xff00f800u,
          "line scroll selects its own X and Y, reused for two rows");
    w16(r, 0x9a, 0);
    s->state.vdp2[0x20 + 7 * 4] = 0;

    w16(r, 0x10, 0x4567);                              // No NBG0 pattern-name reads from bank A.
    w16(r, 0x12, 0xffff);
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xfff80000u, "disabled pattern-name reads leave the back screen visible");
    w16(r, 0x12, 0xfff0);                              // NBG0 pattern name in the last slot.
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xff00f800u, "pattern names are visible with a matching access slot");
    // No CP slot at all: Ymir skips the plane's permissions, so the name and cell data read zeroes. With the
    // transparent pen disabled that is opaque black even though the name table holds a valid cell.
    w16(r, 0x10, 0xeeee);
    w16(r, 0x12, 0xffff);
    w16(r, 0x20, 0x0101);
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xff000000u, "no CP slot makes the name read zeroes and the pen opaque, got %08x", px[0]);
    w16(r, 0x20, 0x0001);
    w16(r, 0x10, 0);
    w16(r, 0x12, 0);

    // VDP1: a 8x1 normal sprite, 16 bpp RGB, white, at (0,0); priority register PRISA = 2 (below NBG0's 3)
    memset(s->state.vdp1, 0, sizeof s->state.vdp1);     // synthetic clean VRAM (reset leaves power-on patterns)
    memset(s->state.framebuffer, 0, sizeof s->state.framebuffer);
    w16(s->state.vdp1, 0x00, 0x0000);                  // CMDCTRL normal sprite, next
    w16(s->state.vdp1, 0x04, 0x0028);                  // colour mode 5 (RGB)
    w16(s->state.vdp1, 0x08, 0x0100 / 8);              // texture at $100
    w16(s->state.vdp1, 0x0a, 0x0101);                  // 8 x 1
    w16(s->state.vdp1, 0x0c, 2); w16(s->state.vdp1, 0x0e, 0);   // XA, YA
    w16(s->state.vdp1, 0x20, 0x8000);                  // END
    for (int i = 0; i < 8; i++) w16(s->state.vdp1, 0x100 + i * 2, 0xffff);
    w16(r, 0xe0, 0x0020);                              // SPCTL: RGB data when MSB set
    w16(r, 0xf0, 0x0002);
    exchange(s);
    saturn_render(s, px, &w, &h);
    CHECK(px[2] == 0xfff8f8f8u - 0 && px[9] == 0xfff8f8f8u, "sprite pixel (2..9,0) white, got %08x %08x", px[2], px[9]);
    CHECK(px[0] == 0xff00f800u, "sprite does not touch (0,0)");
    w16(r, 0xf0, 0x0004);                              // sprite priority 4 beats NBG0 at (2..)
    saturn_render(s, px, &w, &h);
    CHECK(px[2] == 0xfff8f8f8u, "sprite above NBG0");
    CHECK(px[0] == 0xff00f800u && px[8] != 0xff00f800u, "layers around the sprite are intact");

    // RGB sprite with Gouraud shading: red rises across the span, blue stays neutral.
    w16(s->state.vdp1, 0x04, 0x002c);
    w16(s->state.vdp1, 0x1c, 0x0200 / 8);
    for (unsigned i = 0; i < 8; i++) w16(s->state.vdp1, 0x100 + i * 2, 0xfc00);
    w16(s->state.vdp1, 0x200, 0x4210);
    w16(s->state.vdp1, 0x202, 0x421f);
    w16(s->state.vdp1, 0x204, 0x421f);
    w16(s->state.vdp1, 0x206, 0x4210);
    exchange(s);
    saturn_render(s, px, &w, &h);
    // Mednafen samples the 16-level ramp at the centres of eight bins (1, 3, ..., 15).
    CHECK(px[2] == 0xff0800f8u && px[9] == 0xff7800f8u,
          "Gouraud red offsets preserve blue, got %08x %08x", px[2], px[9]);
    CHECK(px[5] == 0xff3800f8u, "Gouraud red interpolates across the sprite, got %08x", px[5]);

    // Constant shade: clamp red low and blue high, leave green unchanged.
    for (unsigned i = 0; i < 8; i++) w16(s->state.vdp1, 0x100 + i * 2, 0xe208);
    for (unsigned i = 0; i < 4; i++) w16(s->state.vdp1, 0x200 + i * 2, 0x7e00);
    exchange(s);
    saturn_render(s, px, &w, &h);
    CHECK(px[2] == 0xff0080f8u, "Gouraud clamps each channel independently, got %08x", px[2]);

    saturn_reset(s, 0x06004000u, 0x06008000u);
    saturn_poke(s, 0x25f00802u, 0x7c);
    CHECK(saturn_peek(s, 0x05f00002u) == 0x7c, "mode 0 mirrors an upper-bank CRAM write");
    saturn_poke(s, 0x05f8000eu, 0x10);
    saturn_poke(s, 0x05f00002u, 0x03);
    CHECK(saturn_peek(s, 0x05f00802u) == 0x7c, "mode 1 preserves the other CRAM bank");

    test_two_word_palette(s, px);
    saturn_reset(s, 0x06004000u, 0x06008000u);
    w16(s->state.vdp2_regs, 0, 0x8000);
    w16(s->state.vdp2_regs, 0x20, 1);
    w16(s->state.vdp2_regs, 0x28, 2);  // NBG0, 4-bit bitmap.
    w16(s->state.vdp2_regs, 0x2c, 2);
    w16(s->state.vdp2_regs, 0xf8, 1);
    s->state.vdp2[0] = 0x10;
    w16(s->state.cram, 513 * 2, 0x7c00);
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xff0000f8u, "bitmap bank 2, dot 1 uses CRAM 513, got %08x", px[0]);
    // VRAM cycle patterns feed the character-pattern (CP) reads: with every slot taken by the CPU the 4-bit bitmap
    // reads zeroes, and with the transparent pen disabled (BGON bit 8) that is opaque black. Two CP slots are enough.
    for (unsigned bank = 0; bank < 4; ++bank) { w16(s->state.vdp2_regs, 0x10 + bank * 4, 0xeeee); w16(s->state.vdp2_regs, 0x12 + bank * 4, 0xffff); }
    w16(s->state.vdp2_regs, 0x20, 0x101);
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xff000000u, "no CP slot reads zeroes and disables the transparent pen, got %08x", px[0]);
    for (unsigned bank = 0; bank < 4; ++bank) { w16(s->state.vdp2_regs, 0x10 + bank * 4, 0x44ff); w16(s->state.vdp2_regs, 0x12 + bank * 4, 0xffff); }
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xff0000f8u, "one CP slot per bank restores the bitmap read, got %08x", px[0]);
    memset(s->state.vdp2_regs + 0x10, 0, 16);   // back to the legacy register-only case
    w16(s->state.vdp2_regs, 0x20, 1);
    // RGB888 CRAM retains the low bits that RGB555 leaves clear.
    w16(s->state.vdp2_regs, 0x0e, 0x2000);
    w16(s->state.cram, 513 * 4, 0x0013);
    w16(s->state.cram, 513 * 4 + 2, 0xbfff);
    saturn_render(s, px, &w, &h);
    CHECK(px[0] == 0xffffbf13u, "RGB888 palette preserves low bits, got %08x", px[0]);
    test_sprite_end_codes(s, px);
    test_manual_framebuffer_change(s);
    test_draw_abort(s);
    test_command_link(s);
    free(px); free(s);
    puts(fail ? "saturn vdp: FAIL" : "saturn vdp: ok");
    return fail;
}
