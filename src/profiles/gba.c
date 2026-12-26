// Game Boy Advance: everything deepeel declares about it: the tooling row (platforms.h), where its exploration
// departs from the common defaults, and its hardware map.
#include "profile.h"

const DpPlatInfo dp_info_gba = {
    .id = "gba",
    .cli = { "gba", "explore" },
    .exts = " .gba .agb ",
    .infer_exts = " .gba .agb ",
    .systems = "GBA",
    .native_system = "gba",
    .scout = DP_SCOUT_FILMS,
    .movie_platforms = " GBA ",
    .map_opt = "--code", .map_ext = ".code",
    .profile_opt = "--ram-profile", .profile_ext = "ram", .map_profile = 1,   // code copied to RAM by one run and not by another
    // a frame is up to 280896 cycles; the ARM encodings are dense: speculative disassembly is noise; an interrupt is
    // taken at once, so there is one delivery point
    .explore = { .visits = 2000000, .path_steps = 500000, .total = 400000000ull,
                 .flags = DP_X_NO_SPEC | DP_X_PACK_STATES | DP_X_NO_IRQ_JITTER | DP_X_LEAN_SESSIONS },
};

#include "../platform/platform.h"
#include "../platform/gba/gba_platform.h"

static const DpIoReg gba_io[] = {
    { 0x04000000, 0x04000001, "DISPCNT", "video", 3, DP_IMPL_MODELLED },
    { 0x04000002, 0x04000003, "GREENSWP", "video", 3, DP_IMPL_MODELLED },
    { 0x04000004, 0x04000005, "DISPSTAT", "video", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0x04000006, 0x04000007, "VCOUNT", "video", 1, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0x04000008, 0x04000009, "BG0CNT", "video", 3, DP_IMPL_MODELLED },
    { 0x0400000A, 0x0400000B, "BG1CNT", "video", 3, DP_IMPL_MODELLED },
    { 0x0400000C, 0x0400000D, "BG2CNT", "video", 3, DP_IMPL_MODELLED },
    { 0x0400000E, 0x0400000F, "BG3CNT", "video", 3, DP_IMPL_MODELLED },
    { 0x04000010, 0x04000011, "BG0HOFS", "video", 2, DP_IMPL_MODELLED },
    { 0x04000012, 0x04000013, "BG0VOFS", "video", 2, DP_IMPL_MODELLED },
    { 0x04000014, 0x04000015, "BG1HOFS", "video", 2, DP_IMPL_MODELLED },
    { 0x04000016, 0x04000017, "BG1VOFS", "video", 2, DP_IMPL_MODELLED },
    { 0x04000018, 0x04000019, "BG2HOFS", "video", 2, DP_IMPL_MODELLED },
    { 0x0400001A, 0x0400001B, "BG2VOFS", "video", 2, DP_IMPL_MODELLED },
    { 0x0400001C, 0x0400001D, "BG3HOFS", "video", 2, DP_IMPL_MODELLED },
    { 0x0400001E, 0x0400001F, "BG3VOFS", "video", 2, DP_IMPL_MODELLED },
    { 0x04000020, 0x04000021, "BG2PA", "video", 2, DP_IMPL_MODELLED },
    { 0x04000022, 0x04000023, "BG2PB", "video", 2, DP_IMPL_MODELLED },
    { 0x04000024, 0x04000025, "BG2PC", "video", 2, DP_IMPL_MODELLED },
    { 0x04000026, 0x04000027, "BG2PD", "video", 2, DP_IMPL_MODELLED },
    { 0x04000028, 0x0400002B, "BG2X", "video", 2, DP_IMPL_MODELLED },
    { 0x0400002C, 0x0400002F, "BG2Y", "video", 2, DP_IMPL_MODELLED },
    { 0x04000030, 0x04000031, "BG3PA", "video", 2, DP_IMPL_MODELLED },
    { 0x04000032, 0x04000033, "BG3PB", "video", 2, DP_IMPL_MODELLED },
    { 0x04000034, 0x04000035, "BG3PC", "video", 2, DP_IMPL_MODELLED },
    { 0x04000036, 0x04000037, "BG3PD", "video", 2, DP_IMPL_MODELLED },
    { 0x04000038, 0x0400003B, "BG3X", "video", 2, DP_IMPL_MODELLED },
    { 0x0400003C, 0x0400003F, "BG3Y", "video", 2, DP_IMPL_MODELLED },
    { 0x04000040, 0x04000041, "WIN0H", "video", 2, DP_IMPL_MODELLED },
    { 0x04000042, 0x04000043, "WIN1H", "video", 2, DP_IMPL_MODELLED },
    { 0x04000044, 0x04000045, "WIN0V", "video", 2, DP_IMPL_MODELLED },
    { 0x04000046, 0x04000047, "WIN1V", "video", 2, DP_IMPL_MODELLED },
    { 0x04000048, 0x04000049, "WININ", "video", 3, DP_IMPL_MODELLED },
    { 0x0400004A, 0x0400004B, "WINOUT", "video", 3, DP_IMPL_MODELLED },
    { 0x0400004C, 0x0400004D, "MOSAIC", "video", 2, DP_IMPL_MODELLED },
    { 0x04000050, 0x04000051, "BLDCNT", "video", 3, DP_IMPL_MODELLED },
    { 0x04000052, 0x04000053, "BLDALPHA", "video", 3, DP_IMPL_MODELLED },
    { 0x04000054, 0x04000055, "BLDY", "video", 2, DP_IMPL_MODELLED },
    { 0x04000060, 0x04000061, "SOUND1CNT_L", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000062, 0x04000063, "SOUND1CNT_H", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000064, 0x04000065, "SOUND1CNT_X", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000068, 0x04000069, "SOUND2CNT_L", "sound", 3, DP_IMPL_MODELLED },
    { 0x0400006C, 0x0400006D, "SOUND2CNT_H", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000070, 0x04000071, "SOUND3CNT_L", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000072, 0x04000073, "SOUND3CNT_H", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000074, 0x04000075, "SOUND3CNT_X", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000078, 0x04000079, "SOUND4CNT_L", "sound", 3, DP_IMPL_MODELLED },
    { 0x0400007C, 0x0400007D, "SOUND4CNT_H", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000080, 0x04000081, "SOUNDCNT_L", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000082, 0x04000083, "SOUNDCNT_H", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000084, 0x04000085, "SOUNDCNT_X", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000088, 0x04000089, "SOUNDBIAS", "sound", 3, DP_IMPL_MODELLED },
    { 0x04000090, 0x0400009F, "WAVE_RAM", "sound", 3, DP_IMPL_WINDOW | DP_IMPL_MODELLED },
    { 0x040000A0, 0x040000A3, "FIFO_A", "sound", 2, DP_IMPL_MODELLED },
    { 0x040000A4, 0x040000A7, "FIFO_B", "sound", 2, DP_IMPL_MODELLED },
    { 0x040000B0, 0x040000B3, "DMA0SAD", "dma", 2, DP_IMPL_DMA_SRC | DP_IMPL_MODELLED },
    { 0x040000B4, 0x040000B7, "DMA0DAD", "dma", 2, DP_IMPL_MODELLED },
    { 0x040000B8, 0x040000B9, "DMA0CNT_L", "dma", 2, DP_IMPL_MODELLED },
    { 0x040000BA, 0x040000BB, "DMA0CNT_H", "dma", 3, DP_IMPL_DMA_SRC | DP_IMPL_MODELLED },
    { 0x040000BC, 0x040000BF, "DMA1SAD", "dma", 2, DP_IMPL_DMA_SRC | DP_IMPL_MODELLED },
    { 0x040000C0, 0x040000C3, "DMA1DAD", "dma", 2, DP_IMPL_MODELLED },
    { 0x040000C4, 0x040000C5, "DMA1CNT_L", "dma", 2, DP_IMPL_MODELLED },
    { 0x040000C6, 0x040000C7, "DMA1CNT_H", "dma", 3, DP_IMPL_DMA_SRC | DP_IMPL_MODELLED },
    { 0x040000C8, 0x040000CB, "DMA2SAD", "dma", 2, DP_IMPL_DMA_SRC | DP_IMPL_MODELLED },
    { 0x040000CC, 0x040000CF, "DMA2DAD", "dma", 2, DP_IMPL_MODELLED },
    { 0x040000D0, 0x040000D1, "DMA2CNT_L", "dma", 2, DP_IMPL_MODELLED },
    { 0x040000D2, 0x040000D3, "DMA2CNT_H", "dma", 3, DP_IMPL_DMA_SRC | DP_IMPL_MODELLED },
    { 0x040000D4, 0x040000D7, "DMA3SAD", "dma", 2, DP_IMPL_DMA_SRC | DP_IMPL_MODELLED },
    { 0x040000D8, 0x040000DB, "DMA3DAD", "dma", 2, DP_IMPL_MODELLED },
    { 0x040000DC, 0x040000DD, "DMA3CNT_L", "dma", 2, DP_IMPL_MODELLED },
    { 0x040000DE, 0x040000DF, "DMA3CNT_H", "dma", 3, DP_IMPL_DMA_SRC | DP_IMPL_MODELLED },
    { 0x04000100, 0x04000101, "TM0CNT_L", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0x04000102, 0x04000103, "TM0CNT_H", "timer", 3, DP_IMPL_MODELLED },
    { 0x04000104, 0x04000105, "TM1CNT_L", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0x04000106, 0x04000107, "TM1CNT_H", "timer", 3, DP_IMPL_MODELLED },
    { 0x04000108, 0x04000109, "TM2CNT_L", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0x0400010A, 0x0400010B, "TM2CNT_H", "timer", 3, DP_IMPL_MODELLED },
    { 0x0400010C, 0x0400010D, "TM3CNT_L", "timer", 3, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0x0400010E, 0x0400010F, "TM3CNT_H", "timer", 3, DP_IMPL_MODELLED },
    { 0x04000120, 0x04000121, "SIOMULTI0", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000122, 0x04000123, "SIOMULTI1", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000124, 0x04000125, "SIOMULTI2", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000126, 0x04000127, "SIOMULTI3", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000128, 0x04000129, "SIOCNT", "serial", 3, DP_IMPL_MODELLED },
    { 0x0400012A, 0x0400012B, "SIOMLT_SEND", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000130, 0x04000131, "KEYINPUT", "input", 1, DP_IMPL_EVENT | DP_IMPL_MODELLED },
    { 0x04000132, 0x04000133, "KEYCNT", "input", 3, DP_IMPL_MODELLED },
    { 0x04000134, 0x04000135, "RCNT", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000140, 0x04000141, "JOYCNT", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000150, 0x04000153, "JOY_RECV", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000154, 0x04000157, "JOY_TRANS", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000158, 0x04000159, "JOYSTAT", "serial", 3, DP_IMPL_MODELLED },
    { 0x04000200, 0x04000201, "IE", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0x04000202, 0x04000203, "IF", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0x04000204, 0x04000205, "WAITCNT", "sys", 3, DP_IMPL_MODELLED },
    { 0x04000208, 0x04000209, "IME", "interrupt", 3, DP_IMPL_IRQ | DP_IMPL_MODELLED },
    { 0x04000300, 0x04000300, "POSTFLG", "sys", 3, DP_IMPL_MODELLED },
    { 0x04000301, 0x04000301, "HALTCNT", "sys", 2, DP_IMPL_MODELLED },
    { 0x04000800, 0x04000803, "MEMCTRL", "sys", 3, DP_IMPL_MODELLED },
};
#define GBA_IO_N (int)(sizeof gba_io / sizeof gba_io[0])

#define Q(b, n) { (b), 0x18, n }
static const DpIrq gba_irqs[] = {
    Q(0, "VBLANK"), Q(1, "HBLANK"), Q(2, "VCOUNT"), Q(3, "TIMER0"), Q(4, "TIMER1"), Q(5, "TIMER2"), Q(6, "TIMER3"), Q(7, "SERIAL"), Q(8, "DMA0"), Q(9, "DMA1"), Q(10, "DMA2"), Q(11, "DMA3"), Q(12, "KEYPAD"), Q(13, "GAMEPAK"),
};

static int gba_find(uint32_t a) {
    if (a >> 24 != 4) return -1;
    int lo = 0, hi = GBA_IO_N - 1;   // the table is sorted by address
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (a < gba_io[mid].lo) hi = mid - 1;
        else if (a > gba_io[mid].hi) lo = mid + 1;
        else return mid;
    }
    return -1;
}

const DpPlatform *dp_platform_gba(void) {
    static const DpPlatform p = {
        .name = "gba", .io_regs = gba_io, .io_reg_count = GBA_IO_N,
        .irqs = gba_irqs, .irq_count = (int)(sizeof gba_irqs / sizeof gba_irqs[0]), .find = gba_find,
    };
    return &p;
}
