// gba_machine.c: the m0boy Game Boy Advance runtime (ARM7TDMI) as a DpMachine.
//
// The memories are kept as 1 KiB pages in the content-addressed store shared
// with the GP32: a snapshot is the devices plus one page id per KiB.
//
// The kernel indexes the cartridge.  Code copied to RAM keeps its cartridge
// index: a table holds, for each 256-byte block of RAM, the distance to the
// bytes it was copied from, and an address of RAM belongs to the cartridge
// while the word there still equals its source.  With a BIOS image, its 16 KiB
// follow the cartridge in the index; without one its services run in C, inside
// the step of the instruction that called them.
//
// The code met is compiled while it runs (gba_native.cpp): every instruction gets a step,
// the straight runs the kernel does not look at get blocks. The kernel looks at a block
// once, instruction by instruction, before the block runs it as a whole.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../core/dpmachine.h"
#include "../explore/core.h"
#include "../platform/gba/gba_platform.h"
#include "../platform/gp32/pages.h"
#include "gba_core.h"
#include "gba_native_code.h"
#include "gba_native.h"
#ifdef DP_HAS_GBA_VULKAN
#include "gba_capture.h"
#include "gba_ppu_spirv.h"
#include "m0_vk.h"
#endif

enum { GBA_VIDEO_SOFT, GBA_VIDEO_VULKAN, GBA_VIDEO_COMPARE };

#define PAGE DP_GBA_PAGE
#define MEM_OFF DP_GBA_MEM_OFF
#define MEM_PAGES DP_GBA_MEM_PAGES
#define SAVE_PAGE ((offsetof(GbaBus, save) - MEM_OFF) / PAGE)
#define RAM_SIZE DP_GBA_RAM_SIZE          // EWRAM, then IWRAM
#define BLOCKS DP_GBA_BLOCKS
#define FROM_PAGES DP_GBA_FROM_PAGES
#define NPAGES DP_GBA_NPAGES
#define WORDS DP_GBA_WORDS
#define HOT 4096u                         // sites one machine remembers
#define RUN_MAX 64u                       // instructions of one compiled run
#define HEAD_BYTES offsetof(GbaBus, audio.out)   // the samples waiting for the host are not machine state
#define BIOS_BYTES 0x4000u
#define AUDIO_FRAMES 16384u
#define RECENT 16u                         // an LDM holds at most that many words
#define RUN_MIN 4u                         // transfers at one distance that make a copy
#define IRQ_SOURCES 14u
#define ASK_AFTER 256u                     // entries of an unknown site before it is worth compiling

_Static_assert((offsetof(GbaBus, pixels) - MEM_OFF) % PAGE == 0, "the memories are whole pages");
_Static_assert(offsetof(GbaBus, iwram) == offsetof(GbaBus, ewram) + 0x40000, "IWRAM follows EWRAM");

// shared by every instance
typedef struct {
    int refs;
    GbaNative *native;
    unsigned ask_after;             // entries of an unknown site before it is worth compiling
    DpPageStore *pages;
    uint8_t *image; size_t image_size, rom_size;   // cartridge or multiboot image, then BIOS
    const uint8_t *bios;                  // NULL: HLE
    GbaCode *code;                        // only its RAM part is used
    uint8_t natural[GBA_CODE_RAM];        // the kept word was met on a natural path (bit 0 ARM, 1 Thumb)
    unsigned char code_lock[256];
    unsigned irq_cap, irq_forks[IRQ_SOURCES];
    uint32_t hle_missing; unsigned hle_lost;
    int blocks;                           // the straight runs run as blocks by default; else one step at a time
} GbaSource;

// One instruction as the machine knows it: its compiled step and, for the first of a run, the block.
typedef struct {
    uint64_t key;                   // pc | Thumb bit, plus one: 0 is an empty line
    uint32_t word;
    GbaNativeSite *site;            // shared by every machine of the cartridge
    GbaRun step, block;
    unsigned length;                // the steps of the block
    unsigned looks, seen, abandons; // the kernel looks made over the block; the interrupts ready meanwhile
    int rom, covered, requested;               // cartridge or BIOS image; a run the compiler was told about holds it
    int entry, last;                // a run starts here; the kernel steps in here after a run
    unsigned hits; int wanted;      // unknown to the compiler: asked for once it has run often enough
} Hot;

typedef struct {
    GbaNativeView view;             // first: the blocks read it through the trace context
    GbaSource *src;
    uint64_t native_steps, block_steps, block_runs, fallback, bios, rewritten;
    Hot hot[HOT];
    struct { uint32_t entry; unsigned n, progress, seen; int active; } pass;   // a look of the kernel over one block
    GbaBus *bus;
    uint32_t cur_id[NPAGES];
    uint64_t page_hash[NPAGES], mem_hash;
    struct { uint32_t at, value; unsigned size; } recent[RECENT];
    unsigned recent_head, recent_n;
    uint32_t run_from, run_start; unsigned run_n;
    const DpObservers *obs; void *user;
    unsigned pad_seen;
    int16_t *audio; unsigned audio_head, audio_count;
    // Video driver resources stay out of the saved bus, the page ids and the state hashes.
    unsigned video_mode;
    unsigned long video_soft_line0;
    unsigned video_gpu_frames, video_mismatches, video_dropped;
    uint64_t video_epoch;
    int video_active, video_probe;
#ifdef DP_HAS_GBA_VULKAN
    M0VCapture capture;
    M0Vk *vk;
    int video_compare, video_need_full, capture_ready;
    uint32_t video_last_regs[160 * GBA_CAPTURE_REG_WORDS];
    M0VcPatch video_last_patch[64];
    uint32_t video_last_patches, video_last_used;
#endif
} Gba;

_Static_assert(PAGE == DP_GP32_PAGE, "the store and the blocks count pages alike");

// -- memory geometry ----------------------------------------------------------

static int64_t ram_offset(uint32_t a) {
    if (a >> 24 == 2) return a & 0x3ffff;
    if (a >> 24 == 3) return 0x40000 + (a & 0x7fff);
    return -1;
}
static uint8_t *ram_of(const Gba *g) { return g->bus->ewram; }

static int64_t gba_ram_index(DpMachine *m, uint32_t a) { (void)m; return ram_offset(a & ~DP_ARM_THUMB); }
static uint32_t gba_ram_addr(DpMachine *m, uint32_t i) { (void)m; return i < 0x40000u ? 0x02000000u + i : 0x03000000u + (i - 0x40000u); }
static const uint8_t *gba_ram_view(DpMachine *m) { return ram_of(m->impl); }

static uint8_t *page_at(Gba *g, unsigned p) {
    return p < MEM_PAGES ? (uint8_t *)g->bus + MEM_OFF + (size_t)p * PAGE : (uint8_t *)g->view.from + (size_t)(p - MEM_PAGES) * PAGE;
}
static inline void touch(Gba *g, unsigned p) {
    g->view.dirty_id[p / 64] |= 1ull << (p & 63);
    g->view.dirty_hash[p / 64] |= 1ull << (p & 63);
}

// offset of a plain memory address in the paged area, -1: none
static int64_t paged(uint32_t a) {
    switch (a >> 24) {
    case 2: case 3: return ram_offset(a);
    case 5: return (int64_t)(offsetof(GbaBus, palette) - MEM_OFF) + (a & 1023);
    case 6: { uint32_t o = a & 0x1ffff; return (int64_t)(offsetof(GbaBus, vram) - MEM_OFF) + (o >= 0x18000 ? o - 0x8000 : o); }
    case 7: return (int64_t)(offsetof(GbaBus, oam) - MEM_OFF) + (a & 1023);
    default: return -1;
    }
}

