// gba_dsy: the m0boy Game Boy Advance machine as a DSY4 producer, on the same pad file as desync's reference producers.
//   usage: gba_dsy ROM BIOS|- PAD OUT.dsy|- FIRST LAST [--eeprom-cycles N] [--skip-bios]
// Frames are numbered from 1, the count of completed ones (aligned capture).
// PAD: one little-endian u16 per frame (A B Select Start Right Left Up Down R L).  The domains and events are those of desync's
// tools/gba_view.h; DEEPEEL_EVLOG* switch the event log on.
#include "gba_core.h"
#include "dsy4/evlog.h"
#include "dsy4/writer.h"
#include "gba_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static DpEvLog *events;
static uint64_t frame_now;
static uint32_t pc_now;
static int pad_read;
static struct { uint32_t source, dest, size, units, channel; uint64_t tick; } dma;

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f);
    uint8_t *b = malloc(*n + 1); if (!b || fread(b, 1, *n, f) != *n) { perror(path); exit(2); }
    fclose(f); return b;
}
static uint32_t frame_start;
static uint64_t tick(const GbaBus *g) { return (uint32_t)(g->now - frame_start); }   // since the last capture
static void event(const GbaBus *g, unsigned kind, uint32_t a, uint32_t b, uint32_t v) {
    if (events && dp_evlog_wants(events, kind, frame_now)) dp_evlog_emit(events, frame_now, tick(g), 0, kind, pc_now, a, b, v);
}

static void on_access(void *at, uint32_t address, unsigned size, unsigned write, uint32_t value) {
    if (address >> 24 == 4) {
        if (!write && (address & 0xfffffc) == 0x130) { pad_read = 1; event(at, GBA_EV_KEY, address, size, value); }
        else event(at, write ? GBA_EV_IOW : GBA_EV_IOR, address, size, size < 4 ? value & ((1u << 8 * size) - 1) : value);
    } else if (write && events && dp_evlog_mem_hit(events, address, size)) event(at, GBA_EV_MEM, address, size, value);
}
// One event a transfer: units that follow each other are gathered until flushed by the main loop.
static void dma_flush(void) {
    if (dma.units && dp_evlog_wants(events, GBA_EV_DMA, frame_now))
        dp_evlog_emit(events, frame_now, dma.tick, 0, GBA_EV_DMA, pc_now, dma.source, dma.dest, dma.channel << 28 | dma.size << 24 | dma.units);
    dma.units = 0;
}
static void on_dma(void *at, uint32_t source, uint32_t dest, unsigned size, uint32_t value) {
    const GbaBus *g = at; (void)value;
    if (!events) return;
    unsigned channel = 0;
    while (channel < 3 && !(g->dma[channel].read == source && g->dma[channel].write == dest)) channel++;
    if (dma.units && dma.channel != channel) dma_flush();
    if (!dma.units) { dma.source = source; dma.dest = dest; dma.size = size; dma.channel = channel; dma.tick = tick(g); }
    dma.units++;
}

static void look(GbaBus *g, GbaView *v) {
    const Armv4tState *c = &g->cpu;
    memset(v, 0, sizeof *v);
    gba_audio_sync(g);
    v->wram = g->ewram; v->iwram = g->iwram; v->vram = g->vram; v->palette = g->palette; v->oam = g->oam;
    v->save = g->save; v->save_size = (uint32_t)gba_save_size(g);
    memcpy(v->regs, c->r, sizeof v->regs); v->cpsr = c->cpsr;
    static const uint8_t modes[6] = { 0x1f, 0x11, 0x12, 0x13, 0x17, 0x1b };
    unsigned mode = c->cpsr & 31, fiq = mode == 0x11;
    for (int i = 0; i < 5; i++) { v->banks[i] = fiq ? c->shared[i] : c->r[8 + i]; v->banks[5 + i] = fiq ? c->r[8 + i] : c->fiq[i]; }
    for (int i = 0; i < 6; i++) {
        int live = mode == modes[i] || (!i && mode == 0x10);
        for (int j = 0; j < 2; j++) v->banks[10 + 2 * i + j] = live ? c->r[13 + j] : c->bank[i][j];
        if (i) v->banks[21 + i] = c->spsr[i];
    }
    memcpy(v->lcd_regs, g->io, sizeof v->lcd_regs);
    v->lcd_regs[0] = g->dispcnt; v->lcd_regs[1] = g->green_swap; v->lcd_regs[2] = g->dispstat; v->lcd_regs[3] = g->vcount;
    memcpy(v->lcd_affine, g->affine, sizeof v->lcd_affine);
    for (unsigned i = 0; i < 20; i++) v->sound_regs[i] = (uint16_t)gba_io_read(g, 0x04000060 + 2 * i, 2);
    memcpy(v->sound_wave, g->audio.wave, 32);
    for (int i = 0; i < 2; i++) {
        v->sound_fifo[i][0] = g->audio.fifo_count[i]; v->sound_fifo[i][1] = (uint8_t)g->audio.sample[i];
        for (int j = 0; j < g->audio.fifo_count[i]; j++) v->sound_fifo[i][4 + j] = (uint8_t)g->audio.fifo[i][(g->audio.fifo_read[i] + j) & 31];
    }
    for (int i = 0; i < 4; i++) {
        const GbaDma *d = &g->dma[i];
        v->dma[i].source = d->source; v->dma[i].dest = d->destination; v->dma[i].count = d->count; v->dma[i].control = d->control;
        v->dma[i].read = d->read; v->dma[i].write = d->write;
        v->timer[i].counter = gba_io_read(g, 0x04000100 + 4 * (unsigned)i, 2); v->timer[i].reload = g->timer[i].reload; v->timer[i].control = g->timer[i].control;
    }
    v->irq[0] = g->ie; v->irq[1] = g->pending; v->irq[2] = g->ime; v->irq[3] = g->waitcnt; v->irq[4] = g->halted != 0;
    v->irq[5] = gba_io_read(g, 0x04000128, 2);
    v->keys[0] = gba_io_read(g, 0x04000130, 2); v->keys[1] = g->keycnt;
    v->beam[0] = g->vcount; v->beam[1] = gba_line_cycle(g);
    memcpy(v->screen, g->pixels, sizeof v->screen);
    for (int i = 0; i < 160 * 240; i++) v->screen[i] &= 0x7fff;
}

