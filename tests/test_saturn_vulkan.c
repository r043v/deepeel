#include "saturn_vulkan.h"
#include "saturn_vdp.h"
#include "saturn_devices.h"

#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Saturn saturn;
static uint32_t cpu[SATURN_VDP_MAX_W * SATURN_VDP_MAX_H];
static uint32_t gpu[SATURN_VDP_MAX_W * SATURN_VDP_MAX_H];
static uint16_t sprites[512 * 256];
static uint8_t rgb[SATURN_VULKAN_CAPTURE_BYTES];

static void reg(unsigned address, unsigned value)
{
    saturn.state.vdp2_regs[address] = value >> 8;
    saturn.state.vdp2_regs[address + 1] = value;
}

static void command_word(unsigned address, unsigned value)
{
    saturn.state.vdp1[address] = value >> 8;
    saturn.state.vdp1[address + 1] = value;
}

// Publishes the current command list drawing the way a VBlank exchange does: the VDP1 rasterises into its draw-side
// framebuffer, then the two buffers swap and the drawing becomes visible (and readable through HOST_SPRITES).
static void draw_and_flip(void)
{
    // StartDrawing no longer clears the draw-side framebuffer: games erase
    // through the EWRR window.  Synthetic tests start from a clean buffer so
    // the CPU and Vulkan rasterizers compare the same drawing.
    memset(saturn.state.framebuffer, 0, sizeof saturn.state.framebuffer);
    saturn_vdp1_execute(&saturn);
    saturn.state.vdp1_draw_fb ^= 1;
}

static int compare(SaturnVulkan *v, const char *name, uint16_t *layer)
{
    unsigned width, height, gpu_width, gpu_height;
    saturn_render(&saturn, cpu, &width, &height);
    if (!saturn_vulkan_render(v, &saturn, layer, gpu, &gpu_width, &gpu_height) ||
        width != gpu_width || height != gpu_height) {
        fprintf(stderr, "%s: Vulkan render failed or dimensions differ\n", name);
        return 0;
    }
    for (unsigned i = 0; i < width * height; ++i) {
        if (cpu[i] == gpu[i]) continue;
        fprintf(stderr, "%s: pixel (%u,%u): CPU %08x, Vulkan %08x\n",
                name, i % width, i / width, cpu[i], gpu[i]);
        return 0;
    }
    memset(rgb, 0xa5, sizeof rgb);
    if (!saturn_vulkan_capture(v, &saturn, rgb)) {
        fprintf(stderr, "%s: RGB capture failed\n", name);
        return 0;
    }
    for (unsigned y = 0; y < 224; ++y) {
        for (unsigned x = 0; x < 320; ++x) {
            const uint32_t pixel = cpu[y * width + x];
            const unsigned at = (y * 320 + x) * 3;
            if (rgb[at] == (uint8_t)(pixel >> 16) &&
                rgb[at + 1] == (uint8_t)(pixel >> 8) &&
                rgb[at + 2] == (uint8_t)pixel) continue;
            fprintf(stderr, "%s: RGB capture differs at (%u,%u)\n", name, x, y);
            return 0;
        }
    }
    return 1;
}


static void vram_word(unsigned address, unsigned value)
{
    saturn.state.vdp2[address] = value >> 8;
    saturn.state.vdp2[address + 1] = value;
}

// Pins individual pixels in compositor stages (windows, colour
// calculation, line colour screen): the expected values are worked out by hand from the hardware rules.
static int expect_pixel(SaturnVulkan *v, const char *name, unsigned x, unsigned y, uint32_t expected)
{
    unsigned width, height;
    if (!saturn_vulkan_render(v, &saturn, NULL, gpu, &width, &height)) {
        fprintf(stderr, "%s: Vulkan render failed\n", name);
        return 0;
    }
    if (gpu[y * width + x] == expected) return 1;
    fprintf(stderr, "%s: pixel (%u,%u): Vulkan %08x, expected %08x\n", name, x, y, gpu[y * width + x], expected);
    return 0;
}