static uint8_t peek8(const Gba *g, uint32_t a) {
    int64_t p = paged(a);
    if (p >= 0) return ((const uint8_t *)g->bus)[MEM_OFF + (size_t)p];
    if (gba_in_cart(a)) { a &= 0x1ffffff; return a < g->bus->rom_size ? g->src->image[a] : 0; }
    return g->src->bios && a < BIOS_BYTES ? g->src->bios[a] : 0;
}
static uint8_t gba_peek(DpMachine *m, uint32_t a) { return peek8(m->impl, a & ~DP_ARM_THUMB); }
static void gba_peek_n(DpMachine *m, uint32_t a, uint8_t *o, unsigned n) {
    const Gba *g = m->impl;
    a &= ~DP_ARM_THUMB;
    uint32_t at = a & 0x1ffffff;
    if (gba_in_cart(a) && at < g->bus->rom_size && n <= g->bus->rom_size - at) { memcpy(o, g->src->image + at, n); return; }
    for (unsigned i = 0; i < n; i++) o[i] = peek8(g, a + i);
}

static int64_t image_offset(const Gba *g, uint32_t a) {
    const GbaSource *s = g->src;
    if (gba_in_cart(a)) { a &= 0x1ffffff; return a < g->bus->rom_size ? (int64_t)a : -1; }
    if (s->bios && a < BIOS_BYTES) return (int64_t)(s->rom_size + a);
    int64_t r = ram_offset(a);
    if (r < 0 || !g->view.from[r / 256]) return -1;
    uint32_t word = (uint32_t)r & ~3u, at = word + g->view.from[r / 256] - 1;
    if ((uint64_t)at + 4 > s->rom_size || memcmp(ram_of(g) + word, s->image + at, 4)) return -1;
    return (int64_t)at + (r & 3);
}
static int64_t gba_rom_index(DpMachine *m, uint32_t a) { return image_offset(m->impl, a & ~DP_ARM_THUMB); }

static unsigned gba_domains(DpMachine *m, DpDomain *out, unsigned max) {
    const GbaBus *b = ((Gba *)m->impl)->bus;
    const DpDomain all[] = {
        {"wram", b->ewram, 0x40000}, {"iwram", b->iwram, sizeof b->iwram}, {"vram", b->vram, sizeof b->vram},
        {"palette", b->palette, sizeof b->palette}, {"oam", b->oam, sizeof b->oam},
        {"cpu_regs", (const uint8_t *)b->cpu.r, sizeof b->cpu.r}, {"cpsr", (const uint8_t *)&b->cpu.cpsr, sizeof b->cpu.cpsr},
    };
    unsigned n = 0;
    for (; n < sizeof all / sizeof *all && n < max; n++) out[n] = all[n];
    return n;
}

// -- observation --------------------------------------------------------------

static void set_from(Gba *g, uint32_t block, uint32_t from) {
    if (g->view.from[block] == from) return;
    g->view.from[block] = from;
    touch(g, MEM_PAGES + block * 4 / PAGE);
}

// Follow verbatim copies: a value stored in RAM right after it was read from the cartridge, or from RAM that
// still holds bytes of the image (multiboot, copy of a copy), at a constant distance.
static void copied(Gba *g, uint32_t ram, unsigned size, uint32_t value) {
    uint32_t from = 0;
    for (unsigned i = 0; i < g->recent_n; i++) {
        unsigned k = (g->recent_head + i) % RECENT;
        if (g->recent[k].size != size || g->recent[k].value != value) continue;
        uint32_t d = g->recent[k].at - ram + 1;
        if (!from) from = d;
        if (d == g->run_from) { from = d; break; }
    }
    if (!from || (from - 1) & 3) return;   // a distance that is not whole words cannot carry code
    if (from != g->run_from) { g->run_from = from; g->run_start = ram; g->run_n = 0; }
    if (++g->run_n < RUN_MIN) return;
    if (g->run_n == RUN_MIN) set_from(g, g->run_start / 256, from);
    set_from(g, ram / 256, from);
}

static void moved(Gba *g, uint32_t a, unsigned size, unsigned write, uint32_t value) {
    if (write) {
        int64_t p = paged(a);
        if (p >= 0) {
            touch(g, (unsigned)(p / PAGE));
            if (p < (int64_t)RAM_SIZE) copied(g, (uint32_t)p, size, value);
        } else if (a >> 24 >= 8 && a >> 24 < 16) {   // backup memory: one command can erase it whole
            for (unsigned i = SAVE_PAGE; i < MEM_PAGES; i++) touch(g, i);
        }
    } else {
        int64_t at = gba_in_cart(a) ? (int64_t)(a & 0x1ffffff) : image_offset(g, a);
        if (at < 0) return;
        unsigned k = (g->recent_head + g->recent_n) % RECENT;
        if (g->recent_n == RECENT) g->recent_head = (g->recent_head + 1) % RECENT; else g->recent_n++;
        g->recent[k].at = (uint32_t)at; g->recent[k].size = size; g->recent[k].value = value;
        // The blocks write the RAM without asking: they recognize the values that could close a copy.
        g->view.copy_filter |= 1ull << dp_copy_bit(value);
        if (++g->view.filter_age >= RECENT) {
            uint64_t filter = 0;
            for (unsigned i = 0; i < g->recent_n; i++) filter |= 1ull << dp_copy_bit(g->recent[i].value);
            g->view.copy_filter = filter;
            g->view.filter_age = 0;
        }
    }
}

static void report_bytes(Gba *g, uint32_t a, unsigned size, unsigned write, uint32_t value) {
    void (*f)(void *, uint32_t, uint8_t) = !g->obs ? NULL : write ? g->obs->on_write : g->obs->on_read;
    if (f) for (unsigned i = 0; i < size; i++) f(g->user, a + i, (uint8_t)(value >> (8 * i)));
}

static void on_transfer(void *context, uint32_t a, unsigned size, unsigned write, uint32_t value) {
    Gba *g = context;
    if (g->view.pad_armed && !write && (a & ~3u) == 0x04000130u) g->pad_seen = 1;
    moved(g, a, size, write, value);
    report_bytes(g, a, size, write, value);
}

static void on_dma(void *context, uint32_t source, uint32_t destination, unsigned size, uint32_t value) {
    Gba *g = context;
    if (source >= 0x02000000u) moved(g, source, size, 0, value);
    moved(g, destination, size, 1, value);
    if (!g->obs) return;
    unsigned region = destination >> 24, channel = DP_COPY_DMA;
    if (region == 2 || region == 3) {   // the kernel follows what a copy to RAM carries, whoever made it
        if (source >= 0x02000000u) report_bytes(g, source, size, 0, value);
        report_bytes(g, destination, size, 1, value);
        return;
    }
    if (region == 4) {
        if ((destination & 0xfffff8u) == 0xa0u) channel = DP_COPY_SAMPLE;
        report_bytes(g, destination, size, 1, value);
    } else if (region == 5) channel = DP_COPY_CRAM;
    else if (region == 6) channel = DP_COPY_GB_VRAM;
    else if (region == 7) channel = DP_COPY_GB_OAM;
    if (g->obs->on_copy && source >= 0x02000000u) g->obs->on_copy(g->user, source, size, channel);
}

static void bind(Gba *g) {
    GbaBus *b = g->bus;
    b->rom = g->src->image;
    b->bios = g->src->bios;
    b->trace = on_transfer;
    b->trace_dma = on_dma;
    b->trace_context = g;
    g->recent_n = g->run_n = 0;
    g->run_from = 0;
    g->view.copy_filter = 0;
    g->view.filter_age = 0;
}

static void drain(Gba *g) {
    GbaAudio *a = &g->bus->audio;
    for (unsigned i = 0; g->audio && i < a->count && g->audio_count < AUDIO_FRAMES; i++) {
        unsigned at = (g->audio_head + g->audio_count++) % AUDIO_FRAMES;
        g->audio[2 * at] = a->out[i][0]; g->audio[2 * at + 1] = a->out[i][1];
    }
    a->count = 0;
}

// -- video ----------------------------------------------------------------------

