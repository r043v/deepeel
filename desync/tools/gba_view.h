// gba_view.h: the observable state of a Game Boy Advance, in one layout for every emulator.  A producer fills a GbaView from its own
// variables and names nothing itself, so two captures always carry the same domains, sizes and units; a part an emulator does not
// expose is named in `absent`.  The event kinds of the cycle log (dsy4/evlog.h) are declared here for the same reason.
#pragma once
#include <stdint.h>

enum {   // the parts an emulator may not show
    GBA_NO_BANKS = 1, GBA_NO_AFFINE = 2, GBA_NO_WAVE = 4, GBA_NO_FIFO = 8, GBA_NO_DMA = 16, GBA_NO_TIMER = 32, GBA_NO_BEAM = 64
};
typedef struct {
    uint32_t absent;            // GBA_NO_*
    const uint8_t *wram, *iwram, *vram, *palette, *oam, *save;   // 256K, 32K, 96K, 1K, 1K, save_size bytes
    uint32_t save_size;
    uint32_t regs[16], cpsr;    // r15 is the address of the next instruction, never the pipelined one
    // User r8-r12 then FIQ r8-r12; r13 r14 of USR FIQ IRQ SVC ABT UND; SPSR of FIQ IRQ SVC ABT UND
    uint32_t banks[27];
    uint16_t lcd_regs[0x2c];    // $00-$56 as written, write-only registers included, less the bits the console does not have
    int32_t lcd_affine[4];      // running X Y of BG2, X Y of BG3
    uint16_t sound_regs[20];    // $60-$86, as read
    uint8_t sound_wave[32];     // bank 0, bank 1
    uint8_t sound_fifo[2][36];  // count, current sample, two zeroes, then the bytes waiting, oldest first
    struct { uint32_t source, dest, count, control, read, write; } dma[4];   // programmed, then running
    struct { uint32_t counter, reload, control; } timer[4];
    uint32_t irq[6];            // IE IF IME WAITCNT, halted, serial control
    uint32_t keys[2];           // KEYINPUT KEYCNT
    uint32_t beam[2];           // line, cycle in the line (1232 a line)
    uint32_t frame_info[2];     // cycles since the last capture, 1 when the program did not read the pad
    uint16_t screen[160 * 240]; // BGR555
} GbaView;

// The bits each display register holds: an emulator may keep the others as written, or drop them, and nothing depends on them
static inline void gba_view_settle(GbaView *v) {
    static const uint16_t held[0x2c] = {
        0xffff, 1, 0xff3f, 0xff, 0xdfff, 0xdfff, 0xffff, 0xffff, 511, 511, 511, 511, 511, 511, 511, 511,
        0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0x0fff, 0xffff, 0x0fff, 0xffff, 0xffff, 0xffff, 0xffff, 0xffff, 0x0fff, 0xffff, 0x0fff,
        0xffff, 0xffff, 0xffff, 0xffff, 0x3f3f, 0x3f3f, 0xffff, 0, 0x3fff, 0x1f1f, 0x1f, 0 };
    for (int i = 0; i < 0x2c; i++) v->lcd_regs[i] &= held[i];
}

enum { GBA_VIEW_DOMAINS = 21 };
static inline unsigned gba_view_list(GbaView *v, const char **names, const void **data, uint32_t *lens) {
    unsigned n = 0;
    gba_view_settle(v);
#define GBA_DOMAIN(name, at, size) if ((at) && (size)) { names[n] = name; data[n] = at; lens[n++] = (uint32_t)(size); }
    GBA_DOMAIN("wram", v->wram, 0x40000) GBA_DOMAIN("iwram", v->iwram, 0x8000) GBA_DOMAIN("vram", v->vram, 0x18000)
    GBA_DOMAIN("palette", v->palette, 0x400) GBA_DOMAIN("oam", v->oam, 0x400) GBA_DOMAIN("save", v->save, v->save_size)
#define GBA_FIELD(name, field) GBA_DOMAIN(name, (const void *)&v->field, sizeof v->field)
    GBA_FIELD("cpu_regs", regs) GBA_FIELD("cpsr", cpsr) if (!(v->absent & GBA_NO_BANKS)) GBA_FIELD("cpu_banks", banks)
    GBA_FIELD("lcd_regs", lcd_regs) if (!(v->absent & GBA_NO_AFFINE)) GBA_FIELD("lcd_affine", lcd_affine) GBA_FIELD("screen", screen)
    GBA_FIELD("sound_regs", sound_regs) if (!(v->absent & GBA_NO_WAVE)) GBA_FIELD("sound_wave", sound_wave) if (!(v->absent & GBA_NO_FIFO)) GBA_FIELD("sound_fifo", sound_fifo)
    if (!(v->absent & GBA_NO_DMA)) GBA_FIELD("dma", dma)
    if (!(v->absent & GBA_NO_TIMER)) GBA_FIELD("timer", timer)
    GBA_FIELD("irq", irq) GBA_FIELD("keys", keys)
    if (!(v->absent & GBA_NO_BEAM)) GBA_FIELD("beam", beam)
    GBA_FIELD("frame_info", frame_info)
#undef GBA_FIELD
#undef GBA_DOMAIN
    return n;
}