static int compositor_tests(SaturnVulkan *v)
{
    int ok = 1;
    memset(saturn.state.vdp2, 0, sizeof saturn.state.vdp2);
    memset(saturn.state.cram, 0, sizeof saturn.state.cram);
    memset(saturn.state.vdp2_regs, 0, sizeof saturn.state.vdp2_regs);
    memset(saturn.state.framebuffer, 0, sizeof saturn.state.framebuffer);
    reg(0x00, 0x8000);
    reg(0x20, 0x0001);          // NBG0 on
    reg(0x28, 0x0032);          // NBG0: RGB555 bitmap
    reg(0xf8, 0x0001);          // NBG0 priority 1
    reg(0xac, 0x0003);          // back screen at 0x70000, one colour
    reg(0xae, 0x8000);
    vram_word(0x70000, 0x001f); // red
    for (unsigned x = 0; x < 16; ++x) vram_word(x * 2, 0x83e0);   // opaque green, first bitmap row
    ok &= expect_pixel(v, "opaque layer over the back screen", 5, 0, 0xff00f800);
    ok &= expect_pixel(v, "transparent dot shows the back screen", 20, 0, 0xfff80000);
    // VRAM cycle patterns feed the character-pattern (CP) reads. An RGB555 bitmap needs four CP slots; with none the
    // data reads zeroes and, with the transparent pen disabled (BGON bit 8), that is opaque black. Enough slots
    // restores the bitmap.
    for (unsigned bank = 0; bank < 4; ++bank) { reg(0x10 + bank * 4, 0xeeee); reg(0x12 + bank * 4, 0xffff); }
    reg(0x20, 0x0101);
    ok &= expect_pixel(v, "no CP slot reads zeroes as opaque black", 5, 0, 0xff000000);
    for (unsigned bank = 0; bank < 4; ++bank) { reg(0x10 + bank * 4, 0x4444); reg(0x12 + bank * 4, 0x4444); }
    ok &= expect_pixel(v, "enough CP slots restore the bitmap", 5, 0, 0xff00f800);
    memset(saturn.state.vdp2_regs + 0x10, 0, 16);
    reg(0x20, 0x0001);

    reg(0xec, 0x0001);          // NBG0 takes part in colour calculation
    reg(0x108, 0x0010);         // ratio register 16 -> top screen weight 15/32
    ok &= expect_pixel(v, "ratio blend with the back screen", 5, 0, 0xff837400);
    reg(0xec, 0x0101);          // additive
    ok &= expect_pixel(v, "additive blend", 5, 0, 0xfff8f800);
    ok &= compare(v, "additive background", NULL);

    reg(0xec, 0x0001);
    reg(0xe8, 0x0001);          // NBG0 inserts the line colour screen below itself
    reg(0xa8, 0x0003);          // line colour table at 0x60000: one CRAM index
    reg(0xaa, 0x0000);
    vram_word(0x60000, 5);
    saturn.state.cram[10] = 0x7c; // CRAM word 5 = blue
    ok &= expect_pixel(v, "line colour screen replaces the second screen", 5, 0, 0xff007483);

    reg(0xe8, 0);
    reg(0xec, 0);
    reg(0xd0, 0x0002);          // NBG0 window 0 enabled, area bit 0
    reg(0xc0, 0);
    reg(0xc2, 0);
    reg(0xc4, 2);               // pixels 0..1: the end X is inclusive and its bit 0 is ignored at normal resolution
    reg(0xc6, 0x1ff);
    ok &= expect_pixel(v, "window hides the layer inside", 1, 0, 0xfff80000);
    ok &= expect_pixel(v, "layer visible outside the window", 2, 0, 0xff00f800);
    reg(0xd0, 0x0003);          // area bit set: the layer is hidden outside instead
    ok &= expect_pixel(v, "inverted window shows the layer inside", 1, 0, 0xff00f800);
    ok &= compare(v, "inverted window", NULL);
    // Two inverted line windows combined with AND keep the union of their spans.
    reg(0xd0, 0x008f);
    reg(0xd8, 0x8000);
    reg(0xda, 0x1000);
    reg(0xdc, 0x8000);
    reg(0xde, 0x1400);
    vram_word(0x2000, 0xfffe);
    vram_word(0x2002, 2);
    vram_word(0x2800, 8);
    vram_word(0x2802, 10);
    ok &= expect_pixel(v, "line window gap", 2, 0, 0xfff80000);
    ok &= expect_pixel(v, "second line window", 4, 0, 0xff00f800);
    ok &= compare(v, "two line windows", NULL);
    return ok;
}

static void vram_long(unsigned address, unsigned value)
{
    vram_word(address, value >> 16);
    vram_word(address + 2, value & 0xffff);
}

static int mosaic_tests(SaturnVulkan *v)
{
    int ok = 1;
    memset(saturn.state.vdp2, 0, sizeof saturn.state.vdp2);
    memset(saturn.state.vdp2_regs, 0, sizeof saturn.state.vdp2_regs);
    reg(0x00, 0x8000);
    reg(0x20, 0x0001);          // NBG0 on
    reg(0x28, 0x0032);          // NBG0: RGB555 bitmap
    reg(0xf8, 0x0001);
    reg(0xac, 0x0003);
    reg(0xae, 0x8000);
    vram_word(0x70000, 0x001f); // red back screen
    vram_word(0, 0x83e0);       // x = 0: green
    vram_word(2, 0xfc00);       // x = 1: blue
    vram_word(4, 0x801f);       // x = 2: red
    vram_word(6, 0xffe0);       // x = 3: cyan-ish, opaque
    vram_word(512 * 2, 0xfc00); // y = 1, x = 0: blue (the bitmap is 512 dots wide)
    ok &= expect_pixel(v, "no mosaic: dot 1 is blue", 1, 0, 0xff0000f8);
    reg(0x22, 0x0301);          // NBG0 mosaic, 4 dots wide, 1 line tall
    ok &= expect_pixel(v, "mosaic: dot 1 repeats dot 0", 1, 0, 0xff00f800);
    ok &= expect_pixel(v, "mosaic: dot 3 repeats dot 0", 3, 0, 0xff00f800);
    reg(0x22, 0x1301);          // 4 dots wide, 2 lines tall
    ok &= expect_pixel(v, "mosaic: line 1 repeats line 0", 0, 1, 0xff00f800);
    reg(0x22, 0);
    ok &= expect_pixel(v, "mosaic off again: line 1 is blue", 0, 1, 0xff0000f8);

    // Reduction: increment 2.0 (ZMXIN0) makes screen dot 1 sample bitmap dot 2.
    reg(0x78, 0x0002);
    ok &= expect_pixel(v, "reduction 1/2: dot 1 samples dot 2", 1, 0, 0xfff80000);
    reg(0x78, 0);

    // A half-dot scroll plus a half-dot increment crosses the pixel boundary.
    reg(0x72, 0x8000);
    reg(0x76, 0x8000);
    reg(0x7a, 0x8000);
    reg(0x7e, 0x8000);
    ok &= expect_pixel(v, "fractional X scroll with zoom", 1, 0, 0xff0000f8);
    ok &= expect_pixel(v, "fractional Y scroll with zoom", 0, 1, 0xff0000f8);
    ok &= compare(v, "fractional scroll without a line table", NULL);
    reg(0x72, 0);
    reg(0x76, 0);
    reg(0x7a, 0);
    reg(0x7e, 0);

    // Colour gradation: NBG0 is the gradation screen; with a ratio of 0 the result is the second screen, i.e. the
    // three-tap average of NBG0's dots x-2, x-1 and x (green, blue, red): ((green + blue) / 2 + red) / 2.
    reg(0xec, 0xa001);          // gradation on, screen 2 (NBG0), NBG0 colour calculation
    reg(0x108, 0x001f);         // NBG0 ratio register 31 -> blend ratio 0
    ok &= expect_pixel(v, "gradation: dot 2 is the three-tap average", 2, 0, 0xff7c3e3e);
    reg(0xec, 0);
    reg(0x108, 0);

    // Vertical cell scroll: the table at 0x1000 holds one long word per 8-dot column; column 0 is scrolled by one line.
    vram_word(16, 0x83e0);      // x = 8, line 0: green
    vram_long(0x1000, 0x00010000);   // column 0: +1.0 line (11.8 fixed point, bits 26-8)
    reg(0x9a, 0x0001);          // NBG0 vertical cell scroll
    reg(0x9c, 0x0000);
    reg(0x9e, 0x0800);          // table byte address 0x1000
    ok &= expect_pixel(v, "vertical cell scroll: column 0 shows line 1", 0, 0, 0xff0000f8);
    ok &= expect_pixel(v, "vertical cell scroll: column 1 is unchanged", 8, 0, 0xff00f800);
    // The entries follow the scrolled cells (Ymir): with a horizontal scroll of 4, the first entry covers screen dots 0-3
    // and screen dot 4 (scrolled dot 8) already uses the second entry, which is zero.
    reg(0x70, 4);
    ok &= expect_pixel(v, "vertical cell scroll: entries follow the horizontal scroll", 4, 0, 0xff00f800);
    reg(0x70, 0);
    reg(0x9a, 0);
    return ok;
}