#ifdef DP_HAS_GBA_VULKAN
static Gba *video_machine;

static void video_line(GbaBus *b, unsigned y)
{
    Gba *g = video_machine;
    if (!g || b != g->bus) {
        gba_draw_line(b);
        return;
    }
    if (g->video_probe) return;
    if (g->video_need_full && y == 0 && !g->capture.full) m0_vc_invalidate(&g->capture);
    gba_capture_line(&g->capture, b, y);
    if (g->video_compare) gba_draw_line(b);
}
#endif

static void video_setup(Gba *g, unsigned mode)
{
    g->video_mode = mode;
    g->video_soft_line0 = gba_draw_line_calls;
    if (mode == GBA_VIDEO_SOFT) return;
#ifndef DP_HAS_GBA_VULKAN
    fprintf(stderr, "gba: video %s unavailable (deepeel built without the GBA Vulkan compositor); using software\n",
            mode == GBA_VIDEO_COMPARE ? "compare" : "vulkan");
    g->video_mode = GBA_VIDEO_SOFT;
#else
    M0VkConfig config = {0};
    M0Vk *vk = m0_vk_open(&config);
    if (!vk || !m0_vk_compositor(vk, gba_ppu_spirv, sizeof gba_ppu_spirv, 240, 160,
                                 GBA_CAPTURE_MEMORY, GBA_CAPTURE_REG_WORDS) ||
        !gba_capture_init(&g->capture)) {
        fprintf(stderr, "gba: video Vulkan unavailable (no usable compositor device); using software\n");
        if (vk) m0_vk_close(vk);
        g->video_mode = GBA_VIDEO_SOFT;
        return;
    }
    m0_vk_compositor_bgr555(vk);
    m0_vc_invalidate(&g->capture);
    g->vk = vk;
    g->capture_ready = 1;
    g->video_active = 1;
    g->video_compare = mode == GBA_VIDEO_COMPARE;
    gba_capture_attach_bus(g->bus, &g->capture);
    video_machine = g;
    gba_video_capture_hook = video_line;
#endif
}

static void video_invalidate(Gba *g, int midframe)
{
    if (!g->video_active) return;
    g->video_epoch++;
    (void)midframe;
#ifdef DP_HAS_GBA_VULKAN
    g->video_need_full = 1;
    if (g->vk) m0_vk_finish_frame(g->vk);
    if (video_machine == g) video_machine = NULL;
    gba_capture_detach();
    m0_vc_invalidate(&g->capture);
    gba_capture_attach_bus(g->bus, &g->capture);
    video_machine = g;
    gba_video_capture_hook = video_line;
#endif
}

static void video_pump(Gba *g)
{
#ifdef DP_HAS_GBA_VULKAN
    if (!g->video_active) return;
    for (;;) {
        M0VCapture *frame = gba_capture_take();
        if (!frame) break;
        if (!frame->end || (g->video_need_full && frame->first != 0)) {
            m0_vc_reset(frame);
            if (g->video_need_full) {
                m0_vc_invalidate(&g->capture);
                if (frame->end) g->video_dropped++;
            }
            continue;
        }
        if (g->video_compare) {
            memcpy(g->video_last_regs, frame->regs, sizeof g->video_last_regs);
            g->video_last_patches = frame->patches;
            g->video_last_used = frame->used;
            const uint32_t keep = frame->patches < 64 ? frame->patches : 64;
            memcpy(g->video_last_patch, frame->patch, keep * sizeof *frame->patch);
        }
        if (g->video_need_full) g->video_need_full = 0;
        if (!m0_vk_composite(g->vk, frame)) {
            m0_vc_invalidate(&g->capture);
            g->video_need_full = 1;
            g->video_mismatches++;
            break;
        }
        g->video_gpu_frames++;
    }
#else
    (void)g;
#endif
}

// -- state images -------------------------------------------------------------

static uint32_t gba_state_bytes(DpMachine *m) { (void)m; return (uint32_t)(HEAD_BYTES + NPAGES * 4); }

static void gba_save(DpMachine *m, uint8_t *buf) {
    Gba *g = m->impl;
    drain(g);
    memcpy(buf, g->bus, HEAD_BYTES);
    for (unsigned w = 0; w < WORDS; w++) {
        for (uint64_t bits = g->view.dirty_id[w]; bits; bits &= bits - 1) {
            unsigned p = w * 64 + (unsigned)__builtin_ctzll(bits);
            if (p >= NPAGES) break;
            const uint8_t *page = page_at(g, p);
            g->cur_id[p] = dp_pages_intern(g->src->pages, page, dp_pages_hash(page));
        }
        g->view.dirty_id[w] = 0;
    }
    memcpy(buf + HEAD_BYTES, g->cur_id, sizeof g->cur_id);
}

static void gba_restore(DpMachine *m, const uint8_t *buf) {
    Gba *g = m->impl;
    memcpy(g->bus, buf, HEAD_BYTES);
    bind(g);   // a state written by another process carries stale pointers
    buf += HEAD_BYTES;
    for (unsigned p = 0; p < NPAGES; p++) {
        uint32_t id; memcpy(&id, buf + 4u * p, 4);
        uint64_t bit = 1ull << (p & 63);
        if (!(g->view.dirty_id[p / 64] & bit) && id == g->cur_id[p]) continue;
        memcpy(page_at(g, p), dp_pages_get(g->src->pages, id), PAGE);
        g->cur_id[p] = id;
        g->view.dirty_hash[p / 64] |= bit;
    }
    memset(g->view.dirty_id, 0, sizeof g->view.dirty_id);
    if (!g->video_probe) video_invalidate(g, g->bus->vcount < 160);
}

// the image and the pages it names
static int gba_state_write(DpMachine *m, FILE *out) {
    const Gba *g = m->impl;
    uint8_t *b = malloc(gba_state_bytes(m));
    if (!b) return 0;
    gba_save(m, b);
    int ok = fwrite(b, gba_state_bytes(m), 1, out) == 1 && dp_pages_write(g->src->pages, g->cur_id, NPAGES, out);
    free(b);
    return ok;
}

static int gba_state_read(DpMachine *m, FILE *in) {
    const Gba *g = m->impl;
    uint8_t *b = malloc(gba_state_bytes(m));
    uint32_t ids[NPAGES];
    int ok = b && fread(b, gba_state_bytes(m), 1, in) == 1;
    if (ok) {
        memcpy(ids, b + HEAD_BYTES, sizeof ids);
        ok = dp_pages_read(g->src->pages, ids, NPAGES, in) && fgetc(in) == EOF;
    }
    if (ok) { memcpy(b + HEAD_BYTES, ids, sizeof ids); gba_restore(m, b); }
    free(b);
    return ok;
}

static inline uint64_t mix(uint64_t h, uint64_t v) { h = (h ^ v) * 0x9E3779B97F4A7C15ull; return h ^ (h >> 31); }

static uint64_t gba_ctx_reg_hash(DpMachine *m) {
    const GbaBus *b = ((Gba *)m->impl)->bus;
    uint64_t h = 0x243F6A8885A308D3ull;
    for (unsigned i = 0; i < 15; i++) h = mix(h, b->cpu.r[i]);
    return mix(h, b->cpu.cpsr);
}