#ifdef DEEPEEL_EVLOG_H
enum { GBA_EV_IRQ, GBA_EV_SWI, GBA_EV_DMA, GBA_EV_IOW, GBA_EV_KEY, GBA_EV_IOR, GBA_EV_MEM, GBA_EV_RET, GBA_EV_EXEC, GBA_EV_COUNT };
static const DpEvKind gba_events_declared[GBA_EV_COUNT] = {
    {"irq", "ie", "if", 0, "irq,cpu", 1},          // the processor enters the handler
    {"swi", "number", "r0", "r1", "cpu", 1},
    {"dma", "source", "dest", "channel_size_count", "dma", 1},   // channel << 28 | bytes per unit << 24 | units
    {"io.w", "addr", "size", "value", "io", 1},    // by the program, not by a channel
    {"key.r", "addr", "size", "value", "io,input", 1},
    {"io.r", "addr", "size", "value", "io", 0},
    {"mem.w", "addr", "size", "value", "mem", 1},  // only inside EVLOG_MEM
    {"swi.r", "number", "r0", "cycles", "cpu", 1}, // the instruction after the service; interrupts served meanwhile are not counted
    {"exec", "op", "next", "cycles", "cpu", 0},   // one instruction, at pc, once the one at `next` begins
};

// What each instruction costs: called at the start of every one, with its opcode, it reports the one before.
typedef struct { uint64_t at; uint32_t pc, op; int known; } GbaExec;
static inline int gba_exec_step(GbaExec *e, uint32_t pc, uint32_t op, uint64_t now, GbaExec *done, uint32_t *cycles) {
    *done = *e; *cycles = (uint32_t)(now - e->at);
    e->at = now; e->pc = pc; e->op = op; e->known = 1;
    return done->known;
}

// The services and interrupts of the program, seen from the address of each instruction alone: the same rules for every emulator,
// whether its BIOS is an image or not.  `now` is a running cycle count, `op` the instruction at pc when it lies in the cartridge.
enum { GBA_CALLS = 16 };
typedef struct {
    void (*emit)(void *, unsigned kind, uint32_t a, uint32_t b, uint32_t v);
    void *context;
    unsigned depth;
    struct { uint32_t back, number, taken; uint64_t from, out; } call[GBA_CALLS];   // number ~0: an interrupt
} GbaCalls;
static inline void gba_calls_step(GbaCalls *c, uint32_t pc, uint32_t cpsr, uint32_t op, const uint32_t *r, uint32_t irq, uint64_t now) {
    const int thumb = cpsr >> 5 & 1;
    while (c->depth && pc == c->call[c->depth - 1].back) {   // a handler comes back to the instruction it stopped
        const unsigned i = --c->depth; const uint64_t spent = now - c->call[i].from;
        if (c->call[i].number == ~0u) { for (unsigned k = 0; k < i; k++) if (c->call[k].number != ~0u) c->call[k].out += k + 1 == i || c->call[i - 1].number == ~0u ? spent : 0; }
        else c->emit(c->context, GBA_EV_RET, c->call[i].number, r[0], (uint32_t)(spent - c->call[i].out));
        if (c->call[i].number == ~0u) break;
    }
    if (pc == 0x18 && (cpsr & 31) == 0x12) {
        c->emit(c->context, GBA_EV_IRQ, irq & 0xffff, irq >> 16, 0);
        if (c->depth == GBA_CALLS) c->depth = 0;
        c->call[c->depth].back = r[14] - 4; c->call[c->depth].number = ~0u; c->call[c->depth].out = 0; c->call[c->depth++].from = now;
    } else if ((pc >> 24) - 2 < 12 && (thumb ? (op >> 8 & 255) == 0xdf : (op >> 24 & 15) == 15 && op >> 28 == 14)) {
        const uint32_t number = thumb ? op & 255 : op >> 16 & 255;
        c->emit(c->context, GBA_EV_SWI, number, r[0], r[1]);
        if (c->depth == GBA_CALLS) c->depth = 0;
        c->call[c->depth].back = pc + (thumb ? 2 : 4); c->call[c->depth].number = number; c->call[c->depth].out = 0; c->call[c->depth++].from = now;
    }
}
#endif