// gba_run_frame, with a look at each instruction: only this loop sees the interrupts taken and the services asked for.
static GbaCalls calls;
static void on_call(void *at, unsigned kind, uint32_t a, uint32_t b, uint32_t v) { event(at, kind, a, b, v); }
static uint64_t clock_now(const GbaBus *g) {   // the machine keeps the low half
    static uint64_t high; static uint32_t before;
    high += (uint32_t)(g->now - before); before = g->now; return high;
}
static void run_frame(GbaBus *g) {
    while (!(g->attention & GBA_VBLANK)) {
        const Armv4tState *c = &g->cpu;
        const uint32_t pc = pc_now = c->r[15], at = pc - 0x08000000u;
        if (events && !(g->attention & GBA_HALT))
            gba_calls_step(&calls, pc, c->cpsr, at < g->rom_size - 4 ? gba_load(g->rom + at, 4) : 0, c->r, g->ie | (uint32_t)g->pending << 16, clock_now(g));
        gba_step(g);
        if (dma.units) dma_flush();
    }
    g->attention &= ~(unsigned)GBA_VBLANK;
}

int main(int argc, char **argv) {
    int skip = 0; long eeprom = -1;
    for (int i = 7; i < argc; i++) {
        if (!strcmp(argv[i], "--skip-bios")) skip = 1;
        else if (!strcmp(argv[i], "--eeprom-cycles") && i + 1 < argc) eeprom = strtol(argv[++i], NULL, 0);
        else argc = 0;
    }
    if (argc < 7) { fprintf(stderr, "usage: gba_dsy ROM BIOS|- PAD OUT.dsy|- FIRST LAST [--eeprom-cycles N] [--skip-bios]\n"); return 2; }
    size_t rom_n, bios_n = 0, pad_n;
    uint8_t *rom = slurp(argv[1], &rom_n), *bios = strcmp(argv[2], "-") ? slurp(argv[2], &bios_n) : NULL, *pad = slurp(argv[3], &pad_n);
    GbaBus *g = calloc(1, sizeof *g);
    if (!g || !gba_init(g, bios, bios_n, rom, rom_n)) { fprintf(stderr, "gba_dsy: cartridge or BIOS refused\n"); return 2; }
    if (eeprom >= 0) g->eeprom_cycles = (unsigned)eeprom;
    if (skip && bios) gba_bios_boot(g, 0x08000000);   // the services of the real BIOS, without its introduction
    g->trace = on_access; g->trace_dma = on_dma; g->trace_context = g;
    DpDsyWriter w = { 0 }; int capture = strcmp(argv[4], "-") != 0;
    if (capture && !dp_dsy_open_capture(&w, argv[4], 1)) { perror(argv[4]); return 2; }
    events = dp_evlog_open("DEEPEEL_", "gba", gba_events_declared, GBA_EV_COUNT);
    calls.emit = on_call; calls.context = g;
    int first = atoi(argv[5]), last = atoi(argv[6]); uint32_t before = g->now; long lagged = 0;
    static GbaView v;
    for (int f = 1; f <= last; f++) {
        size_t at = 2 * (size_t)(f - 1);
        gba_keys(g, at + 1 < pad_n ? (pad[at] | pad[at + 1] << 8) & 1023u : 0);
        frame_now = (uint64_t)f; frame_start = g->now; pad_read = 0;
        run_frame(g); g->audio.count = 0;
        uint32_t cycles = g->now - before; before = g->now; lagged += !pad_read;
        if (f < first || !capture) continue;
        look(g, &v); v.frame_info[0] = cycles; v.frame_info[1] = !pad_read;
        const char *names[GBA_VIEW_DOMAINS]; const void *data[GBA_VIEW_DOMAINS]; uint32_t len[GBA_VIEW_DOMAINS];
        unsigned n = gba_view_list(&v, names, data, len);
        if (!dp_dsy_frame(&w, (uint32_t)f, n, names, (const uint8_t *const *)data, len)) { fprintf(stderr, "gba_dsy: write failed at frame %d\n", f); return 2; }
    }
    if (capture) dp_dsy_close(&w);
    dp_evlog_close(events);
    fprintf(stderr, "gba_dsy: %d frames, %ld lagged\n", last, lagged);
    return 0;
}