// Dates enter relative to the current line: the same machine one frame later is the same machine.
static uint64_t gba_state_hash(DpMachine *m) {
    Gba *g = m->impl;
    for (unsigned w = 0; w < WORDS; w++) {
        for (uint64_t bits = g->view.dirty_hash[w]; bits; bits &= bits - 1) {
            unsigned p = w * 64 + (unsigned)__builtin_ctzll(bits);
            if (p >= MEM_PAGES) break;     // where RAM came from does not change what runs
            uint64_t h = mix(dp_pages_hash(page_at(g, p)), p + 1);
            g->mem_hash ^= g->page_hash[p] ^ h;
            g->page_hash[p] = h;
        }
        g->view.dirty_hash[w] = 0;
    }
    const GbaBus *b = g->bus;
    uint64_t h = mix(gba_ctx_reg_hash(m), b->cpu.r[15]);
    for (unsigned i = 0; i < 6; i++) h = mix(h, b->cpu.spsr[i]);
    h = mix(h, gba_line_cycle(b) | (uint64_t)b->vcount << 32 | (uint64_t)b->halted << 48);
    h = mix(h, b->ie | (uint64_t)b->pending << 16 | (uint64_t)b->ime << 32 | (uint64_t)b->keys << 48);
    h = mix(h, b->dispcnt | (uint64_t)b->dispstat << 16 | (uint64_t)b->keycnt << 32 | (uint64_t)b->waitcnt << 48);
    for (unsigned i = 0; i < 4; i++) {
        const GbaTimer *t = &b->timer[i];
        const GbaDma *d = &b->dma[i];
        h = mix(h, t->control | (uint64_t)t->reload << 16);
        if (t->control & 0x80) h = mix(h, t->counter | (uint64_t)(b->now - t->start) << 16);
        h = mix(h, d->control | (uint64_t)d->count << 16 | (uint64_t)d->source << 32);
        h = mix(h, d->destination | (uint64_t)d->read << 32);
    }
    for (unsigned i = 0; i < 0x110 / 4; i++) { uint64_t v; memcpy(&v, b->io + 4 * i, 8); h = mix(h, v); }
    h = mix(h, b->flash_state | (uint64_t)b->flash_bank << 16 | (uint64_t)b->eeprom_count << 32);
    return mix(h, g->mem_hash);
}

// -- execution ----------------------------------------------------------------

static uint32_t gba_pc(DpMachine *m) {
    const Armv4tState *c = &((Gba *)m->impl)->bus->cpu;
    return c->r[15] | ((c->cpsr & A4_T) ? DP_ARM_THUMB : 0);
}
static void gba_set_pc(DpMachine *m, uint32_t pc) {
    GbaBus *b = ((Gba *)m->impl)->bus;
    b->cpu.cpsr = (b->cpu.cpsr & ~(uint32_t)A4_T) | ((pc & DP_ARM_THUMB) ? A4_T : 0);
    b->cpu.r[15] = pc & ~DP_ARM_THUMB;
    b->halted = 0;
    b->attention &= ~(unsigned)GBA_HALT;
}

// A slot belongs to all workers. The first natural visit supersedes
// forced guesses, but all subsequent natural encodings remain executable.
static void record_ram_word(GbaSource *s, uint32_t at, unsigned thumb, uint32_t word, int natural) {
    unsigned char *lock = &s->code_lock[at & 255];
    const uint8_t bit = (uint8_t)(1u << thumb);
    while (__atomic_test_and_set(lock, __ATOMIC_ACQUIRE)) {}
    if (natural && !(s->natural[at] & bit)) {
        gba_code_clear_word(s->code, at, thumb);
        s->natural[at] |= bit;
    }
    if (natural || !(s->natural[at] & bit))
        gba_code_record_word(s->code, at, thumb, word);
    __atomic_clear(lock, __ATOMIC_RELEASE);
}

// The words met in RAM, for the recompiler.  A forced path only fills what no natural one showed, and only with
// instructions that come from the cartridge.
static void note_ram_code(Gba *g, DpMachine *m, uint32_t pc) {
    GbaSource *s = g->src;
    const GbaBus *b = g->bus;
    int64_t r = ram_offset(pc);
    if (r < 0) return;
    unsigned thumb = b->cpu.cpsr & A4_T ? 1 : 0;
    uint32_t at = (uint32_t)(r < 0x40000 ? r + 0x8000 : r - 0x40000) >> 1;   // IWRAM first in the map
    int forced = g->obs && g->obs->mode && g->obs->mode(g->user);
    if (forced && gba_rom_index(m, pc) < 0) return;
    record_ram_word(s, at, thumb, gba_load(ram_of(g) + r, thumb ? 2 : 4), !forced);
}

static uint32_t irq_ready(const Gba *g);

#ifdef DP_GBA_NATIVE
// Where the instruction at `pc` is: the cartridge, the BIOS image or one of the two RAMs; NULL elsewhere.
static const uint8_t *code_at(const GbaBus *b, uint32_t pc, unsigned size, int *rom) {
    if ((pc >> 24) == 2) return (pc & 0x3ffff) + size <= 0x40000 ? (*rom = 0, b->ewram + (pc & 0x3ffff)) : NULL;
    if ((pc >> 24) == 3) return (*rom = 0, b->iwram + (pc & 0x7fff));
    if (gba_in_cart(pc)) return b->rom && (pc & 0x1ffffff) + size <= b->rom_size ? (*rom = 1, b->rom + (pc & 0x1ffffff)) : NULL;
    return b->bios && pc + size <= BIOS_BYTES ? (*rom = 1, b->bios + pc) : NULL;
}

// The straight run the kernel does not look at: from an entry to the first instruction it looks
// at, included, in one memory and at most RUN_MAX instructions. The kernel opens its window on a
// conditional four instructions before it at the latest: a longer run stops there, so that the
// kernel still steps in with the state the window starts from.
static unsigned run_words(Gba *g, DpMachine *m, uint32_t tag, int rom, uint32_t *words) {
    const GbaBus *b = g->bus;
    const unsigned size = tag & 1 ? 2u : 4u;
    const uint32_t pc = tag & ~1u;
    const uint32_t region = pc >> 24;
    uint8_t bytes[8];
    unsigned n = 0;
    for (; n < RUN_MAX; n++) {
        uint32_t at = pc + n * size;
        if (n && ((at >> 24) != region ||
                  (rom && (gba_in_cart(at) ? (at & 0x1ffffff) + size > b->rom_size : at + size > BIOS_BYTES))))
            return n;
        m->fetch_n(m, at, bytes, sizeof bytes);
        words[n] = size == 2 ? bytes[0] | (uint32_t)bytes[1] << 8 :
                   bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
        DpFlowInfo f;
        memset(&f, 0, sizeof f);
        m->isa->flow(bytes, at | (tag & 1u ? DP_ARM_THUMB : 0), &f);
        if (f.kind != DP_FLOW_SEQ) return f.kind == DP_FLOW_COND && n > 4 ? n - 3 : n + 1;
    }
    return n;
}

static void ask(Gba *g, DpMachine *m, uint32_t tag, int rom) {
    uint32_t words[RUN_MAX];
    gba_native_request(g->src->native, tag, words, run_words(g, m, tag, rom, words), rom);
}

static inline Hot *line(Gba *g, uint32_t tag) { return &g->hot[(tag * 2654435761u >> 12) & (HOT - 1)]; }

// The line of a site the machine does not know yet: what the compiler has of it, and a request
// when it has nothing.
static Hot *learn(Gba *g, DpMachine *m, Hot *h, uint32_t tag, uint32_t word, int rom, const uint8_t *code) {
    GbaSite site;
    const int known = gba_native_site(g->src->native, tag, word, &site);
    memset(h, 0, sizeof *h);
    h->key = (uint64_t)tag + 1;
    h->word = word;
    h->rom = rom;
    h->site = site.site;
    h->covered = known >= 0;
    if (known > 0) {
        h->step = site.step;
        h->block = site.block;
        h->length = site.length;
        h->entry = site.entry;
        h->last = site.last;
    } else if (known < 0) {
        h->wanted = 1;
        h->covered = 1;
        h->entry = 1;
    }
    return h;
}

// The code of a run changed under it: every site of the machine is asked for again.
static void stale(Gba *g, Hot *h) {
    gba_native_stale(g->src->native, h->site);
    ++g->rewritten;
    memset(g->hot, 0, sizeof g->hot);
    g->pass.active = 0;
}