// RBG0 starts with an identity rotation table.
static int rotation_tests(SaturnVulkan *v)
{
    int ok = 1;
    memset(saturn.state.vdp2, 0, sizeof saturn.state.vdp2);
    memset(saturn.state.cram, 0, sizeof saturn.state.cram);
    memset(saturn.state.vdp2_regs, 0, sizeof saturn.state.vdp2_regs);
    reg(0x00, 0x8000);
    reg(0x20, 0x0010);          // RBG0 on
    reg(0x2a, 0x3200);          // RBG0: RGB555 bitmap, 512x256
    reg(0xfc, 0x0001);          // RBG0 priority 1
    reg(0xac, 0x0003);
    reg(0xae, 0x8000);
    vram_word(0x70000, 0x001f); // red back screen
    reg(0xbc, 0);               // rotation parameter table at 0x10000
    reg(0xbe, 0x8000);
    const unsigned table = 0x10000;
    vram_long(table + 0x10, 0x10000);   // deltaYst = 1.0: line y starts at Yst = y
    vram_long(table + 0x14, 0x10000);   // deltaX = 1.0
    vram_long(table + 0x1c, 0x10000);   // A = 1.0
    vram_long(table + 0x2c, 0x10000);   // E = 1.0
    vram_long(table + 0x4c, 0x10000);   // kx = 1.0 (8.16)
    vram_long(table + 0x50, 0x10000);   // ky = 1.0
    for (unsigned x = 0; x < 16; ++x) vram_word(x * 2, 0x83e0);   // opaque green, first bitmap row
    ok &= expect_pixel(v, "RBG0 identity: opaque dot", 5, 0, 0xff00f800);
    ok &= expect_pixel(v, "RBG0 identity: transparent dot shows the back screen", 20, 0, 0xfff80000);
    vram_long(table + 0x00, 4 << 16);   // Xst = 4.0: screen x samples bitmap x + 4
    ok &= expect_pixel(v, "RBG0 shifted start: last opaque dot", 11, 0, 0xff00f800);
    ok &= expect_pixel(v, "RBG0 shifted start: first transparent dot", 12, 0, 0xfff80000);
    reg(0xd4, 0x0002);          // RBG0 window 0 enabled, area bit 0
    reg(0xc0, 0);
    reg(0xc2, 0);
    reg(0xc4, 2);
    reg(0xc6, 0x1ff);
    ok &= expect_pixel(v, "RBG0 window hides the layer inside", 1, 0, 0xfff80000);
    ok &= compare(v, "RBG0 translation and window", NULL);

    // RBG1 alone: the NBG0 slot (NBG0 character and priority registers) with rotation parameter B at table + 0x80.
    reg(0xd4, 0);
    reg(0x20, 0x0020);
    reg(0x2a, 0);
    reg(0x28, 0x0032);          // NBG0/RBG1: RGB555 bitmap
    reg(0xfc, 0);
    reg(0xf8, 0x0001);          // NBG0/RBG1 priority 1
    vram_long(table + 0x80 + 0x10, 0x10000);
    vram_long(table + 0x80 + 0x14, 0x10000);
    vram_long(table + 0x80 + 0x1c, 0x10000);
    vram_long(table + 0x80 + 0x2c, 0x10000);
    vram_long(table + 0x80 + 0x4c, 0x10000);
    vram_long(table + 0x80 + 0x50, 0x10000);
    ok &= expect_pixel(v, "RBG1 identity: opaque dot", 5, 0, 0xff00f800);
    ok &= expect_pixel(v, "RBG1 identity: transparent dot shows the back screen", 20, 0, 0xfff80000);
    return ok;
}

