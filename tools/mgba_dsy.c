// mgba_dsy: Game Boy Advance reference producer.  Replays a pad file on the libmgba built for BizHawk (libmgba.dll.so, loaded at run
// time) and writes one DRP1 frame per emulated frame, in the layout of gba_view.h; `desync ingest OUT.drp OUT.dsy --aligned` makes the capture.
// REF_EVLOG* switch the event log on (services, their return and their cost, interrupts).
//   usage: mgba_dsy LIBMGBA ROM BIOS PAD OUT.drp FIRST LAST [--skip-bios] [--save KIND] [--ppm DIR EVERY]
// Frames are numbered from 1, the count of completed ones.
// PAD: one little-endian u16 per frame (A B Select Start Right Left Up Down R L).  OUT.drp may be "-" (pictures only).
#include "dsy4/drp_out.h"
#include "dsy4/evlog.h"
#include "gba_view.h"
#include <dlfcn.h>
#include <stdlib.h>
typedef struct { int save, hardware; uint32_t idle_loop; uint8_t vba_bugs, detect_poke; } Overrides;
static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f);
    uint8_t *b = malloc(*n + 1); if (!b || fread(b, 1, *n, f) != *n) { perror(path); exit(2); }
    fclose(f); return b;
}
static void on_input(void) {}
static uint32_t u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t u16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