// The kernel looked at the whole block: it runs from now on, until an interrupt source it has
// not met ready is met so.
static void looked(Gba *g, Hot *h) {
    h->looks++;
    h->seen |= g->pass.seen;
    g->pass.active = 0;
}

// The kernel looks at a block instruction by instruction before the block runs it: its probes
// and its interrupt forks are asked at each of them. The instruction belongs to the look in
// progress when it follows the one before (a probe replays the instruction it looks at); anything
// else abandons the look: three abandoned looks count as a complete one.
static int looking(Gba *g, uint32_t tag) {
    if (!g->pass.active) return 0;
    Hot *e = line(g, g->pass.entry);
    const int held = e->key == (uint64_t)g->pass.entry + 1;
    const unsigned size = tag & 1 ? 2u : 4u;
    const uint32_t next = g->pass.entry + g->pass.progress * size;
    if (tag == next && g->pass.progress < g->pass.n) {
        g->pass.progress++;
        g->pass.seen |= irq_ready(g) & ((1u << IRQ_SOURCES) - 1);
        if (g->pass.progress == g->pass.n) {
            if (held) looked(g, e);
            g->pass.active = 0;
        }
        return 1;
    }
    if (tag == next - size) return 1;   // replayed
    if (held && ++e->abandons >= 3) looked(g, e);
    g->pass.active = 0;
    return 0;
}

// A block: the kernel looks at it once, then it runs as a whole.
static int look(Gba *g, Hot *h) {
    const uint32_t tag = (uint32_t)(h->key - 1);
    const uint32_t ready = irq_ready(g) & ((1u << IRQ_SOURCES) - 1);
    if (h->looks && !(ready & ~h->seen)) return h->block(g->bus);
    g->pass.entry = tag;
    g->pass.n = h->length;
    g->pass.progress = 1;
    g->pass.seen = ready;
    g->pass.active = 1;
    if (h->length == 1) looked(g, h);
    return h->step(g->bus);
}

static void gba_settle(DpMachine *m) {
    GbaNative *native = ((Gba *)m->impl)->src->native;
    if (native) gba_native_settle(native);
}

// One kernel step: a block where the kernel has looked, one step elsewhere, the core for code
// just discovered. `ran` receives the instructions executed.
static int native_step(Gba *g, DpMachine *m, unsigned *ran) {
    GbaBus *b = g->bus;
    if (b->halted && !gba_wake(b)) return 0;
    const uint32_t tag = b->cpu.r[15] | (b->cpu.cpsr & A4_T ? 1u : 0u);
    const uint32_t pc = tag & ~1u;
    const unsigned size = tag & 1 ? 2u : 4u;
    int rom = 0;
    const uint8_t *code;
    if (b->hle && pc < BIOS_BYTES) {   // the services of the firmware run in C
        gba_step(b);
        ++g->bios;
        ++*ran;
        return 1;
    }
    if ((pc & (size - 1)) || !(code = code_at(b, pc, size, &rom))) {   // off alignment, or a memory that answers nothing
        gba_step(b);
        ++g->fallback;
        ++*ran;
        return 1;
    }
    const uint32_t word = gba_load(code, size);
    Hot *h = line(g, tag);
    if (h->key != (uint64_t)tag + 1 || (!h->rom && h->word != word)) h = learn(g, m, h, tag, word, rom, code);
    if (h->wanted && ++h->hits >= g->src->ask_after) {
        GbaSite site;
        if (gba_native_site(g->src->native, tag, word, &site) < 0) ask(g, m, tag, rom);
        h->wanted = 0;
    }
    if ((!h->step || (h->last && !h->entry)) && h->site) {   // known to the compiler: its code may have arrived (never waited for)
        GbaSite site = { h->site };
        if (gba_native_poll(&site)) {
            h->step = site.step;
            h->block = site.block;
            h->length = site.length;
            h->entry = site.entry;
            h->last = site.last;
        }
    }
    if (h->last && !h->entry && !h->requested) {   // the kernel steps in here: the run from here is asked for too
        ask(g, m, tag, rom);
        h->requested = 1;
    }
    if (!h->step) {   // just discovered: on its way to the compiler
        gba_step(b);
        ++g->fallback;
        ++*ran;
        return 1;
    }
    const int r = g->src->blocks && !looking(g, tag) && h->block ? look(g, h) : h->step(b);
    if (r < 0) {
        stale(g, h);
        *ran += -r;
        return 1;
    }
    if (!r) return 0;   // asleep, and nothing wakes the processor yet
    *ran += r;
    if (r > 1) {
        ++g->block_runs;
        g->block_steps += r;
        if (!h->rom && g->obs)   // the words of the run, for the recompiler
            for (unsigned k = 1; k < (unsigned)r; k++) note_ram_code(g, m, pc + k * size);
    } else ++g->native_steps;
    return 1;
}
#endif

// One instruction, plus the sleep and the BIOS services in C it leads to.
static int step_one(Gba *g, DpMachine *m) {
    GbaBus *b = g->bus;
    const unsigned lost = b->hle_lost;
    unsigned ran = 0;
    if (g->obs) note_ram_code(g, m, b->cpu.r[15]);
    int ok = 0;
    for (unsigned n = 0; n < 200000u; n++) {
        int awake = 1;
#ifdef DP_GBA_NATIVE
        if (g->src->native) awake = native_step(g, m, &ran);
        else
#endif
        {
            gba_step(b);
            ++g->fallback;
            ++ran;
        }
        gba_frame_end(b);
        if (b->audio.count > GBA_AUDIO_FRAMES / 2) drain(g);
        if (b->hle_missing & ~g->src->hle_missing) __atomic_fetch_or(&g->src->hle_missing, b->hle_missing, __ATOMIC_RELAXED);
        if (b->hle_lost != lost) { __atomic_fetch_add(&g->src->hle_lost, 1, __ATOMIC_RELAXED); break; }
        if (awake && !b->halted && !(b->hle && b->cpu.r[15] < BIOS_BYTES)) { ok = 1; break; }
    }
    m->ran += ran;
    return ok;   // 0: asleep with no interrupt coming, or left for an address of the firmware
}

static int gba_run(DpMachine *m) {
    Gba *g = m->impl;
    m->ran = 0;
    // `mov lr, pc` and the jump after it, or the two halves of a Thumb call, are one call for the decoder
    uint32_t pc = gba_pc(m);
    uint8_t b[8];
    gba_peek_n(m, pc, b, sizeof b);
    DpFlowInfo f;
    memset(&f, 0, sizeof f);
    m->isa->flow(b, pc, &f);
    unsigned half = (pc & DP_ARM_THUMB) ? 2 : 4;
    if (!step_one(g, m)) { video_pump(g); return 0; }
    if (f.kind == DP_FLOW_CALL && f.length == 2 * half && gba_pc(m) == pc + half) {
        int ok = step_one(g, m);
        video_pump(g);
        return ok;
    }
    video_pump(g);
    return 1;
}

static int gba_invert_condition(DpMachine *m, int cond) { return dp_arm_invert_condition(&((Gba *)m->impl)->bus->cpu.cpsr, cond); }

static int gba_cut_pc(DpMachine *m, uint32_t pc) {
    const Gba *g = m->impl;
    pc &= ~DP_ARM_THUMB;
    if (ram_offset(pc) >= 0 || (g->src->bios && pc < BIOS_BYTES)) return 0;
    return !(gba_in_cart(pc) && (pc & 0x1ffffff) < g->bus->rom_size);
}
static int gba_cut_sp(DpMachine *m) { return ram_offset(((Gba *)m->impl)->bus->cpu.r[13] - 4) < 0; }

// the handler the BIOS calls for every interrupt
static unsigned gba_vector_seeds(DpMachine *m, uint32_t *out, unsigned max) {
    const Gba *g = m->impl;
    uint32_t h = gba_load(g->bus->iwram + 0x7ffc, 4);
    if (!max) return 0;
    h = h & 1u ? (h - 1u) | DP_ARM_THUMB : h & ~3u;
    if (!h || gba_cut_pc(m, h) || gba_rom_index(m, h) < 0) return 0;
    out[0] = h;
    return 1;
}