static int compare_vdp1_layer(SaturnVulkan *v, const char *name, int composed)
{
    static uint8_t framebuffer[sizeof saturn.state.framebuffer[0]];
    const unsigned buffer = saturn.state.vdp1_draw_fb ^ 1u;
    const uint8_t *visible = saturn.state.framebuffer[buffer];
    int ok = saturn_vulkan_draw_vdp1(v, saturn.state.vdp1, buffer, saturn.state.vdp1_regs[3] & 0x10,
                                     saturn.state.framebuffer[buffer]);
    ok = ok && (!composed || compare(v, name, NULL));
    // Read the GPU framebuffer back even after a composed mismatch, so the dump below is current.
    if (saturn_vulkan_access_vdp1(v, buffer, framebuffer, SATURN_VDP1_WRITE) &&
        !memcmp(framebuffer, visible, sizeof framebuffer) && ok) return 1;
    fprintf(stderr, "%s: VDP1 Vulkan rasterization differs from software\n", name);
    if (getenv("VDP1_PPM")) {
        for (int w = 0; w < 2; ++w) {
            char path[128];
            snprintf(path, sizeof path, "%s_%s.ppm", getenv("VDP1_PPM"), w ? "gpu" : "cpu");
            FILE *f = fopen(path, "wb");
            if (!f) continue;
            const uint8_t *src = w ? framebuffer : visible;
            fprintf(f, "P6\n512 256\n255\n");
            for (unsigned i = 0; i < 512 * 256; ++i) {
                unsigned c = src[i * 2] << 8 | src[i * 2 + 1];
                fputc(((c >> 0) & 31) << 3, f); fputc(((c >> 5) & 31) << 3, f); fputc(((c >> 10) & 31) << 3, f);
            }
            fclose(f);
        }
    }
    if (getenv("VDP1_DIFF_DUMP")) {
        unsigned shown = 0;
        for (unsigned i = 0; i < sizeof framebuffer / 2 && shown < (getenv("VDP1_SHOWN") ? (unsigned)atoi(getenv("VDP1_SHOWN")) : 12u); ++i)
            if (memcmp(framebuffer + i * 2, visible + i * 2, 2)) {
                fprintf(stderr, "  (%u,%u) cpu %02x%02x gpu %02x%02x\n", i % 512, i / 512, visible[i * 2], visible[i * 2 + 1],
                        framebuffer[i * 2], framebuffer[i * 2 + 1]);
                ++shown;
            }
    }
    return 0;
}

static int compare_vdp1(SaturnVulkan *v, const char *name)
{
    return compare_vdp1_layer(v, name, 1);
}

static void fill(uint8_t *bytes, size_t count)
{
    uint32_t rng = 1;
    for (size_t i = 0; i < count; ++i) {
        rng = rng * 1664525u + 1013904223u;
        bytes[i] = rng >> 24;
    }
}

// Random polygons and textured distorted sprites (any orientation, flips, Gouraud): the GPU Bresenham walkers must
// reproduce the CPU rasterizer pixel for pixel.
static int quad_fuzz(SaturnVulkan *v)
{
    int ok = 1;
    uint32_t rng = 12345;
#define RND(n) (rng = rng * 1664525u + 1013904223u, (rng >> 8) % (n))
    for (unsigned t = 0; t < (getenv("VDP1_FUZZ") ? (unsigned)atoi(getenv("VDP1_FUZZ")) : 120u); ++t) {
        memset(saturn.state.vdp1, 0, sizeof saturn.state.vdp1);
        fill(saturn.state.vdp1 + 0x1000, 0x2000);
        unsigned op = 2 + RND(3); if (getenv("VDP1_OP")) op = (unsigned)atoi(getenv("VDP1_OP"));                       // distorted sprite, polygon (3), polyline-free
        const unsigned gouraud = RND(3) == 0, textured = op != 4 && RND(2);
        command_word(0, op | (RND(4) << 4));                  // flips
        command_word(4, gouraud ? 4 : 0);
        command_word(6, 0x0f00 | RND(0xff));
        command_word(8, 0x200);                               // source $1000, 4 bits per pixel
        command_word(10, 0x0108);
        command_word(0x1c, 0x20);                             // Gouraud table at $100
        for (unsigned i = 0; i < 4; ++i) command_word(0x100 + i * 2, getenv("VDP1_ONLY") ? (((1u << i) & (unsigned)atoi(getenv("VDP1_ONLY"))) ? (0x8000 | 0x1f | (4u << 5) | (28u << 10)) : (0x8000 | 16 | (16 << 5) | (16 << 10))) : getenv("VDP1_FLATG") ? (0x8000 | (unsigned)atoi(getenv("VDP1_FLATG"))) : 0x8000 | RND(0x7fff));
        for (unsigned i = 0; i < 4; ++i) {
            command_word(12 + i * 4, 20 + RND(200));
            command_word(14 + i * 4, 10 + RND(200));
        }
        (void)textured;
        if (getenv("VDP1_DIFF_DUMP")) {
            fprintf(stderr, "case %u ctrl %04x:", t, (unsigned)(saturn.state.vdp1[0] << 8 | saturn.state.vdp1[1]));
            for (unsigned i = 0; i < 4; ++i) fprintf(stderr, " (%u,%u)", saturn.state.vdp1[12 + i * 4 + 1], saturn.state.vdp1[14 + i * 4 + 1]);
            for (unsigned i = 0; i < 4; ++i) fprintf(stderr, " g%u=%04x", i, (unsigned)(saturn.state.vdp1[0x100 + i * 2] << 8 | saturn.state.vdp1[0x101 + i * 2]));
            fprintf(stderr, "\n");
        }
        command_word(0x20, 0x8000);
        if (getenv("VDP1_CASE") && (unsigned)atoi(getenv("VDP1_CASE")) != t) continue;
        draw_and_flip();
        char name[64];
        snprintf(name, sizeof name, "random quad %u op%u g%u t%u", t, op, gouraud, textured);
        ok &= compare_vdp1_layer(v, name, 0);   // the rasterized framebuffer, not the compositor
    }
#undef RND
    return ok;
}