// Events: the library calls back before each instruction.
static struct { DpEvLog *log; void *core, **memory; size_t rom_n; int (*offset)(void *); void (*registers)(void *, uint32_t *); uint64_t frame, base; uint32_t pc; GbaCalls calls; GbaExec exec; } ev;
// BizHawk 2.9.1 gives the time since power on instead of the offset within the frame.
static int64_t (*global_time)(void *);
static int since_frame(void *core) { return (int)(global_time(core) - (int64_t)ev.base); }
static void on_call(void *none, unsigned kind, uint32_t a, uint32_t b, uint32_t v) {
    (void)none;
    if (dp_evlog_wants(ev.log, kind, ev.frame)) dp_evlog_emit(ev.log, ev.frame, (uint64_t)ev.offset(ev.core), 0, kind, ev.pc, a, b, v);
}
static void on_instruction(uint32_t pc) {
    if (global_time) { uint32_t r[18]; ev.registers(ev.core, r); pc += r[16] & 32 ? 2 : 4; }   // BizHawk 2.9.1 names the address before
    const uint32_t at = pc & 0x1ffffff; const uint8_t *io = ev.memory[3]; const int cart = pc >> 27 == 1 && at + 4 <= ev.rom_n;
    const uint32_t op = cart ? u32((const uint8_t *)ev.memory[7] + at) : 0;
    ev.pc = pc;
    if (dp_evlog_wants(ev.log, GBA_EV_EXEC, ev.frame)) {
        uint32_t r[18], cost; ev.registers(ev.core, r); GbaExec done;
        const uint8_t *from = cart ? (const uint8_t *)ev.memory[7] + at : pc >> 24 == 3 ? (const uint8_t *)ev.memory[2] + (pc & 0x7ffc) + (pc & 2) : pc >> 24 == 2 ? (const uint8_t *)ev.memory[1] + (pc & 0x3fffe) : NULL;
        const uint32_t code = !from ? 0 : r[16] & 32 ? u16(from) : u32(from);
        if (gba_exec_step(&ev.exec, pc, code, ev.base + (uint64_t)ev.offset(ev.core), &done, &cost)) dp_evlog_emit(ev.log, ev.frame, (uint64_t)ev.offset(ev.core), 0, GBA_EV_EXEC, done.pc, done.op, pc, cost);
    } else ev.exec.known = 0;
    if (pc != 0x18 && (op & 0xff00) != 0xdf00 && (op >> 24 & 15) != 15 && !(ev.calls.depth && ev.calls.call[ev.calls.depth - 1].back == pc)) return;
    uint32_t r[18]; ev.registers(ev.core, r);
    gba_calls_step(&ev.calls, pc, r[16], op, r, u16(io + 0x200) | u16(io + 0x202) << 16, ev.base + (uint64_t)ev.offset(ev.core));
}
// What only the save state shows: the banked registers, the reload values of the timers, the running addresses of the channels.
static void from_state(GbaView *v, const uint8_t *s) {
    static const uint8_t modes[6] = { 0x1f, 0x11, 0x12, 0x13, 0x17, 0x1b };
    static const uint32_t sizes[6] = { 0, 0x8000, 0x10000, 0x20000, 0x2000, 0x200 };
    const uint32_t *r = v->regs, mode = v->cpsr & 31; const uint8_t *bank = s + 0x70, *spsr = s + 0x118;   // sp, lr, r8-r12 for each mode
    for (int i = 0; i < 5; i++) { v->banks[i] = mode == 0x11 ? u32(bank + 8 + 4 * i) : r[8 + i]; v->banks[5 + i] = mode == 0x11 ? r[8 + i] : u32(bank + 28 + 8 + 4 * i); }
    for (int i = 0; i < 6; i++) {
        const int live = mode == modes[i] || (!i && mode == 0x10);
        for (int j = 0; j < 2; j++) v->banks[10 + 2 * i + j] = live ? r[13 + j] : u32(bank + 28 * i + 4 * j);
        if (i) v->banks[21 + i] = live ? u32(s + 0x64) : u32(spsr + 4 * i);
    }
    for (int i = 0; i < 4; i++) {
        const uint8_t *io = s + 0x400 + 0xb0 + 12 * i, *t = s + 0x200 + 20 * i, *run = s + 0x250 + 16 * i;
        v->dma[i].source = u32(io); v->dma[i].dest = u32(io + 4); v->dma[i].count = u16(io + 8); v->dma[i].control = u16(io + 10);
        v->dma[i].read = u32(run); v->dma[i].write = u32(run + 4);
        v->timer[i].reload = u16(t); v->timer[i].control = u16(s + 0x502 + 4 * i);
    }
    const uint32_t kind = s[0x2e0]; v->save_size = kind < 6 ? sizes[kind] : 0;
    v->irq[4] = u32(s + 0x310) >> 31;
}
static void on_rumble(int on) { (void)on; }
static void picture(const char *dir, int frame, const uint32_t *px) {
    char p[1024]; snprintf(p, sizeof p, "%s/%06d.ppm", dir, frame);
    FILE *f = fopen(p, "wb"); if (!f) { perror(p); exit(2); }
    fputs("P6\n240 160\n255\n", f);
    for (int i = 0; i < 240 * 160; i++) for (int c = 0; c < 15; c += 5) fputc((int)((px[i] >> c & 31) * 255 / 31), f);
    fclose(f);
}
int main(int argc, char **argv) {
    if (argc < 8) { fprintf(stderr, "usage: mgba_dsy LIBMGBA ROM BIOS PAD OUT.drp FIRST LAST [--skip-bios] [--save KIND] [--ppm DIR EVERY]\n"); return 2; }
    size_t rom_n, bios_n, pad_n; uint8_t *rom = slurp(argv[2], &rom_n), *bios = slurp(argv[3], &bios_n), *pad = slurp(argv[4], &pad_n);
    int first = atoi(argv[6]), last = atoi(argv[7]), skip = 0, every = 0; const char *dir = NULL;
    Overrides ov = { -1, 128 | 256 | 512 | 1024, 0xffffffffu, 0, 0 };   // save type, hardware and idle loops left to the library
    for (int i = 8; i < argc; i++) {
        if (!strcmp(argv[i], "--skip-bios")) skip = 1;
        else if (!strcmp(argv[i], "--save") && i + 1 < argc) ov.save = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ppm") && i + 2 < argc) { dir = argv[++i]; every = atoi(argv[++i]); }
        else { fprintf(stderr, "mgba_dsy: unknown option %s\n", argv[i]); return 2; }
    }
    if (bios_n != 0x4000) { fprintf(stderr, "mgba_dsy: %s is not a 16 KiB BIOS\n", argv[3]); return 2; }
    dlopen("libm.so.6", RTLD_NOW | RTLD_GLOBAL);   // the library uses it without naming it
    void *h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL | RTLD_DEEPBIND);
    if (!h) { fprintf(stderr, "%s\n", dlerror()); return 2; }