static uint8_t gba_data_dest(DpMachine *m, uint32_t a) {
    (void)m;
    switch (a >> 24) {
    case 4: a &= 0xffffff; return a >= 0xa0 && a < 0xa8 ? DP_DEST_SAMPLE : a >= 0x60 && a < 0xa0 ? DP_DEST_AUDIO : DP_DEST_NONE;
    case 5: return DP_DEST_CRAM;
    case 6: return DP_DEST_VRAM;
    case 7: return DP_DEST_OAM;
    case 14: case 15: return DP_DEST_SRAM;
    default: return DP_DEST_NONE;
    }
}

#define PADS (DP_IN_UP | DP_IN_DOWN | DP_IN_LEFT | DP_IN_RIGHT | DP_IN_B1 | DP_IN_B2 | DP_IN_START | DP_IN_SELECT | DP_IN_C | DP_IN_X)
static void gba_set_input(DpMachine *m, uint32_t mask) {
    static const uint32_t bit[10] = { DP_IN_B1, DP_IN_B2, DP_IN_SELECT, DP_IN_START, DP_IN_RIGHT, DP_IN_LEFT, DP_IN_UP, DP_IN_DOWN, DP_IN_X, DP_IN_C };
    unsigned pressed = 0;
    for (unsigned i = 0; i < 10; i++) if (mask & bit[i]) pressed |= 1u << i;
    GbaBus *b = ((Gba *)m->impl)->bus;
    if (pressed != (~(unsigned)b->keys & 1023u)) gba_keys(b, pressed);
}
static const uint32_t gba_pads[] = {
    0, DP_IN_B1, DP_IN_START, DP_IN_B2, DP_IN_UP, DP_IN_DOWN, DP_IN_LEFT, DP_IN_RIGHT, DP_IN_SELECT, DP_IN_C, DP_IN_X,
    DP_IN_B1, DP_IN_RIGHT, DP_IN_RIGHT | DP_IN_B1, DP_IN_RIGHT | DP_IN_B2,
};

static void gba_poke(DpMachine *m, uint32_t a, uint8_t v) {
    Gba *g = m->impl;
    int64_t p = paged(a);
    if (p >= 0) { ((uint8_t *)g->bus)[MEM_OFF + (size_t)p] = v; touch(g, (unsigned)(p / PAGE)); }
}

// The blocks report a transfer to the kernel themselves only when something listens to its bytes.
static void gba_observe(DpMachine *m, const DpObservers *o, void *user) {
    Gba *g = m->impl;
    g->obs = o;
    g->user = user;
    g->view.obs = o && (o->on_read || o->on_write) ? o : NULL;
}
static uint64_t gba_frame(DpMachine *m) { return ((Gba *)m->impl)->bus->frames; }

static int gba_get_regs(DpMachine *m, DpRegState *out) {
    const Armv4tState *c = &((Gba *)m->impl)->bus->cpu;
    dp_regstate_clear(out);
    for (unsigned i = 0; i < DP_ARMR_NREGS && i < DP_REG_N; i++) { out->v[i] = c->r[i]; out->known[i] = 0x0F; }
    return 1;
}

static unsigned gba_audio_out(DpMachine *m, int16_t *st, unsigned max) {
    Gba *g = m->impl;
    if (!g->audio) { g->bus->audio.count = 0; g->audio = malloc(AUDIO_FRAMES * 4); return 0; }   // capture starts with the first reader
    drain(g);
    unsigned n = 0;
    for (; n < max && g->audio_count; n++, g->audio_count--) {
        memcpy(st + 2 * n, g->audio + 2 * g->audio_head, 4);
        g->audio_head = (g->audio_head + 1) % AUDIO_FRAMES;
    }
    return n;
}

static int gba_render(DpMachine *m, uint32_t *argb, unsigned cap, int *w, int *h) {
    Gba *g = m->impl;
    if (cap < 240u * 160u) return 0;
    video_pump(g);
#ifdef DP_HAS_GBA_VULKAN
    if (g->video_active && g->vk) {
        if (g->video_need_full) return 0;
        if (!m0_vk_read(g->vk, argb)) {
            fprintf(stderr, "gba: video readback failed; using software\n");
        } else {
            if (g->video_compare) {
                if (getenv("DEEPEEL_GBA_VIDEO_INJECT")) argb[80u * 240u + 120u] ^= 1u;
                unsigned differing = 0;
                for (unsigned y = 0; y < 160; ++y)
                    for (unsigned x = 0; x < 240; ++x) {
                        uint32_t c = g->bus->pixels[y][x];
                        uint32_t expected = 0xff000000u | ((c & 31u) << 19) | ((c & 992u) << 6) |
                                            ((c >> 10 & 31u) << 3);
                        if (argb[y * 240 + x] != expected) {
                            if (!differing && g->video_mismatches < 8) {
                                fprintf(stderr, "gba video compare frame %llu line %u x %u software=%08x Vulkan=%08x regs:",
                                        (unsigned long long)g->bus->frames, y, x, expected, argb[y * 240 + x]);
                                for (unsigned i = 0; i < GBA_CAPTURE_REG_WORDS; ++i)
                                    fprintf(stderr, " %08x", g->video_last_regs[y * GBA_CAPTURE_REG_WORDS + i]);
                                fprintf(stderr, "\npatches=%u used=%u:", g->video_last_patches, g->video_last_used);
                                for (unsigned i = 0; i < g->video_last_patches && i < 64; ++i)
                                    if (g->video_last_patch[i].line <= y)
                                        fprintf(stderr, " [line=%u dst=%x size=%u]", g->video_last_patch[i].line,
                                                g->video_last_patch[i].dst, g->video_last_patch[i].size);
                                fprintf(stderr, "\n");
                            }
                            differing = 1;
                        }
                    }
                if (differing) g->video_mismatches++;
            }
            *w = 240; *h = 160;
            return 1;
        }
    }
#endif
    for (unsigned y = 0; y < 160; y++)
        for (unsigned x = 0; x < 240; x++) {
            uint32_t c = g->bus->pixels[y][x];
            argb[y * 240 + x] = 0xff000000u | ((c & 31u) << 19) | ((c & 992u) << 6) | ((c >> 10 & 31u) << 3);
        }
    *w = 240; *h = 160;
    return 1;
}

// -- hooks --------------------------------------------------------------------

// technique 2: an instruction that reads the keypad forks one state per pad held
static int gba_event_probe(void *user, DpMachine *m, uint32_t pc, const uint8_t *bytes, unsigned k, uint8_t *save) {
    (void)user;
    static const uint32_t pads[] = { 0, DP_IN_B1, DP_IN_B2, DP_IN_B1 | DP_IN_B2, DP_IN_UP, DP_IN_DOWN, DP_IN_LEFT,
                                     DP_IN_RIGHT, DP_IN_START, DP_IN_SELECT, DP_IN_C, DP_IN_X };
    Gba *g = m->impl;
    unsigned nfull = m->pad_full ? dp_pad_count(m->input_bits) : 0;
    if (k >= (nfull ? nfull : sizeof pads / sizeof *pads)) return 0;
    uint32_t address;
    if (!dp_arm_load_address(bytes, pc & DP_ARM_THUMB, g->bus->cpu.r, g->bus->cpu.cpsr, &address) || (address & ~3u) != 0x04000130u) return 0;
    uint8_t *pre = malloc(gba_state_bytes(m));
    if (!pre) return 0;
    const DpObservers *obs = g->obs;
    g->obs = NULL;   // the dry run is not part of the exploration
    g->view.obs = NULL;
    g->video_probe++;
    gba_save(m, pre);
    g->view.pad_armed = 1; g->pad_seen = 0;
    int hit = gba_run(m) && g->pad_seen;
    g->view.pad_armed = 0;
    gba_restore(m, pre);
    if (hit) {
        gba_set_input(m, nfull ? dp_pad_subset(m->input_bits, k) : pads[k]);
        gba_run(m);   // the probe instruction runs again, with the pad held
        gba_save(m, save);
        gba_restore(m, pre);
    }
    g->video_probe--;
    gba_observe(m, obs, g->user);
    free(pre);
    return hit;
}