// The window mode draws into a window of the program, as the players do.
static SaturnVulkan *create_in_window(void)
{
    if (SDL_InitSubSystem(SDL_INIT_VIDEO)) return NULL;
    SDL_Window *window = SDL_CreateWindow("Saturn Vulkan parity", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                          960, 720, SDL_WINDOW_VULKAN);
    return window ? saturn_vulkan_create_window(window) : NULL;
}

int main(void)
{
    SaturnVulkan *v = getenv("DP_TEST_SATURN_VULKAN_WINDOW") ? create_in_window() : saturn_vulkan_create();
    if (!v) {
        fputs("Saturn Vulkan initialization failed\n", stderr);
        return 77;
    }

    // End the VDP1 list immediately except for the explicit sprite test.
    saturn.state.vdp1[0] = 0x80;
    fill(saturn.state.vdp2, sizeof saturn.state.vdp2);
    fill(saturn.state.cram, sizeof saturn.state.cram);
    int ok = compare(v, "display disabled", NULL);
    reg(0x00, 0x80e3);
    reg(0xac, 0x8007);
    reg(0xae, 0xffc0);
    ok &= compare(v, "per-line backdrop in high resolution", NULL);

    reg(0x00, 0x8000);
    reg(0x20, 0x050f);
    reg(0x2a, 0x0031);
    reg(0x2c, 0x0705);
    reg(0x30, 0x81f1);
    reg(0x32, 0x42c7);
    reg(0x34, 0xc13e);
    reg(0x36, 0x0000);
    reg(0x3a, 0x00e4);
    reg(0x3c, 0x7412);
    reg(0x40, 0x2712);
    reg(0x42, 0x203f);
    reg(0x70, 0x7f0);
    reg(0x74, 0x1f0);
    reg(0x92, 0x1f9);
    reg(0xe4, 0x3712);
    reg(0xf8, 0x0202);
    reg(0xfa, 0x0102);

    for (unsigned mode = 0; mode < 5; ++mode) {
        reg(0x0e, (mode % 3) << 12);
        reg(0x28, (mode << 4) | 0x1101);
        ok &= compare(v, "cell layers", NULL);
        reg(0x28, (mode << 4) | 0x1e0e);
        ok &= compare(v, "bitmap layers", NULL);
    }
    reg(0x00, 0x80e3);
    ok &= compare(v, "crop of high resolution bitmap layers", NULL);
    reg(0x00, 0x8000);

    reg(0x28, 0x1101);
    reg(0x9a, 0x3616);
    reg(0xa0, 3);
    reg(0xa2, 0x0400);
    reg(0xa4, 3);
    reg(0xa6, 0x0c00);
    ok &= compare(v, "cell layers with horizontal and vertical line scroll", NULL);
    reg(0x10, 0x4567);
    reg(0x12, 0xfeee);
    reg(0x18, 0x0123);
    reg(0x1a, 0xfeee);
    ok &= compare(v, "pattern-name VRAM bank selection", NULL);
    // No CP slot at all: the name reads zeroes, so the cell vanishes (transparent pen enabled here).
    reg(0x10, 0xeeee);
    reg(0x12, 0xffff);
    reg(0x18, 0xeeee);
    reg(0x1a, 0xffff);
    ok &= compare(v, "cell layer with no CP slot reads zeroes", NULL);
    reg(0x10, 0);
    reg(0x12, 0);
    reg(0x18, 0);
    reg(0x1a, 0);
    reg(0x9a, 0);
    reg(0x10, 0);
    reg(0x12, 0);
    reg(0x18, 0);
    reg(0x1a, 0);

    reg(0x110, 0x002f);
    reg(0x112, 0x002a);
    reg(0x114, 0x0020);
    reg(0x116, 0x01c0);
    reg(0x11a, 0x0100);
    reg(0x11e, 0x00ff);
    ok &= compare(v, "independent signed color offsets", NULL);
    reg(0x110, 0);

    reg(0x20, 0);
    reg(0xe0, 0x20);
    reg(0xf0, 0x07);
    // One diagonal VDP1 line ending at (3,3), then END.
    saturn.state.vdp1[0] = 0;
    saturn.state.vdp1[1] = 6;
    saturn.state.vdp1[6] = 0xfc;
    saturn.state.vdp1[7] = 0;
    saturn.state.vdp1[17] = 3;
    saturn.state.vdp1[19] = 3;
    saturn.state.vdp1[0x20] = 0x80;
    draw_and_flip();
    ok &= compare_vdp1(v, "diagonal line");
    ok &= compare(v, "VDP1 direct color composition", sprites);
    for (unsigned i = 0; i < 512 * 256; ++i) {
        const uint16_t expected = i % 513 == 0 && i / 513 < 4 ? 0xfc00 : 0;
        if (sprites[i] == expected) continue;
        fprintf(stderr, "VDP1 raw framebuffer differs at %u\n", i);
        ok = 0;
        break;
    }

    // CALL retains the first return address. Ignore low link bits and
    // sign-extend the 11-bit local origin and 13-bit drawing coordinates.
    memset(saturn.state.vdp1, 0, sizeof saturn.state.vdp1);
    command_word(0, 0x6000);
    command_word(2, 0x58 / 8);
    command_word(0x26, 0x801f);
    command_word(0x2c, 0x2003);
    command_word(0x30, 0x2003);
    command_word(0x40, 0x200a);
    command_word(0x42, 0x88 / 8);
    command_word(0x4c, 0x07ff);
    command_word(0x60, 0x8000);
    command_word(0x80, 0x7000);
    // Stop after the line via a jump to an invalid drawing opcode.
    command_word(0x20, 0x1006);
    command_word(0x22, 0xa0 / 8);
    command_word(0xa0, 0x000c);
    command_word(0xc0, 6);
    command_word(0xc6, 0xffff);
    command_word(0xcc, 1);
    command_word(0xd0, 1);
    command_word(0xe0, 0x8000);
    draw_and_flip();
    ok &= compare_vdp1(v, "aligned nested calls and coordinate widths");
    {
        const uint8_t *fb = saturn.state.framebuffer[saturn.state.vdp1_draw_fb ^ 1u];
        if (fb[0] || fb[1] || fb[4] != 0x80 || fb[5] != 0x1f) {
            fprintf(stderr, "VDP1 command decoding failed\n");
            ok = 0;
        }
    }

    memset(saturn.state.vdp1, 0, sizeof saturn.state.vdp1);
    command_word(4, 0x0028);
    command_word(8, 0x20);
    command_word(10, 0x0108);
    command_word(12, 32);
    command_word(14, 40);
    command_word(16, 7);
    command_word(18, 9);
    command_word(0x20, 0x8000);
    for (unsigned i = 0; i < 64; ++i) command_word(0x100 + i * 2, 0x83e0);
    static const unsigned anchor_rows[] = {40, 36, 31};
    for (unsigned i = 0; i < sizeof anchor_rows / sizeof *anchor_rows; ++i) {
        command_word(0, 0x0601 + i * 0x0400);
        memset(saturn.state.framebuffer, 0, sizeof saturn.state.framebuffer);   // each anchor starts clean:
        draw_and_flip();   // the Y-bounds check below reads absolute pixels around the sprite
        ok &= compare_vdp1(v, "scaled sprite vertical anchor");
        ok &= compare(v, "scaled sprite anchor bounds", sprites);
        const unsigned top = anchor_rows[i];
        if (sprites[(top - 1) * 512 + 32] || sprites[(top + 10) * 512 + 32] ||
            sprites[top * 512 + 32] != 0x83e0 || sprites[(top + 9) * 512 + 32] != 0x83e0) {
            fprintf(stderr, "VDP1 scaled sprite has incorrect Y bounds for anchor %u\n", i);
            ok = 0;
        }
    }

    memset(saturn.state.vdp1, 0, sizeof saturn.state.vdp1);
    // A clipped, distorted, textured quad with Gouraud shading and mesh.
    command_word(0, 9);
    command_word(20, 120);
    command_word(22, 100);
    command_word(0x20, 8);
    command_word(0x20 + 12, 8);
    command_word(0x20 + 14, 8);
    command_word(0x20 + 20, 80);
    command_word(0x20 + 22, 75);
    command_word(0x40, 2 | 0x10);
    command_word(0x40 + 4, 0x520 | 4);
    command_word(0x40 + 8, 0x20);
    command_word(0x40 + 10, 0x0210);
    static const unsigned points[] = { 2, 1, 89, 11, 72, 81, 11, 73 };
    for (unsigned i = 0; i < 8; ++i) command_word(0x40 + 12 + i * 2, points[i]);
    command_word(0x40 + 28, 0x100);
    for (unsigned i = 0; i < 16 * 16; ++i) command_word(0x100 + i * 2, 0x8000 | i * 113);
    for (unsigned i = 0; i < 4; ++i) command_word(0x800 + i * 2, 0x3333 + i * 876);
    command_word(0x60, 0x8000);
    draw_and_flip();
    ok &= compare_vdp1(v, "Gouraud textured quad with mesh and clipping");
    ok &= compare(v, "Gouraud textured quad with mesh and clipping", sprites);
    reg(0x04, 0x000c);
    reg(0x08, 0x01a0);
    reg(0x0a, 0x00e0);
    ok &= compare(v, "unchanged sprite layer and composed frame", sprites);
    reg(0x00, 0);
    ok &= compare(v, "display disabled after composition", sprites);
    reg(0x00, 0x8000);
    ok &= compare(v, "display restored using cached sprites", sprites);
    command_word(0x100 + 22 * 2, 0xf81f);
    draw_and_flip();
    ok &= compare(v, "changed sprite layer without VDP2 writes", sprites);
    command_word(0x40 + 4, 0x5a4);
    draw_and_flip();
    ok &= compare_vdp1(v, "slanted texture spans with end codes disabled");
    // High speed shrink: rows shorter than the 16-dot texture read the even or the odd columns (FBCR EOS).
    static const unsigned small[] = { 2, 1, 9, 2, 8, 12, 2, 11 };
    command_word(0x40 + 4, 0x15a4);
    for (unsigned i = 0; i < 8; ++i) command_word(0x40 + 12 + i * 2, small[i]);
    for (unsigned eos = 0; eos < 2; ++eos) {
        saturn.state.vdp1_regs[3] = eos ? 0x10 : 0;
        memset(saturn.state.framebuffer, 0, sizeof saturn.state.framebuffer);
        draw_and_flip();
        ok &= compare_vdp1(v, eos ? "high speed shrink, odd columns" : "high speed shrink, even columns");
    }
    saturn.state.vdp1_regs[3] = 0;
    // Collapse both edges to a single diagonal span, then reverse it.
    // The first step also covers (11,10) or (49,48), respectively.
    for (unsigned reverse = 0; reverse < 2; ++reverse) {
        memset(saturn.state.framebuffer, 0, sizeof saturn.state.framebuffer);
        command_word(0, 4);
        command_word(4, 0);
        command_word(6, 0x801f);
        command_word(32, 0x8000);
        for (unsigned i = 0; i < 4; ++i) {
            unsigned coord = ((i == 1 || i == 2) != reverse) ? 49 : 10;
            command_word(12 + i * 4, coord);
            command_word(14 + i * 4, coord);
        }
        draw_and_flip();
        const uint8_t *fb = saturn.state.framebuffer[saturn.state.vdp1_draw_fb ^ 1u];
        // Saturnus DrawLine AA: the squeezed pixel is (new x, old y) in both diagonal directions
        unsigned offset = 2 * (reverse ? 49 * 512 + 48 : 10 * 512 + 11);
        if (fb[offset] != 0x80 || fb[offset + 1] != 0x1f) {
            fprintf(stderr, "Missing diagonal neighbour (reverse=%u)\n", reverse);
            ok = 0;
        }
        ok &= compare_vdp1(v, reverse ? "ascending diagonal" : "descending diagonal");
    }
    // Regression: the automatic erase (SATURN_VDP1_ERASE) and the bus writes into the $05C80000 window
    // (SATURN_VDP1_WRITE) must keep the GPU slot in step with the machine's array.
    {
        // (a) a bus byte write survives the GPU round trip: the GPU list leaves the slot ahead of the CPU
        // array, the SH-2 stores one byte through $05C80000, then reads the buffer back.
        memset(saturn.state.framebuffer, 0, sizeof saturn.state.framebuffer);
        memset(saturn.state.vdp1, 0, sizeof saturn.state.vdp1);
        command_word(0, 2);                       // distorted sprite, opaque fill
        command_word(4, 0);
        command_word(6, 0x801f);                  // blue
        command_word(8, 0x20);
        command_word(10, 0x0108);
        command_word(12, 16); command_word(14, 16);
        command_word(16, 100); command_word(18, 40);
        command_word(20, 16); command_word(22, 60);
        command_word(24, 100); command_word(26, 60);
        command_word(0x20, 0x8000);
        saturn_vdp1_execute(&saturn);             // the software path's array
        const unsigned buffer = saturn.state.vdp1_draw_fb;
        static uint8_t software[sizeof saturn.state.framebuffer[0]];
        memcpy(software, saturn.state.framebuffer[buffer], sizeof software);
        memset(saturn.state.framebuffer[buffer], 0, sizeof software);   // the CPU array no longer knows the list
        saturn_vulkan_draw_vdp1(v, saturn.state.vdp1, buffer, 0, saturn.state.framebuffer[buffer]);
        saturn_vulkan_access_vdp1(v, buffer, saturn.state.framebuffer[buffer], SATURN_VDP1_WRITE);
        saturn.state.framebuffer[buffer][2 * (240 * 512 + 400)] = 0x5a;   // the byte the SH-2 stores
        software[2 * (240 * 512 + 400)] = 0x5a;
        saturn_vulkan_access_vdp1(v, buffer, saturn.state.framebuffer[buffer], SATURN_VDP1_READ);
        if (memcmp(saturn.state.framebuffer[buffer], software, sizeof software)) {
            fprintf(stderr, "VDP1 bus byte write lost by the GPU round trip\n");
            ok = 0;
        }
    }
    {
        // (b) the exchange path erases with SATURN_VDP1_ERASE: the slot stays resident, the deferred fill
        // lands before the next list, and a read returns the software picture (partial window included).
        memset(saturn.state.framebuffer, 0, sizeof saturn.state.framebuffer);
        memset(saturn.state.vdp1, 0, sizeof saturn.state.vdp1);
        command_word(0, 2);
        command_word(4, 0);
        command_word(6, 0x87ff);                  // white
        command_word(8, 0x20);
        command_word(10, 0x0108);
        command_word(12, 16); command_word(14, 30);
        command_word(16, 400); command_word(18, 100);
        command_word(20, 16); command_word(22, 200);
        command_word(24, 400); command_word(26, 200);
        command_word(0x20, 0x8000);
        saturn_vdp1_execute(&saturn);             // the list the slot holds when the erase arrives
        const unsigned buffer = saturn.state.vdp1_draw_fb;
        saturn_vulkan_draw_vdp1(v, saturn.state.vdp1, buffer, 0, saturn.state.framebuffer[buffer]);
        // The exchange: erase rows 0..127 only, then the CPU fill of the same window.
        saturn_vulkan_erase_vdp1(v, buffer, 0, 127, 0, 512, 0, 0x1234);
        saturn_vulkan_access_vdp1(v, buffer, saturn.state.framebuffer[buffer], SATURN_VDP1_ERASE);
        for (unsigned y = 0; y < 128; ++y)
            for (unsigned x = 0; x < 512; ++x) {
                saturn.state.framebuffer[buffer][(y * 512 + x) * 2] = 0x12;
                saturn.state.framebuffer[buffer][(y * 512 + x) * 2 + 1] = 0x34;
            }
        // The next list draws over the erased top half; rows 128..200 keep the list around the erase.
        memset(saturn.state.vdp1, 0, sizeof saturn.state.vdp1);
        command_word(0, 2);
        command_word(4, 0);
        command_word(6, 0x80f8);                  // green
        command_word(8, 0x20);
        command_word(10, 0x0108);
        command_word(12, 32); command_word(14, 32);
        command_word(16, 200); command_word(18, 60);
        command_word(20, 32); command_word(22, 90);
        command_word(24, 200); command_word(26, 90);
        command_word(0x20, 0x8000);
        saturn_vulkan_draw_vdp1(v, saturn.state.vdp1, buffer, 0, saturn.state.framebuffer[buffer]);
        saturn_vdp1_execute(&saturn);             // the software picture: erase fill + second list
        static uint8_t pulled[sizeof saturn.state.framebuffer[0]];
        memset(pulled, 0xa5, sizeof pulled);
        saturn_vulkan_access_vdp1(v, buffer, pulled, SATURN_VDP1_READ);
        if (memcmp(pulled, saturn.state.framebuffer[buffer], sizeof pulled)) {
            fprintf(stderr, "VDP1 erase replay differs from the software picture\n");
            unsigned shown = 0;
            for (unsigned i = 0; shown < 12 && i < sizeof pulled; ++i)
                if (pulled[i] != saturn.state.framebuffer[buffer][i]) {
                    fprintf(stderr, "  (%u,%u) gpu %02x cpu %02x\n", (i / 2) % 512, (i / 2) / 512, pulled[i],
                            saturn.state.framebuffer[buffer][i]);
                    ++shown;
                }
            ok = 0;
        }
    }
    {
        // (c) a declined GPU list: the software walk follows, and a read must return the software picture,
        // not the stale GPU slot.
        memset(saturn.state.framebuffer, 0, sizeof saturn.state.framebuffer);
        memset(saturn.state.vdp1, 0, sizeof saturn.state.vdp1);
        command_word(0, 2);
        command_word(4, 0);
        command_word(6, 0x801f);                  // blue, top left
        command_word(8, 0x20);
        command_word(10, 0x0108);
        command_word(12, 16); command_word(14, 16);
        command_word(16, 100); command_word(18, 40);
        command_word(20, 16); command_word(22, 60);
        command_word(24, 100); command_word(26, 60);
        command_word(0x20, 0x8000);
        const unsigned buffer = saturn.state.vdp1_draw_fb;
        saturn_vulkan_draw_vdp1(v, saturn.state.vdp1, buffer, 0, saturn.state.framebuffer[buffer]);
        // The video device declines: the runtime emits WRITE, the software rasteriser walks the next list.
        saturn_vulkan_access_vdp1(v, buffer, saturn.state.framebuffer[buffer], SATURN_VDP1_WRITE);
        memset(saturn.state.vdp1, 0, sizeof saturn.state.vdp1);
        command_word(0, 2);
        command_word(4, 0);
        command_word(6, 0x87ff);                  // white, bottom right
        command_word(8, 0x20);
        command_word(10, 0x0108);
        command_word(12, 300); command_word(14, 150);
        command_word(16, 480); command_word(18, 170);
        command_word(20, 300); command_word(22, 200);
        command_word(24, 480); command_word(26, 200);
        command_word(0x20, 0x8000);
        saturn_vdp1_execute(&saturn);             // the software picture the declined walk produces
        static uint8_t declined[sizeof saturn.state.framebuffer[0]];
        memcpy(declined, saturn.state.framebuffer[buffer], sizeof declined);
        saturn_vulkan_access_vdp1(v, buffer, saturn.state.framebuffer[buffer], SATURN_VDP1_READ);
        if (memcmp(saturn.state.framebuffer[buffer], declined, sizeof declined)) {
            fprintf(stderr, "VDP1 declined list: the read returned the stale GPU slot\n");
            ok = 0;
        }
    }
    ok &= quad_fuzz(v);
    ok &= compositor_tests(v);
    ok &= rotation_tests(v);
    ok &= mosaic_tests(v);
    // A raster interrupt changes the backdrop halfway through the field.
    // The following VBlank restores the first color for the next field.
    memset(&saturn, 0, sizeof saturn);
    saturn_reset(&saturn, 0x06004000, 0x06008000);
    reg(0, 0x8000);
    vram_word(0, 0x001f);
    vram_word(2, 0x03e0);
    unsigned lc = saturn_line_cycles(&saturn);
    saturn_devices_tick(&saturn, 112 * lc);
    reg(0xae, 1);
    saturn_devices_tick(&saturn, 128 * lc);
    reg(0xae, 0);
    unsigned width, height;
    if (!saturn_vulkan_render(v, &saturn, NULL, gpu, &width, &height) ||
        width != 320 || height != 224 || gpu[111 * width] != 0xfff80000u ||
        gpu[112 * width] != 0xff00f800u) {
        fprintf(stderr, "VDP2 scanline backdrop switch failed: %08x %08x\n",
                gpu[111 * 320], gpu[112 * 320]);
        ok = 0;
    }
    saturn_vulkan_close(v);
    return ok ? 0 : 1;
}