#define SYM(type, name, args) type (*name) args = (type (*) args)dlsym(h, #name); if (!name) { fprintf(stderr, "mgba_dsy: %s not found\n", #name); return 2; }
    SYM(void *, BizCreate, (void *, void *, int, Overrides *, uint8_t))
    SYM(uint8_t, BizAdvance, (void *, uint16_t, uint32_t *, int *, short *, int64_t, int16_t, int16_t, int16_t, uint8_t, int *))
    SYM(void, BizGetMemoryAreas, (void *, void **))
    SYM(void, BizGetRegisters, (void *, uint32_t *))
    SYM(void, BizSetInputCallback, (void *, void (*)(void)))
    SYM(void, BizSetPalette, (void *, uint32_t *))
    SYM(uint8_t, BizStartGetState, (void *, void **, int *))
    SYM(void, BizFinishGetState, (void *, uint8_t *, int))
    SYM(int, BizGetSaveRam, (void *, uint8_t *, int))
    SYM(uint8_t, BizReadBus, (void *, uint32_t))
    SYM(void, BizSetExecCallback, (void *, void (*)(uint32_t)))
    // Newer than BizHawk 2.9.1: without them a movie still replays.
    void (*BizSetRumbleCallback)(void *, void (*)(int)) = (void (*)(void *, void (*)(int)))dlsym(h, "BizSetRumbleCallback");
    int (*BizGetCallbackCycleOffset)(void *) = (int (*)(void *))dlsym(h, "BizGetCallbackCycleOffset");
    if (!BizGetCallbackCycleOffset && (global_time = (int64_t (*)(void *))dlsym(h, "BizGetGlobalTime"))) BizGetCallbackCycleOffset = since_frame;
    void *g = BizCreate(bios, rom, (int)rom_n, &ov, (uint8_t)skip);
    if (!g) { fprintf(stderr, "mgba_dsy: the library refused the cartridge\n"); return 2; }
    BizSetInputCallback(g, on_input); if (BizSetRumbleCallback) BizSetRumbleCallback(g, on_rumble);
    static uint32_t color[65536];   // each BGR555 value stands for itself
    for (unsigned i = 0; i < 65536; i++) color[i] = i;
    BizSetPalette(g, color);
    FILE *out = strcmp(argv[5], "-") ? fopen(argv[5], "wb") : NULL;
    if (out) drp_head(out); else if (strcmp(argv[5], "-")) { perror(argv[5]); return 2; }
    void *a[9] = { 0 }; BizGetMemoryAreas(g, a);   // bios, ewram, iwram, io, palette, vram, oam, rom, save
    ev.log = dp_evlog_open("REF_", "gba", gba_events_declared, GBA_EV_COUNT);
    if (ev.log && !BizGetCallbackCycleOffset) { fprintf(stderr, "mgba_dsy: this library cannot date the events; REF_EVLOG refused\n"); return 2; }
    if (ev.log) {
        ev.core = g; ev.memory = a; ev.rom_n = rom_n; ev.offset = BizGetCallbackCycleOffset; ev.registers = BizGetRegisters; ev.calls.emit = on_call;
        BizSetExecCallback(g, on_instruction);
    }
    const char *want = getenv("DEEPEEL_REF_SCREEN"); const int shown = want && *want == '1';
    static uint8_t state[1 << 20], saved[0x20100];
    static uint32_t px[240 * 160]; static short snd[16384]; long lagged = 0; static GbaView v;
    for (int f = 0; f <= last; f++) {
        uint16_t keys = (size_t)f * 2 + 1 < pad_n ? (uint16_t)(pad[2 * f] | pad[2 * f + 1] << 8) : 0;
        int samples = 8192, cycles = 0;
        ev.frame = (uint64_t)f + 1;
        if (global_time) ev.base = (uint64_t)global_time(g);
        uint8_t lag = BizAdvance(g, keys, px, &samples, snd, 1262304000 + f / 60, 0, 0, 0, 155, &cycles);
        lagged += lag; if (!global_time) ev.base += (uint64_t)cycles;
        if (dir && every > 0 && f % every == 0) picture(dir, f, px);
        if (!out || f < first) continue;
        uint32_t r[18] = { 0 }; BizGetRegisters(g, r);
        const uint8_t *io = a[3];
#define IO(at) (uint32_t)(io[at] | io[(at) + 1] << 8)
        v.absent = GBA_NO_AFFINE | GBA_NO_WAVE | GBA_NO_FIFO | GBA_NO_BEAM;
        v.wram = a[1]; v.iwram = a[2]; v.palette = a[4]; v.vram = a[5]; v.oam = a[6];
        memcpy(v.regs, r, sizeof v.regs); v.cpsr = r[16];
        void *held; int size;
        if (!BizStartGetState(g, &held, &size) || size > (int)sizeof state) { fprintf(stderr, "mgba_dsy: no state at frame %d\n", f + 1); return 2; }
        BizFinishGetState(held, state, size); from_state(&v, state);
        BizGetSaveRam(g, saved, sizeof saved); v.save = saved;
        for (unsigned i = 0; i < 4; i++) v.timer[i].counter = BizReadBus(g, 0x4000100 + 4 * i) | (uint32_t)BizReadBus(g, 0x4000101 + 4 * i) << 8;
        for (unsigned i = 0; i < 0x2c; i++) v.lcd_regs[i] = (uint16_t)IO(2 * i);
        for (unsigned i = 0; i < 20; i++) v.sound_regs[i] = (uint16_t)IO(0x60 + 2 * i);
        v.irq[0] = IO(0x200); v.irq[1] = IO(0x202); v.irq[2] = IO(0x208); v.irq[3] = IO(0x204); v.irq[5] = IO(0x128);
        v.keys[0] = ~keys & 1023u; v.keys[1] = IO(0x132);
        v.frame_info[0] = (uint32_t)cycles; v.frame_info[1] = lag;
        for (int i = 0; i < 160 * 240; i++) v.screen[i] = (uint16_t)px[i] & 0x7fff;
        const char *names[GBA_VIEW_DOMAINS + 1]; const void *data[GBA_VIEW_DOMAINS + 1]; uint32_t len[GBA_VIEW_DOMAINS + 1];
        unsigned n = gba_view_list(&v, names, data, len);
        if (shown) {   // a watch window: u16 width, u16 height, 0xRRGGBB
            static uint32_t tile[1 + 240 * 160];
            tile[0] = 240u | 160u << 16;
            for (int i = 0; i < 160 * 240; i++) {
                const uint32_t c = v.screen[i], red = c & 31, green = c >> 5 & 31, blue = c >> 10;
                tile[1 + i] = (red << 3 | red >> 2) << 16 | (green << 3 | green >> 2) << 8 | (blue << 3 | blue >> 2);
            }
            names[n] = "@screen"; data[n] = tile; len[n++] = sizeof tile;
        }
        drp_frame(out, (uint32_t)f + 1, n, names, data, len);
    }
    dp_evlog_close(ev.log);
    if (out && fclose(out)) { perror(argv[5]); return 2; }
    fprintf(stderr, "mgba_dsy: %d frames, %ld lagged\n", last + 1, lagged);
    return 0;
}