// IRQ forks: one state per enabled source pending
static uint32_t irq_ready(const Gba *g) {
    const GbaBus *b = g->bus;
    return (b->cpu.cpsr & A4_I) || !b->ime ? 0 : b->ie & ~b->pending & ((1u << IRQ_SOURCES) - 1);
}
static int gba_irq_source_alt(void *user, DpMachine *m, unsigned source, unsigned delay, uint8_t *save) {
    (void)user;
    Gba *g = m->impl;
    GbaBus *b = g->bus;
    if (delay != 1 || source >= IRQ_SOURCES || !(irq_ready(g) >> source & 1u)) return 0;
    const uint16_t pending = b->pending;
    const uint32_t at = b->irq_at;
    const unsigned high = b->irq_high, attention = b->attention;
    b->pending |= (uint16_t)(1u << source);
    gba_irq_update(b, b->now - 2);   // recognised before the next instruction
    gba_save(m, save);
    b->pending = pending; b->irq_at = at; b->irq_high = high; b->attention = attention;
    __atomic_add_fetch(&g->src->irq_forks[source], 1, __ATOMIC_RELAXED);
    return 1;
}
static uint64_t gba_irq_source_ready(void *user, DpMachine *m) {
    (void)user;
    const Gba *g = m->impl;
    uint32_t ready = irq_ready(g);
    if (g->src->irq_cap)
        for (uint32_t bits = ready; bits; bits &= bits - 1) {
            unsigned source = (unsigned)__builtin_ctz(bits);
            if (__atomic_load_n(&g->src->irq_forks[source], __ATOMIC_RELAXED) >= g->src->irq_cap) ready &= ~(1u << source);
        }
    return ready;
}

static const DpPlatformHooks gba_hooks = { .event_probe = gba_event_probe, .irq_source_count = IRQ_SOURCES, .irq_source_alt = gba_irq_source_alt,
                                           .irq_source_ready = gba_irq_source_ready };
const DpPlatformHooks *dp_machine_gba_hooks(void) { return &gba_hooks; }
const DpPlatform *dp_machine_gba_platform(void) { return dp_platform_gba(); }

// -- life cycle ---------------------------------------------------------------

static void source_release(GbaSource *s) {
    if (!s || __atomic_sub_fetch(&s->refs, 1, __ATOMIC_ACQ_REL)) return;
#ifdef DP_GBA_NATIVE
    gba_native_close(s->native);
#endif
    if (s->pages) dp_pages_close(s->pages);
    free(s->image); gba_code_free(s->code); free(s);
}

static void gba_close(DpMachine *m) {
    Gba *g = m->impl;
#ifdef DP_HAS_GBA_VULKAN
    if (g->video_active) {
        if (video_machine == g) video_machine = NULL;
        gba_capture_detach();
        m0_vc_close(&g->capture);
        if (g->vk) m0_vk_close(g->vk);
        g->video_active = 0;
    }
#endif
    if (g->src->native && (g->native_steps || g->fallback || g->block_runs))
        fprintf(stderr, "gba native: steps=%llu blocks=%llu instructions=%llu core=%llu bios=%llu rewritten=%llu\n",
                (unsigned long long)g->native_steps, (unsigned long long)g->block_runs, (unsigned long long)g->block_steps,
                (unsigned long long)g->fallback, (unsigned long long)g->bios, (unsigned long long)g->rewritten);
    source_release(g->src);
    free(g->bus); free(g->audio); free(g);
    free(m);
}

static DpMachine *instance(GbaSource *src) {
    DpMachine *m = calloc(1, sizeof *m);
    Gba *g = calloc(1, sizeof *g);
    GbaBus *b = calloc(1, sizeof *b);
    if (!m || !g || !b || !gba_init(b, src->bios, src->bios ? BIOS_BYTES : 0, src->image, src->rom_size)) { free(m); free(g); free(b); return NULL; }
    const char *eeprom = getenv("GBA_EEPROM_CYCLES");   // recorder profile (core/emuprofile.c)
    if (eeprom && *eeprom) b->eeprom_cycles = (unsigned)strtoul(eeprom, NULL, 0);
    const char *prefetch = getenv("GBA_MGBA_PREFETCH"); b->prefetch_mgba = prefetch && *prefetch == '1';
    m->impl = g;
    g->bus = b;
    g->src = src;
    g->video_soft_line0 = gba_draw_line_calls;
    __atomic_add_fetch(&src->refs, 1, __ATOMIC_ACQ_REL);
    bind(g);
    const int received = !b->rom_size;   // multiboot: the image was copied to the external RAM, there is no cartridge
    if (received) for (size_t i = 0; i * 256 < src->rom_size; i++) g->view.from[i] = 1;
    for (unsigned p = 0; p < NPAGES; p++) touch(g, p);
    m->name = "gba";
    m->plat = dp_platform_gba();
    m->isa = dp_isa_arm920t();   // the same ARMv4T instruction set
    m->ran = 1;
#ifdef DP_GBA_NATIVE
    m->settle = gba_settle;
#endif
    m->work_ram_base = 0x02000000u; m->work_ram_len = 0x40000;
    m->ram_index = gba_ram_index; m->ram_addr = gba_ram_addr; m->ram_size = RAM_SIZE;
    m->ram_view = gba_ram_view; m->ram_view_len = RAM_SIZE;
    m->domains = gba_domains;
    m->input_bits = PADS;
    m->state_bytes = gba_state_bytes;
    m->save = gba_save;
    m->load = gba_restore;
    m->state_write = gba_state_write;
    m->state_read = gba_state_read;
    m->fetch = gba_peek;
    m->fetch_n = gba_peek_n;
    m->vector_seeds = gba_vector_seeds;
    m->poke = gba_poke;
    m->rom_index = gba_rom_index;
    m->linear = 1;
    m->code_base = received ? 0x02000000u : 0x08000000u;
    m->run = gba_run;
    m->pc = gba_pc;
    m->set_pc = gba_set_pc;
    m->invert_condition = gba_invert_condition;
    m->cut_pc = gba_cut_pc;
    m->cut_sp = gba_cut_sp;
    m->data_dest = gba_data_dest;
    m->state_hash = gba_state_hash;
    m->ctx_reg_hash = gba_ctx_reg_hash;
    m->frame = gba_frame;
    m->set_input = gba_set_input;
    m->frame_ns = 16742706;
    m->play_pads = gba_pads; m->n_play_pads = sizeof gba_pads / sizeof *gba_pads;
    m->observe = gba_observe;
    m->get_regs = gba_get_regs;
    m->audio_read = gba_audio_out;
    m->render = gba_render;
    m->close = gba_close;
    return m;
}

static DpMachine *gba_clone(DpMachine *m, unsigned worker) {
    (void)worker;
    DpMachine *c = instance(((Gba *)m->impl)->src);
    if (c) c->clone = gba_clone;
    return c;
}

// read a file at the end of the image
static int append(GbaSource *s, const char *path, size_t exact) {
    FILE *f = fopen(path, "rb");
    long n = -1;
    if (f && !fseek(f, 0, SEEK_END)) n = ftell(f);
    uint8_t *grown = n > 0 && n <= 0x2000000 && (!exact || (size_t)n == exact) ? realloc(s->image, s->image_size + (size_t)n) : NULL;
    if (grown) s->image = grown;
    int ok = grown && !fseek(f, 0, SEEK_SET) && fread(grown + s->image_size, 1, (size_t)n, f) == (size_t)n;
    if (f) fclose(f);
    if (ok) s->image_size += (size_t)n;
    else fprintf(stderr, "gba: %s: %s\n", path, exact ? "expected a 16384-byte BIOS" : "cannot read a cartridge of 32 MiB at most");
    return ok;
}

static int video_mode_parse(const char *name)
{
    if (!name || !*name) return GBA_VIDEO_SOFT;
    if (!strcmp(name, "soft") || !strcmp(name, "logiciel") || !strcmp(name, "sdl")) return GBA_VIDEO_SOFT;
    if (!strcmp(name, "vulkan") || !strcmp(name, "vk")) return GBA_VIDEO_VULKAN;
    if (!strcmp(name, "compare") || !strcmp(name, "comparaison")) return GBA_VIDEO_COMPARE;
    return -1;
}

DpMachine *dp_machine_gba(const DpGbaOptions *o) {
    GbaSource *s = calloc(1, sizeof *s);
    DpMachine *m = NULL;
    if (!s) return NULL;
    s->refs = 1;
    s->irq_cap = o->irq_cap;
    s->code = calloc(1, sizeof *s->code);
    char path[1100];
    const char *pages = NULL;
    if (!s->code || !append(s, o->rom_path, 0)) goto done;
    s->rom_size = s->image_size;
    if (o->bios_path) {
        if (!append(s, o->bios_path, BIOS_BYTES)) goto done;
        s->bios = s->image + s->rom_size;
    }
    if (o->state_dir) {
        mkdir(o->state_dir, 0777);
        if (snprintf(path, sizeof path, "%s/gbapages.bin", o->state_dir) >= (int)sizeof path) goto done;
        pages = path;
    }
    s->pages = dp_pages_open(pages);
    if (s->pages) m = instance(s);
    if (m) m->clone = gba_clone;
    const char *video_name = o->video ? o->video : getenv("DEEPEEL_GBA_VIDEO");
    const int video_mode = video_mode_parse(video_name);
    if (video_mode < 0) {
        fprintf(stderr, "gba: unknown video mode %s (expected soft, vulkan or compare)\n", video_name);
        if (m) { m->close(m); m = NULL; }
        goto done;
    }
    if (m) video_setup((Gba *)m->impl, (unsigned)video_mode);
#ifdef DP_GBA_NATIVE
    s->blocks = !getenv("DP_GBA_SINGLE_STEP");
    s->ask_after = getenv("DP_GBA_ASK_AFTER") ? (unsigned)strtoul(getenv("DP_GBA_ASK_AFTER"), NULL, 0) : ASK_AFTER;
    if (m && !getenv("DP_GBA_NO_NATIVE"))
        s->native = gba_native_open((unsigned)(sizeof(GbaBus) ^ sizeof(GbaNativeView) * 2654435761u));
#endif
done:
    source_release(s);   // the instance holds the reference now
    return m;
}

const uint8_t *dp_gba_image(DpMachine *m, size_t *size) {
    const GbaSource *s = ((Gba *)m->impl)->src;
    *size = s->image_size;
    return s->image;
}
size_t dp_gba_rom_size(DpMachine *m) { return ((Gba *)m->impl)->src->rom_size; }

#define RAM_CODE_HEADER "deepeel-gba-ram-v1\n"

void dp_gba_read_ram_code(DpMachine *m, const char *path) {
    GbaSource *s = ((Gba *)m->impl)->src;
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[128], class[16], mode[16];
    uint32_t at, size, word;
    int ok = fgets(line, sizeof line, f) && !strcmp(line, RAM_CODE_HEADER);
    if (!ok) fprintf(stderr, "deepeel gba: %s is not a map of the code in RAM\n", path);
    while (ok && fgets(line, sizeof line, f)) {
        if (sscanf(line, "%x %u %15s %15s %x", &at, &size, class, mode, &word) != 5) continue;
        const int64_t r = ram_offset(at + m->code_base);
        const unsigned thumb = !strcmp(mode, "thumb"), natural = !strcmp(class, "natural");
        if (r < 0) continue;
        const uint32_t i = (uint32_t)(r < 0x40000 ? r + 0x8000 : r - 0x40000) >> 1;
        record_ram_word(s, i, thumb, word, natural);
    }
    fclose(f);
}

int dp_gba_save_ram_code(DpMachine *m, const char *path) {
    char tmp[1400];
    FILE *f = snprintf(tmp, sizeof tmp, "%s.tmp", path) < (int)sizeof tmp ? fopen(tmp, "w") : NULL;
    if (f) {
        fputs(RAM_CODE_HEADER, f);
        dp_gba_write_ram_code(m, f);
        const int bad = ferror(f);
        if (!fclose(f) && !bad && !rename(tmp, path)) return 1;
        unlink(tmp);
    }
    fprintf(stderr, "deepeel gba: cannot write %s\n", path);
    return 0;
}

void dp_gba_write_ram_code(DpMachine *m, FILE *out) {
    const GbaSource *s = ((Gba *)m->impl)->src;
    for (uint32_t i = 0; i < GBA_CODE_RAM; i++)
        for (unsigned thumb = 0; thumb < 2; thumb++)
            if (s->code->seen[GBA_CODE_ROM + i] >> thumb & 1) {
                uint32_t offset = (i < 0x4000 ? 0x03000000u + 2 * i : 0x02000000u + 2 * (i - 0x4000)) - m->code_base;
                const char *kind = s->natural[i] >> thumb & 1 ? "natural" : "forced";
                const GbaVariant *v = s->code->variants[i][thumb];
                uint32_t word = s->code->word[i][thumb];
                for (;;) {
                    fprintf(out, "%x %u %s %s %x\n", offset, thumb ? 2 : 4, kind, thumb ? "thumb" : "arm", word);
                    if (!v) break;
                    word = v->word;
                    v = v->next;
                }
            }
}

void dp_gba_report(DpMachine *m, FILE *out) {
    const GbaSource *s = ((Gba *)m->impl)->src;
    static const char *const kinds[] = { "none", "SRAM", "flash 64 KiB", "flash 128 KiB", "EEPROM" };
    unsigned forks = 0, capped = 0, ram = 0;
    for (unsigned i = 0; i < IRQ_SOURCES; i++) { forks += s->irq_forks[i]; capped += s->irq_cap && s->irq_forks[i] >= s->irq_cap; }
    for (uint32_t i = 0; i < GBA_CODE_RAM; i++) ram += (unsigned)__builtin_popcount(s->code->seen[GBA_CODE_ROM + i]);
    fprintf(out, "gba: %s firmware, cartridge %zu bytes, backup memory: %s\n", s->bios ? "BIOS" : "HLE", s->rom_size, kinds[((Gba *)m->impl)->bus->save_kind]);
    fprintf(out, "gba: %u instructions met in RAM, %u interrupt forks, %u sources stopped at the cap of %u\n", ram, forks, capped, s->irq_cap);
    fprintf(out, "gba: %u distinct pages stored (%u KiB)\n", dp_pages_count(s->pages), dp_pages_count(s->pages) * (PAGE / 1024));
    if (s->hle_missing || s->hle_lost) fprintf(out, "gba: BIOS services asked for and not provided: mask %08x; %u paths left for an address of the BIOS\n", s->hle_missing, s->hle_lost);
    const Gba *g = m->impl;
    static const char *const video_names[] = { "soft", "vulkan", "compare" };
    const unsigned vm = g->video_mode < 3 ? g->video_mode : 0;
    fprintf(out, "gba: video %s, %u GPU frames, %lu software compositor lines, %u mismatches, %u dropped, %llu invalidations\n",
            video_names[vm], g->video_gpu_frames, gba_draw_line_calls - g->video_soft_line0,
            g->video_mismatches, g->video_dropped, (unsigned long long)g->video_epoch);
}
