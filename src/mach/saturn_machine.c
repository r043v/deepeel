#include <pthread.h>
#include "explore/origin.h"
#include "saturn_disc.h"
#include "core/dirty.h"
#include "desync/decode.h"
#include "dsy4/typemap.h"
#include "../core/evlog_saturn.h"
#include "../platform/saturn/saturn_platform.h"
#include "../core/coverage.h"
#include "../core/dpmovie.h"
#include "../core/dsy_capture.h"
#include "dsy4/domain_map.h"
#include "../core/sha256.h"
#include "saturn_vdp.h"
#ifdef DP_HAS_SATURN_VULKAN
#include "saturn_vulkan.h"
#include "pc_frontend.h"
#endif
#include "saturn_devices.h"
#include "saturn_replay.h"
#include "saturn_nvram.h"
#include "saturn_layout.h"
#include "../explore/core.h"

#include <inttypes.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#ifdef DP_HAS_GUI
#include <SDL.h>
#endif

#define RAM_SIZE (2 * SATURN_WRAM_SIZE)
#define ORIGINAL UINT32_C(0x80000000)

static _Atomic uint32_t g_cd_commands_max;   // the most CD commands any explored path issued
typedef struct {
    uint32_t *pixels;
    unsigned width, height;
} SaturnCapturePicture;

typedef struct {
    uint32_t pc;
    uint64_t hits;
    uint8_t code[16];
} SatCovRow;

typedef struct {
    pthread_mutex_t lock;
    SatCovRow *rows;
    size_t count, cap;
    uint32_t *table;          /* row index + 1, open addressing */
    size_t table_cap;
} SatCovShared;

typedef struct {
    DpMachine machine;
    Saturn runtime;
#ifdef DP_HAS_SATURN_VULKAN
    SaturnVulkan *video;
    int video_selected, direct_window;
#ifdef DP_HAS_SATURN_VULKAN
    PcFrontend pc;   // the window, when the run shows one
#endif
#endif
#ifdef DP_HAS_GUI
    SDL_GameController *controller;
    SDL_Thread *emulation_thread;
    SDL_sem *frame_start, *frame_done;
    int frame_ok, stop_thread;
    SDL_AudioDeviceID audio_device;
    atomic_uint keys;
    int controller_init, audio_init;
#endif
    unsigned audio_count;
    int16_t audio_pcm[2048];
    uint64_t streams_read;
    FILE *code_rows;       // DEEPEEL_SAT_CODE_DIR: the instructions this worker executed, for the recompiler
    uint8_t *code_seen;    // the (address, opcode) pairs already written, hashed
    uint8_t stream_seen[1u << 16];   // one bit per 2 KiB sector of a disc (512 Ki sectors: 1 GiB)
    uint64_t source_hash;
    uint32_t source[RAM_SIZE + 0x80000];   // WRAM and VDP1 command/texture RAM
    const SaturnImage *image;
    const DpSaturnDisc *disc;   // the ROM space of the disc, shared by the clones
    DpSaturnDisc *disc_own;     // set in the machine that built it
    const DpSaturnPad *pads;
    unsigned pad_count;
    const DpObservers *observers;
    void (*processing_cb)(void *user, const DpProcEvent *);
    void *processing_user;
    SaturnCapturePicture *capture_picture;
    int omit_capture_image, fast_playback;
    struct SatDm *dm;   // capture scratch (see saturn_declare)
    SaturnBiosProfile bios_profile;
    const char *handoff_capture;
    uint64_t game_entry_frame;   // first movie frame where the real BIOS reaches the disc IP entry
    void *user;
    int alternate;
    int trace_cd, trace_after_cd;
    uint32_t trace_pc[8];
    unsigned trace_count;
    int probe_framebuffer;
    uint32_t watch_address, watch_length;
    uint64_t watch_from;
    uint64_t framebuffer_reads, framebuffer_writes, framebuffer_nonzero_writes;
    DpDirty *dirty;       // pages of this structure written since the last collection
    int dirty_tried;
    unsigned keep_same;   // the snapshot the machine was just put back in (DP_KEEP_SLOTS: none): the pages this wrote are not out of date for it
    struct SatKeep { uint8_t *data; uint64_t *stale; } kept[DP_KEEP_SLOTS];   // the machine's own snapshots, and their pages out of date
    int tvstat_armed, tvstat_seen;   // event probe: did the next instruction read TVSTAT?
    _Atomic uint64_t stops[SATURN_ADDRESS_ERROR + 1];
    _Atomic uint64_t *shared_stops;
    _Atomic uint64_t dma_unsupported;
    _Atomic uint64_t *shared_dma_unsupported;
    struct Sh2Site { uint64_t key, hits; } *sites;
    size_t site_count, site_cap;
    int site_error;
    _Atomic uint32_t coverage_storage[2048];
    _Atomic uint32_t *coverage_words;
    SatCovShared *cov;
    int cov_own;
} DpSaturn;

static uint64_t host_mono_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static int frame_debug(void)
{
    static int on = -1;
    if (on < 0) on = getenv("DEEPEEL_SAT_FRAMEDBG") != NULL ||
                   (getenv("DEEPEEL_SAT_VDPDBG") && atoi(getenv("DEEPEEL_SAT_VDPDBG")) > 0);
    return on;
}

static int64_t ram_index(DpMachine *m, uint32_t addr)
{
    (void)m;
    const uint32_t a = saturn_physical(addr);
    if (a - SATURN_WRAM_L < SATURN_WRAM_SIZE) return a - SATURN_WRAM_L;
    if (a - SATURN_WRAM_H < SATURN_WRAM_SIZE) return SATURN_WRAM_SIZE + (a - SATURN_WRAM_H);
    return -1;
}

static uint32_t ram_addr(DpMachine *m, uint32_t index)
{
    (void)m;
    return index < SATURN_WRAM_SIZE ? SATURN_WRAM_L + index : SATURN_WRAM_H + index - SATURN_WRAM_SIZE;
}

static const uint8_t *ram_view(DpMachine *m)
{
    return ((DpSaturn *)m->impl)->runtime.state.wram;
}

static size_t hardware_bytes(const DpSaturn *s)
{
    return s->runtime.cart_ram_enabled ? sizeof(SaturnState) : offsetof(SaturnState, cart_ram);
}

// A saved state (the snapshots, the kernel's spool and forks) is the Saturn state raw, a memcpy of SaturnState: its
// layout is not its own to know, so every saved state starts with a tag naming the layout that wrote it.  A state of
// another layout is refused with a message instead of being read as another arrangement of the same bytes.
static const uint8_t state_tag[16] = { 'D', 'P', 'S', 'A', 'T', 'S', 'T', 0, 0, 0, 0, 0, 0, 0, 0, '0' + DP_SAT_LAYOUT };

static uint32_t bytes(DpMachine *m)
{
    const DpSaturn *s = m->impl;
    return sizeof state_tag + hardware_bytes(s) + sizeof s->source_hash + sizeof s->source;
}

static void sync_vdp1(DpSaturn *s)
{
    if (!s->runtime.access_vdp1) return;
    s->runtime.access_vdp1(s, 0, SATURN_VDP1_READ);
    s->runtime.access_vdp1(s, 1, SATURN_VDP1_READ);
}

static void save(DpMachine *m, uint8_t *out)
{
    DpSaturn *s = m->impl;
    sync_vdp1(s);
    const size_t hw = hardware_bytes(s);
    memcpy(out, state_tag, sizeof state_tag);
    memcpy(out + sizeof state_tag, &s->runtime.state, hw);
    memcpy(out + sizeof state_tag + hw, &s->source_hash, sizeof s->source_hash);
    memcpy(out + sizeof state_tag + hw + sizeof s->source_hash, s->source, sizeof s->source);
}

static void load(DpMachine *m, const uint8_t *in)
{
    DpSaturn *s = m->impl;
    if (s->runtime.access_vdp1) {
        s->runtime.access_vdp1(s, 0, SATURN_VDP1_OVERWRITE);
        s->runtime.access_vdp1(s, 1, SATURN_VDP1_OVERWRITE);
    }
    if (memcmp(in, state_tag, sizeof state_tag)) {
        fprintf(stderr, "deepeel saturn: not loading a state saved by another layout of the Saturn state (tag)");
        for (unsigned i = 0; i < sizeof state_tag; i++) fprintf(stderr, " %02x", in[i]);
        fprintf(stderr, "; this build reads layout %d)\n", DP_SAT_LAYOUT);
        return;   // the machine keeps its state
    }
    const size_t hw = hardware_bytes(s);
    memcpy(&s->runtime.state, in + sizeof state_tag, hw);
    DP_SAT_RESYNC(&s->runtime);   // the pointer to the executing SH-2 is not part of the state
    memcpy(&s->source_hash, in + sizeof state_tag + hw, sizeof s->source_hash);
    memcpy(s->source, in + sizeof state_tag + hw + sizeof s->source_hash, sizeof s->source);
    s->alternate = 0;
}

// The machine's own snapshots (DpMachine.keep / rewind): each one knows which pages of the machine were written since it
// was taken, and only those are copied, either way.
#define KEEP_WORDS ((sizeof(DpSaturn) / DP_DIRTY_PAGE + 64) / 64)

static void keep_stale(void *user, size_t from, size_t to)
{
    DpSaturn *s = user;
    for (unsigned k = 0; k < DP_KEEP_SLOTS; k++)
        if (s->kept[k].data && k != s->keep_same)
            for (size_t p = from / DP_DIRTY_PAGE; p < to / DP_DIRTY_PAGE; p++) s->kept[k].stale[p / 64] |= 1ull << (p % 64);
}

static void keep_segment(DpSaturn *s, uint8_t *data, size_t from, size_t to, uint8_t *live, size_t size, int rewind)
{
    const size_t start = (size_t)(live - (uint8_t *)s);
    if (from < start) from = start;
    if (to > start + size) to = start + size;
    if (from >= to) return;
    if (rewind) memcpy((uint8_t *)s + from, data + (from - start), to - from);
    else memcpy(data + (from - start), (uint8_t *)s + from, to - from);
}

static void keep_collect(DpSaturn *s, unsigned same)
{
    s->keep_same = same;
    if (!dp_dirty_collect(s->dirty, keep_stale, s)) { s->keep_same = DP_KEEP_SLOTS; keep_stale(s, 0, KEEP_WORDS * 64 * DP_DIRTY_PAGE); }
}

static void keep_copy(DpSaturn *s, struct SatKeep *k, int rewind)
{
    keep_collect(s, DP_KEEP_SLOTS);
    const size_t hw = hardware_bytes(s);
    uint8_t *state = k->data + sizeof state_tag, *source = state + hw + sizeof s->source_hash;
    for (size_t w = 0; w < KEEP_WORDS; w++)
        while (k->stale[w]) {
            const unsigned bit = (unsigned)__builtin_ctzll(k->stale[w]);
            unsigned end = bit;
            while (end < 64 && k->stale[w] >> end & 1u) end++;
            k->stale[w] &= end == 64 ? (1ull << bit) - 1 : ~(((1ull << (end - bit)) - 1) << bit);
            const size_t from = (w * 64 + bit) * DP_DIRTY_PAGE, to = (w * 64 + end) * DP_DIRTY_PAGE;
            keep_segment(s, state, from, to, (uint8_t *)&s->runtime.state, hw, rewind);
            keep_segment(s, source, from, to, (uint8_t *)s->source, sizeof s->source, rewind);
        }
    if (rewind) memcpy(&s->source_hash, state + hw, sizeof s->source_hash);
    else memcpy(state + hw, &s->source_hash, sizeof s->source_hash);
    if (rewind) keep_collect(s, (unsigned)(k - s->kept));
}

static int keep_ready(DpSaturn *s)
{
    if (!s->dirty_tried) {
        s->dirty_tried = 1;
        if (!getenv("DEEPEEL_SAT_FULL_COPIES")) s->dirty = dp_dirty_open(s, sizeof *s);
    }
    return s->dirty != NULL;
}

static const uint8_t *keep(DpMachine *m, unsigned slot)
{
    DpSaturn *s = m->impl;
    if (!keep_ready(s)) return NULL;
    struct SatKeep *k = &s->kept[slot];
    if (!k->data) {
        uint8_t *data = malloc(bytes(m));
        k->stale = malloc(KEEP_WORDS * sizeof *k->stale);
        if (!data || !k->stale) { free(data); free(k->stale); k->stale = NULL; return NULL; }
        memset(k->stale, 0xff, KEEP_WORDS * sizeof *k->stale);
        memcpy(data, state_tag, sizeof state_tag);
        k->data = data;
    }
    sync_vdp1(s);
    keep_copy(s, k, 0);
    return k->data;
}

static void rewind_to(DpMachine *m, unsigned slot)
{
    DpSaturn *s = m->impl;
    if (s->runtime.access_vdp1) {
        s->runtime.access_vdp1(s, 0, SATURN_VDP1_OVERWRITE);
        s->runtime.access_vdp1(s, 1, SATURN_VDP1_OVERWRITE);
    }
    keep_copy(s, &s->kept[slot], 1);
    DP_SAT_RESYNC(&s->runtime);
    s->alternate = 0;
}

// Part [at, at + len) of a saved state, from `from`, into the machine.
static void put_state(DpSaturn *s, size_t at, const uint8_t *from, size_t len)
{
    const size_t hw = hardware_bytes(s);
    const struct { uint8_t *live; size_t size; } parts[] = {
        { NULL, sizeof state_tag }, { (uint8_t *)&s->runtime.state, hw },
        { (uint8_t *)&s->source_hash, sizeof s->source_hash }, { (uint8_t *)s->source, sizeof s->source },
    };
    size_t start = 0;
    for (unsigned i = 0; i < sizeof parts / sizeof *parts; start += parts[i++].size) {
        const size_t a = at > start ? at : start, end = start + parts[i].size, b = at + len < end ? at + len : end;
        if (parts[i].live && a < b) memcpy(parts[i].live + (a - start), from + (a - at), b - a);
    }
}

// DpMachine.load_over: `base` is borrowed as a snapshot of the machine; going back to it copies the pages written since.
static int load_over(DpMachine *m, const uint8_t *base, const uint16_t *pages, uint32_t count, const uint8_t *data)
{
    DpSaturn *s = m->impl;
    struct SatKeep *k = &s->kept[DP_KEEP_BASE];
    if (!base) { k->data = NULL; return 1; }
    if (!keep_ready(s) || memcmp(base, state_tag, sizeof state_tag)) return 0;
    if (!k->stale && !(k->stale = malloc(KEEP_WORDS * sizeof *k->stale))) return 0;
    if (k->data != base) {
        memset(k->stale, 0xff, KEEP_WORDS * sizeof *k->stale);
        k->data = (uint8_t *)base;   // only read: nothing takes a snapshot in this slot
    }
    rewind_to(m, DP_KEEP_BASE);
    const size_t total = bytes(m);
    for (uint32_t i = 0; i < count; i++, data += DP_STATE_PAGE) {
        const size_t at = (size_t)pages[i] * DP_STATE_PAGE;
        put_state(s, at, data, total - at < DP_STATE_PAGE ? total - at : DP_STATE_PAGE);
    }
    DP_SAT_RESYNC(&s->runtime);
    return 1;
}

static void mark_pages(uint64_t *pages, size_t from, size_t to)
{
    for (size_t p = from / DP_STATE_PAGE; from < to && p <= (to - 1) / DP_STATE_PAGE; p++) pages[p / 64] |= 1ull << (p % 64);
}

static const uint8_t *written_over(DpMachine *m, uint64_t *pages)
{
    DpSaturn *s = m->impl;
    const struct SatKeep *k = &s->kept[DP_KEEP_BASE];
    if (!k->data || !s->dirty) return NULL;
    sync_vdp1(s);
    keep_collect(s, DP_KEEP_SLOTS);
    const size_t hw = hardware_bytes(s), state = (size_t)((uint8_t *)&s->runtime.state - (uint8_t *)s), source = (size_t)((uint8_t *)s->source - (uint8_t *)s);
    const size_t hash = sizeof state_tag + hw, saved = hash + sizeof s->source_hash;
    memset(pages, 0, (bytes(m) / DP_STATE_PAGE + 64) / 64 * sizeof *pages);
    mark_pages(pages, hash, saved);   // not followed: always compared
    for (size_t w = 0; w < KEEP_WORDS; w++)
        for (uint64_t left = k->stale[w]; left; left &= left - 1) {
            const size_t at = (w * 64 + (size_t)__builtin_ctzll(left)) * DP_DIRTY_PAGE, end = at + DP_DIRTY_PAGE;
            const size_t a = at > state ? at : state, b = end < state + hw ? end : state + hw;
            if (a < b) mark_pages(pages, sizeof state_tag + a - state, sizeof state_tag + b - state);
            const size_t c = at > source ? at : source, d = end < source + sizeof s->source ? end : source + sizeof s->source;
            if (c < d) mark_pages(pages, saved + c - source, saved + d - source);
        }
    return k->data;
}

uint8_t *dp_saturn_rom_build(DpMachine *m, size_t *size, uint8_t **known, const char *uses)
{
    DpSaturn *s = m->impl;
    const SaturnImage *image = s->image;
    if (!s->disc) s->disc = s->disc_own = dp_saturn_disc_open(image);
    if (uses && s->disc_own && !dp_saturn_disc_uses(s->disc_own, uses)) return NULL;
    const size_t total = image->size + dp_saturn_disc_size(s->disc);
    uint8_t *rom = calloc(total ? total : 1, 1);
    if (!rom) return NULL;
    memcpy(rom, image->bytes, image->size);
    dp_saturn_disc_fill(s->disc, rom);
    *known = dp_saturn_disc_known(s->disc);
    *size = total;
    return rom;
}

int dp_saturn_report_files(DpMachine *m, const DpCoreResult *r, FILE *out, const char *list)
{
    return dp_saturn_disc_report(((DpSaturn *)m->impl)->disc, r->flags, out, list);
}

static uint64_t stream_progress(DpMachine *m)
{
    return ((const DpSaturn *)m->impl)->streams_read;
}

// A sector of a stream (no place in the ROM map) that is read for the first time counts as progress.
static void stream_note(DpSaturn *s, uint32_t addr)
{
    if (addr < SATURN_DISC_WINDOW || !s->disc || dp_saturn_disc_index(s->disc, addr - SATURN_DISC_WINDOW) >= 0) return;
    const uint32_t sector = (addr - SATURN_DISC_WINDOW) / 2048u;
    if (sector >= sizeof s->stream_seen * 8u || s->stream_seen[sector >> 3] & 1u << (sector & 7u)) return;
    s->stream_seen[sector >> 3] |= (uint8_t)(1u << (sector & 7u));
    s->streams_read++;
}

#define SATURN_COV_HEADER "# deepeel saturn coverage v1: bank offset flags hits @address ~context\n"

static void saturn_v1_row(FILE *out, uint32_t pc, uint64_t hits, const uint8_t code[16], unsigned flags)
{
    uint64_t hi = 0, lo = 0;
    for (unsigned i = 0; i < 8; i++) hi = hi << 8 | code[i];
    for (unsigned i = 8; i < 16; i++) lo = lo << 8 | code[i];
    fprintf(out, "%02x %04x %x %" PRIu64 " @%08" PRIx32 " ~%016" PRIx64 " ~%016" PRIx64 "\n",
            pc >> 14, pc & 0x3fffu, flags, hits, pc, hi, lo);
}

// One v1 row with the 16 bytes at the instruction for each instruction executed from work RAM, again when an
// overlay puts other code at its address: the campaign's native build translates them.
static void code_row(DpSaturn *s, uint32_t pc)
{
    const uint32_t p = saturn_physical(pc);
    const int64_t at = ram_index(&s->machine, p);
    if (at < 0 || (at & 1)) return;
    const uint8_t *b = s->runtime.state.wram + at;
    const uint16_t op = (uint16_t)(b[0] << 8 | b[1]);
    // once for each (address, opcode): code that rewrites itself back and forth is written twice, not at every turn
    const uint32_t key = (((uint32_t)at >> 1) * 0x9e3779b1u) ^ ((uint32_t)op * 0x85ebca6bu);
    const uint32_t bit = key >> 8;
    if (s->code_seen[bit >> 3] & 1u << (bit & 7u)) return;
    s->code_seen[bit >> 3] |= (uint8_t)(1u << (bit & 7u));
    const size_t left = 2 * SATURN_WRAM_SIZE - (size_t)at;
    uint8_t code[16] = {0};
    memcpy(code, b, left < 16 ? left : 16);
    saturn_v1_row(s->code_rows, p, 1, code, 0x21u);
}

static void code_rows_open(DpSaturn *s)
{
    const char *dir = getenv("DEEPEEL_SAT_CODE_DIR");
    if (!dir) return;
    char path[1400];
    snprintf(path, sizeof path, "%s/code-%ld-%llx.partial.cov", dir, (long)getpid(), (unsigned long long)(uintptr_t)s);
    s->code_seen = calloc(1u << 21, 1);   // a bit for each of 2^24 hashes of (address, opcode)
    if (!s->code_seen || !(s->code_rows = fopen(path, "w"))) return;
    setvbuf(s->code_rows, NULL, _IOLBF, 0);   // a worker may be stopped at any time
    fputs(SATURN_COV_HEADER, s->code_rows);
}

// Disc window addresses (observation only) map to ROM indices; -1 without the explorer's ROM space.
static int64_t disc_rom_index(const DpSaturn *s, uint32_t addr)
{
    return addr >= SATURN_DISC_WINDOW && s->disc ? dp_saturn_disc_index(s->disc, addr - SATURN_DISC_WINDOW) : -1;
}

static int64_t rom_index(DpMachine *m, uint32_t addr)
{
    const DpSaturn *s = m->impl;
    const int64_t disc = disc_rom_index(s, addr);
    if (disc >= 0) return disc;
    const int64_t index = ram_index(m, addr);
    if (index < 0 || !(s->source[index] & ORIGINAL)) return -1;
    return (s->source[index] & ~ORIGINAL) - 1;
}

static uint32_t source_get(DpMachine *m, uint32_t index)
{
    const DpSaturn *s = m->impl;
    return s->source[index] & ~ORIGINAL;
}

static uint64_t mix(uint64_t value)
{
    value = (value ^ (value >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    value = (value ^ (value >> 27)) * UINT64_C(0x94d049bb133111eb);
    return value ^ (value >> 31);
}

static void source_set(DpMachine *m, uint32_t index, uint32_t origin)
{
    DpSaturn *s = m->impl;
    const uint64_t key = (uint64_t)index << 32;
    const uint32_t previous = s->source[index];
    if (previous != origin) {
        s->source_hash ^= mix(key | previous) ^ mix(key | origin);
        s->source[index] = origin;
    }
}

// Where the work RAM of a loaded state came from: the runs of bytes it shares with the ROM space.
static void scout_sources(DpMachine *m)
{
    static DpOrigin *origin; static int tried;   // one game per process, shared by its workers
    static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
    DpSaturn *s = m->impl;
    pthread_mutex_lock(&mu);
    if (!tried) {
        size_t size = 0;
        uint8_t *known = NULL, *rom = dp_saturn_rom_build(m, &size, &known, NULL);
        free(known);
        origin = dp_origin_new(rom, size);
        tried = 1;
    }
    pthread_mutex_unlock(&mu);
    memset(s->source, 0, sizeof s->source);
    s->source_hash = 0;
    DpOriginRun run;
    for (size_t at = 0; origin && dp_origin_next(origin, s->runtime.state.wram, RAM_SIZE, &at, &run); )
        for (size_t i = run.start; i < run.end; i++) source_set(m, (uint32_t)i, (uint32_t)(run.from + (i - run.start) + 1) | ORIGINAL);
}

uint8_t *dp_saturn_rom_file(const char *path, size_t *size)
{
    SaturnImage image;
    char error[256];
    if (!saturn_image_open(&image, path, 0, 0, error, sizeof error)) { fprintf(stderr, "deepeel saturn: %s\n", error); return NULL; }
    DpMachine *m = dp_machine_saturn(&image);
    uint8_t *known = NULL, *rom = m ? dp_saturn_rom_build(m, size, &known, NULL) : NULL;
    free(known);
    if (m) m->close(m);
    saturn_image_close(&image);
    return rom;
}

static int scout_load(DpMachine *m, const char *path)
{
    DpSaturn *s = m->impl;
    if (!saturn_scout_read(&s->runtime, path)) return 0;
    s->alternate = 0;
    scout_sources(m);
    return 1;
}

static uint8_t fetch(DpMachine *m, uint32_t addr)
{
    return saturn_peek(&((DpSaturn *)m->impl)->runtime, addr);
}

// Instruction bytes, straight from work RAM where they all are there (the kernel asks them at every step).
static void fetch_n(DpMachine *m, uint32_t addr, uint8_t *out, unsigned n)
{
    const Saturn *s = &((DpSaturn *)m->impl)->runtime;
    const uint32_t a = saturn_bus_address(addr);
    if (a - SATURN_WRAM_H <= SATURN_WRAM_SIZE - n) memcpy(out, s->state.wram + SATURN_WRAM_SIZE + (a - SATURN_WRAM_H), n);
    else if (a - SATURN_WRAM_L <= SATURN_WRAM_SIZE - n) memcpy(out, s->state.wram + (a - SATURN_WRAM_L), n);
    else for (unsigned i = 0; i < n; i++) out[i] = saturn_peek(s, addr + i);
}

static void poke(DpMachine *m, uint32_t addr, uint8_t value)
{
    DpSaturn *s = m->impl;
    const int64_t index = ram_index(m, addr);
    if (index >= 0 && fetch(m, addr) != value) source_set(m, (uint32_t)index, 0);
    saturn_poke(&s->runtime, addr, value);
}

static uint32_t pc(DpMachine *m)
{
    return DP_SAT_CPU_M(&((DpSaturn *)m->impl)->runtime.state).pc;
}

static void set_pc(DpMachine *m, uint32_t addr)
{
    SaturnCpu *cpu = &DP_SAT_CPU_M(&((DpSaturn *)m->impl)->runtime.state);
    cpu->pc = addr;
    cpu->stop = SATURN_RUNNING;
}

static int alternate(DpMachine *m, int cond)
{
    (void)cond;
    ((DpSaturn *)m->impl)->alternate = 1;
    return 1;
}

static _Atomic uint32_t g_last_stop_pc, g_last_fault_pc, g_last_pr, g_last_prev_pc;   // diagnostic: pc of the most recent stop (any worker)

static _Atomic int g_trace_armed;   // DP_SATURN_TRACE_AFTER_CD: instruction trace starts at the first CD "Change Dir" write

static void record_progress(DpSaturn *s, uint32_t previous)
{
    const SaturnState *state = &s->runtime.state;
    if (state->dma_unsupported != previous)
        atomic_fetch_add_explicit(s->shared_dma_unsupported, state->dma_unsupported - previous, memory_order_relaxed);
    if (state->cdb.commands > atomic_load_explicit(&g_cd_commands_max, memory_order_relaxed))
        atomic_store_explicit(&g_cd_commands_max, state->cdb.commands, memory_order_relaxed);
}

static void record_stop(DpSaturn *s, uint32_t before)
{
    const SaturnCpu *cpu = &DP_SAT_CPU_M(&s->runtime.state);
    if (getenv("DEEPEEL_SAT_PC"))
        fprintf(stderr, "stop %d r2=%08x sp=%08x pc=%08x fault_pc=%08x prev=%08x pr=%08x\n",
                (int)cpu->stop, (unsigned)cpu->r[2], (unsigned)cpu->r[15],
                (unsigned)cpu->pc, (unsigned)cpu->fault_pc, (unsigned)before, (unsigned)cpu->pr);
    atomic_fetch_add_explicit(&s->shared_stops[cpu->stop], 1, memory_order_relaxed);
    atomic_store_explicit(&g_last_stop_pc, cpu->pc, memory_order_relaxed);
    atomic_store_explicit(&g_last_fault_pc, cpu->fault_pc, memory_order_relaxed);
    atomic_store_explicit(&g_last_prev_pc, before, memory_order_relaxed);
    atomic_store_explicit(&g_last_pr, cpu->pr, memory_order_relaxed);
}

static int run(DpMachine *m)
{
    DpSaturn *s = m->impl;
    const uint32_t previous = s->runtime.state.dma_unsupported;
    const uint32_t before = DP_SAT_CPU_M(&s->runtime.state).pc;
    if (!s->game_entry_frame && saturn_physical(before) == s->image->entry)
        s->game_entry_frame = s->runtime.state.frame + 1;
    static int tr = -1; if (tr < 0) tr = getenv("DP_SATURN_TRACE") != NULL;
    if (tr && (!getenv("DP_SATURN_TRACE_AFTER_CD") || atomic_load_explicit(&g_trace_armed, memory_order_relaxed))) fprintf(stderr, "T %08x %04x r0=%08x r1=%08x pr=%08x sr=%08x pend=%x r3=%08x r14=%08x ims=%08x r2=%08x r4=%08x r5=%08x r12=%08x\n", before, (saturn_peek(&s->runtime, before) << 8) | saturn_peek(&s->runtime, before + 1), DP_SAT_CPU_M(&s->runtime.state).r[0], DP_SAT_CPU_M(&s->runtime.state).r[1], DP_SAT_CPU_M(&s->runtime.state).pr, DP_SAT_CPU_M(&s->runtime.state).sr, DP_SAT_IRQ_PENDING_M(&s->runtime.state), DP_SAT_CPU_M(&s->runtime.state).r[3], DP_SAT_CPU_M(&s->runtime.state).r[14], (saturn_peek(&s->runtime, 0x25fe00a0) << 24) | (saturn_peek(&s->runtime, 0x25fe00a1) << 16) | (saturn_peek(&s->runtime, 0x25fe00a2) << 8) | saturn_peek(&s->runtime, 0x25fe00a3), DP_SAT_CPU_M(&s->runtime.state).r[2], DP_SAT_CPU_M(&s->runtime.state).r[4], DP_SAT_CPU_M(&s->runtime.state).r[5], DP_SAT_CPU_M(&s->runtime.state).r[12]);
    static int64_t watchpc = -2; if (watchpc == -2) watchpc = getenv("DEEPEEL_SAT_WATCHPC") ? (int64_t)strtoul(getenv("DEEPEEL_SAT_WATCHPC"), NULL, 16) : -1;
    if (watchpc >= 0 && before == (uint32_t)watchpc) { const uint32_t *r = DP_SAT_CPU_M(&s->runtime.state).r; fprintf(stderr, "watch pc=%08x frame=%llu r0..r7=%08x %08x %08x %08x %08x %08x %08x %08x r8..r13=%08x %08x %08x %08x %08x %08x r14=%08x r15=%08x pr=%08x gbr=%08x phase=%u clock=%llu\n", before, (unsigned long long)s->runtime.state.frame, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10], r[11], r[12], r[13], r[14], r[15], (unsigned)DP_SAT_CPU_M(&s->runtime.state).pr, (unsigned)DP_SAT_CPU_M(&s->runtime.state).gbr, s->runtime.state.video_phase, (unsigned long long)s->runtime.state.cycles); }
    {   // DEEPEEL_SAT_PCHIT=ADDR[,ADDR...]: per-frame hit counts of the listed PCs (diagnostic);
        // DEEPEEL_SAT_PCHIT_FROM/_TO select the printed frame window (default 1280..1320)
        static uint32_t hit_pc[4]; static unsigned hit_n; static int hit_init = -1, hit_trace;
        static unsigned long long hit_count[4], hit_frame = ~0ull;
        static unsigned long long hit_from = 1280, hit_to = 1320;
        if (hit_init < 0) {
            hit_init = 0;
            hit_trace = getenv("DEEPEEL_SAT_PCHIT_TRACE") != NULL;
            const char *spec = getenv("DEEPEEL_SAT_PCHIT");
            if (spec) { const char *p = spec; while (*p && hit_n < 4) { char *e; hit_pc[hit_n++] = (uint32_t)strtoul(p, &e, 16); if (*e != ',') break; p = e + 1; } }
            if (getenv("DEEPEEL_SAT_PCHIT_FROM")) hit_from = strtoull(getenv("DEEPEEL_SAT_PCHIT_FROM"), NULL, 10);
            if (getenv("DEEPEEL_SAT_PCHIT_TO")) hit_to = strtoull(getenv("DEEPEEL_SAT_PCHIT_TO"), NULL, 10);
        }
        if (hit_n) {
            const unsigned long long f = (unsigned long long)s->runtime.state.frame;
            if (f != hit_frame) {
                if (hit_frame >= hit_from && hit_frame <= hit_to) {
                    fprintf(stderr, "pchit frame=%llu", hit_frame);
                    for (unsigned i = 0; i < hit_n; i++) fprintf(stderr, " %08x=%llu", hit_pc[i], hit_count[i]);
                    fputc('\n', stderr);
                }
                hit_frame = f;
                memset(hit_count, 0, sizeof hit_count);
            }
            for (unsigned i = 0; i < hit_n; i++) if (before == hit_pc[i]) {
                hit_count[i]++;
                if (hit_trace && f >= hit_from && f <= hit_to)
                    fprintf(stderr, "pctrace frame=%llu pc=%08x pr=%08x clock=%llu\n",
                            f, (unsigned)before, (unsigned)DP_SAT_CPU_M(&s->runtime.state).pr,
                            (unsigned long long)s->runtime.state.cycles);
            }
        }
    }
    {   // DEEPEEL_SAT_HIST=F: from frame F, count the master PCs (16-byte buckets); the top ones are printed every 100 frames (diagnostic)
        static long hf = -2; static uint32_t hb[1 << 16]; static uint64_t hn;
        if (hf == -2) hf = getenv("DEEPEEL_SAT_HIST") ? atol(getenv("DEEPEEL_SAT_HIST")) : -1;
        if (hf >= 0 && (long)s->runtime.state.frame >= hf && ((before >= 0x06000000u && before < 0x06100000u) || (getenv("DEEPEEL_SAT_HIST_ROM") && before < 0x00080000u))) {
            hb[(before >> 4) & 0xffff]++;
            {   // DEEPEEL_SAT_HIST_EACH=1: print the eight hottest buckets of every frame instead of every 20M instructions (same output shape as the reference's REF_HIST)
                static int each = -1; static uint64_t ef = ~0ull; static uint32_t eb[1 << 16];
                if (each < 0) each = getenv("DEEPEEL_SAT_HIST_EACH") != NULL;
                if (each) {
                    if (ef != s->runtime.state.frame) {
                        if (ef != ~0ull) { fprintf(stderr, "hist frame=%llu", (unsigned long long)ef);
                            for (int k = 0; k < 8; k++) { unsigned bi = 0; for (unsigned i = 1; i < (1u << 16); i++) if (eb[i] > eb[bi]) bi = i; fprintf(stderr, " %08x:%u", 0x06000000u | (bi << 4), eb[bi]); eb[bi] = 0; }
                            fputc('\n', stderr); }
                        memset(eb, 0, sizeof eb); ef = s->runtime.state.frame;
                    }
                    eb[(before >> 4) & 0xffff]++;   // the BIOS ROM (DEEPEEL_SAT_HIST_ROM) shares the table: its buckets print as 0x06000000 | offset too
                }
            }
            if (++hn % 20000000u == 0) {
                for (int k = 0; k < 60; k++) { unsigned bi = 0; for (unsigned i = 1; i < (1u << 16); i++) if (hb[i] > hb[bi]) bi = i; fprintf(stderr, "hist %08x %u\n", 0x06000000u | (bi << 4), hb[bi]); hb[bi] = 0; }
                memset(hb, 0, sizeof hb);
            }
        }
    }
    // Exploration ends a forced path on an illegal instruction or an odd fetch; replay takes the exception.
    s->runtime.stop_on_fault = 1;
    const int ok = saturn_step_branch(&s->runtime, s->alternate);
    s->runtime.stop_on_fault = 0;
    s->alternate = 0;
    record_progress(s, previous);
    if (!ok) record_stop(s, before);
    return ok;
}

static uint64_t cpu_hash(const SaturnCpu *c)
{
    uint64_t h = 1469598103934665603ull;
    for (unsigned i = 0; i < 16; i++) h = (h ^ c->r[i]) * 1099511628211ull;
    return h ^ mix((uint64_t)c->sr << 32 | c->pr) ^
           mix((uint64_t)c->gbr << 32 | c->vbr) ^ mix((uint64_t)c->mach << 32 | c->macl);
}

static uint64_t ctx_hash(DpMachine *m)
{
    return cpu_hash(&DP_SAT_CPU_M(&((DpSaturn *)m->impl)->runtime.state));
}

// The processors that run beside the master: a master that waits for one of them (a job of the slave, a command of
// the sound driver, a DMA, the SCU DSP) repeats its own state while the machine advances.  Their free-running
// phases (timers, sound samples) are left out: they never line up again and would hide every real repeat.
static uint64_t side_hash(const SaturnState *hw)
{
    uint64_t h = 0;
    if (hw->slave_on && !hw->slave_wait) {
        const SaturnCpu *c = &DP_SAT_CPU_S(hw);
        h ^= mix(cpu_hash(c) + 1) ^ mix((uint64_t)c->pc << 8 | (unsigned)c->stop);
    }
    if (hw->snd.on) {
        uint64_t k = 1469598103934665603ull;
        for (unsigned i = 0; i < 8; i++) k = (k ^ ((uint64_t)hw->snd.d[i] << 32 | hw->snd.a[i])) * 1099511628211ull;
        h ^= mix(k + 2) ^ mix((uint64_t)hw->snd.pc << 24 | (uint64_t)hw->snd.sr << 8 | hw->snd.stopped);
    }
    for (unsigned i = 0; i < 2; i++)
        if (hw->dmac[i].active) h ^= mix(((uint64_t)hw->dmac[i].sar << 32 | hw->dmac[i].dar) + i) ^ mix((uint64_t)hw->dmac[i].tcr << 8 | (3 + i));
    if (hw->scu_dsp.execute && !hw->scu_dsp.paused)
        h ^= mix((uint64_t)hw->scu_dsp.pc << 40 | (uint64_t)hw->scu_dsp.lop << 8 | 5) ^ mix(hw->scu_dsp.ac ^ (uint64_t)hw->scu_dsp.p << 8);
    return h;
}

static uint64_t state_hash(DpMachine *m)
{
    DpSaturn *s = m->impl;
    const SaturnState *hw = &s->runtime.state;
    const uint64_t timing = (uint64_t)hw->video_phase << 32 | (uint32_t)DP_SAT_IRQ_PENDING_M(hw) << 8 | DP_SAT_IRQ_HOLD_M(hw);
    const uint64_t smpc_timing = ((hw->smpc_done ? hw->smpc_done - hw->cycles : 0) << 1) |
                                 hw->master_nmi_pending | ((uint64_t)hw->smpc_dot352 << 63);
    const uint64_t sprite_timing = (uint64_t)hw->vdp1_drawing | ((uint64_t)(uint32_t)hw->vdp1_credit << 8) |
                                   ((uint64_t)(hw->vdp1_cur & 0x7ffffu) << 40) ^ ((uint64_t)(hw->vdp1_ret & 0x7ffffu) << 20) ^
                                   ((uint64_t)hw->vdp1_manual_pending << 63);
    uint64_t rtc = hw->smpc_time_set;
    for (unsigned i = 0; i < sizeof hw->smpc_rtc; i++) rtc = (rtc << 8) | hw->smpc_rtc[i];
#ifdef SATURN_HAS_SH2_CORES
    const uint64_t irq = ((uint64_t)hw->sh2[1].irq_pending << 16) |
        ((uint64_t)hw->sh2[1].irq_hold << 8) | (hw->sh2[1].irq_pipe << 1) | hw->sh2[0].irq_pipe;
#else
    const uint64_t irq = hw->irq_pipe;
#endif
    return mix(irq) ^ ctx_hash(m) ^ mix(pc(m)) ^ hw->memory_hash ^ mix(s->source_hash) ^ mix(timing) ^
           side_hash(hw) ^ mix(sprite_timing) ^ mix(smpc_timing) ^ mix(rtc) ^ mix(hw->smpc_rtc_next - hw->cycles) ^ mix(saturn_cd_signature(&hw->cdb));
}

static int get_regs(DpMachine *m, DpRegState *out)
{
    const SaturnCpu *c = &DP_SAT_CPU_M(&((DpSaturn *)m->impl)->runtime.state);
    dp_regstate_clear(out);
    for (unsigned i = 0; i < 16; i++) {
        out->v[i] = c->r[i];
        out->known[i] = 15;
    }
    out->v[DP_SH2R_PR] = c->pr; out->known[DP_SH2R_PR] = 15;
    out->v[DP_SH2R_GBR] = c->gbr; out->known[DP_SH2R_GBR] = 15;
    return 1;
}

static uint8_t data_dest(DpMachine *m, uint32_t addr)
{
    (void)m;
    const uint32_t a = saturn_physical(addr);
    if (a - SATURN_VDP1 < 0x100000 || a - SATURN_VDP2 < 0x80000) return DP_DEST_VRAM;
    if (a - 0x05f00000u < 0x1000) return DP_DEST_CRAM;
    if (a - 0x05a00000u < 0x80000) return DP_DEST_SAMPLE;
    if (a - 0x05b00000u < 0x1000) return DP_DEST_MUSIC;
    if (a - 0x00180000u < 0x10000) return DP_DEST_SRAM;
    return DP_DEST_NONE;
}

// Direct DSY replay has a single owner. Both CPUs call this on that thread.
static struct Sh2Site *site_lookup(DpSaturn *s, uint64_t key)
{
    size_t i = ((key * UINT64_C(11400714819323198485)) >> 24) & (s->site_cap - 1);
    while (s->sites[i].hits && s->sites[i].key != key)
        i = (i + 1) & (s->site_cap - 1);
    return &s->sites[i];
}

static void record_site(DpSaturn *s, uint16_t opcode)
{
    const SaturnCpu *c = &DP_SAT_CPU_CUR(&s->runtime);
    // fetch sets fault_pc before observation. The branch PC commits after its slot.
    uint64_t key = ((uint64_t)s->runtime.state.in_slave << 49) |
        ((uint64_t)(c->fault_pc != c->pc) << 48) | ((uint64_t)c->fault_pc << 16) | opcode;
    if (s->site_count >= s->site_cap / 2) {
        size_t cap = s->site_cap;
        struct Sh2Site *old = s->sites;
        struct Sh2Site *table = calloc(cap * 2, sizeof *table);
        if (!table) { s->site_error = 1; return; }
        s->sites = table;
        s->site_cap *= 2;
        for (size_t i = 0; i < cap; i++)
            if (old[i].hits) *site_lookup(s, old[i].key) = old[i];
        free(old);
    }
    struct Sh2Site *site = site_lookup(s, key);
    if (!site->hits++) { site->key = key; s->site_count++; }
}

int dp_saturn_profile_sites(DpMachine *m)
{
    DpSaturn *s = m->impl;
    s->site_cap = 65536;
    s->sites = calloc(s->site_cap, sizeof *s->sites);
    return s->sites != NULL;
}

static int site_order(const void *a, const void *b)
{
    const struct Sh2Site *x = a, *y = b;
    return (x->key > y->key) - (x->key < y->key);
}

int dp_saturn_write_sites(DpMachine *m, const char *path)
{
    DpSaturn *s = m->impl;
    if (s->site_error) { errno = ENOMEM; return 0; }
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    size_t n = 0;
    for (size_t i = 0; i < s->site_cap; ++i)
        if (s->sites[i].hits) s->sites[n++] = s->sites[i];
    qsort(s->sites, n, sizeof *s->sites, site_order);
    fputs("deepeel-sh2-sites-v1\n", f);
    for (size_t i = 0; i < n; ++i) {
        uint64_t k = s->sites[i].key;
        fprintf(f, "%u %08x %04x %u %" PRIu64 "\n", (unsigned)(k >> 49),
                (unsigned)(k >> 16), (unsigned)(k & 65535), (unsigned)(k >> 48) & 1, s->sites[i].hits);
    }
    fprintf(f, "end %zu\n", n);
    free(s->sites);
    s->sites = NULL;
    int ok = !ferror(f);
    return fclose(f) == 0 && ok;
}

static int cov_bump(DpSaturn *s, uint32_t pc)
{
    SatCovShared *c = s->cov;
    if (!c) return 0;
    int found = 0;
    pthread_mutex_lock(&c->lock);
    if (c->table_cap) {
        size_t at = ((pc * 2654435761u) >> 8) & (c->table_cap - 1);
        while (c->table[at]) {
            SatCovRow *r = &c->rows[c->table[at] - 1];
            if (r->pc == pc) { if (r->hits != UINT64_MAX) r->hits++; found = 1; break; }
            at = (at + 1) & (c->table_cap - 1);
        }
    }
    pthread_mutex_unlock(&c->lock);
    return found;
}

static void cov_add(DpSaturn *s, uint32_t pc, const uint8_t code[16])
{
    SatCovShared *c = s->cov;
    if (!c) return;
    pthread_mutex_lock(&c->lock);
    if (c->count * 2 >= c->table_cap) {
        size_t cap = c->table_cap ? c->table_cap * 2 : 4096;
        uint32_t *table = calloc(cap, sizeof *table);
        if (!table) { pthread_mutex_unlock(&c->lock); return; }
        for (size_t i = 0; i < c->count; i++) {
            size_t at = ((c->rows[i].pc * 2654435761u) >> 8) & (cap - 1);
            while (table[at]) at = (at + 1) & (cap - 1);
            table[at] = (uint32_t)i + 1;
        }
        free(c->table);
        c->table = table;
        c->table_cap = cap;
    }
    size_t at = ((pc * 2654435761u) >> 8) & (c->table_cap - 1);
    while (c->table[at]) {
        SatCovRow *r = &c->rows[c->table[at] - 1];
        if (r->pc == pc) { if (r->hits != UINT64_MAX) r->hits++; pthread_mutex_unlock(&c->lock); return; }
        at = (at + 1) & (c->table_cap - 1);
    }
    if (c->count == c->cap) {
        size_t cap = c->cap ? c->cap * 2 : 4096;
        SatCovRow *rows = realloc(c->rows, cap * sizeof *rows);
        if (!rows) { pthread_mutex_unlock(&c->lock); return; }
        c->rows = rows;
        c->cap = cap;
    }
    SatCovRow *r = &c->rows[c->count];
    r->pc = pc;
    r->hits = 1;
    memcpy(r->code, code, 16);
    c->table[at] = (uint32_t)++c->count;
    pthread_mutex_unlock(&c->lock);
}

static int cov_order(const void *a, const void *b)
{
    const SatCovRow *x = a, *y = b;
    return (x->pc > y->pc) - (x->pc < y->pc);
}

static void cover_opcode(void *context, uint32_t pc, uint16_t opcode)
{
    DpSaturn *s = context;
    if (s->sites && !s->site_error) record_site(s, opcode);
    _Atomic uint32_t *slot = &s->coverage_words[opcode / 32];
    const uint32_t bit = UINT32_C(1) << (opcode % 32);
    if (!(atomic_load_explicit(slot, memory_order_relaxed) & bit))
        atomic_fetch_or_explicit(slot, bit, memory_order_relaxed);
    if (!cov_bump(s, pc)) {
        uint8_t code[16] = {0};
        for (unsigned i = 0; i < 16; i++) code[i] = saturn_peek(&s->runtime, pc + i);
        cov_add(s, pc, code);
    }
}

void dp_saturn_cover_sh2(DpMachine *m)
{
    DpSaturn *s = m->impl;
    s->coverage_words = s->coverage_storage;
    for (unsigned i = 0; i < 2048; ++i) atomic_init(&s->coverage_words[i], 0);
    if (!s->cov) {
        s->cov = calloc(1, sizeof *s->cov);
        if (s->cov) { pthread_mutex_init(&s->cov->lock, NULL); s->cov_own = 1; }
    }
    s->runtime.observe_opcode = cover_opcode;
}

int dp_saturn_write_sh2(DpMachine *m, const char *path)
{
    DpSaturn *s = m->impl;
    FILE *out = fopen(path, "w");
    if (!out) return 0;
    fputs(SATURN_COV_HEADER, out);
    if (s->cov) {
        pthread_mutex_lock(&s->cov->lock);
        const size_t count = s->cov->count;
        SatCovRow *rows = count ? malloc(count * sizeof *rows) : NULL;
        if (rows) memcpy(rows, s->cov->rows, count * sizeof *rows);
        pthread_mutex_unlock(&s->cov->lock);
        if (rows) {
            qsort(rows, count, sizeof *rows, cov_order);
            for (size_t i = 0; i < count; i++) saturn_v1_row(out, rows[i].pc, rows[i].hits, rows[i].code, 0x21u);
            free(rows);
        }
    }
    const int written = !ferror(out);
    return fclose(out) == 0 && written;
}

static int64_t device_index(DpMachine *m, uint32_t addr)
{
    const uint32_t off = saturn_physical(addr) - SATURN_VDP1;
    return off < 0x80000 ? (int64_t)RAM_SIZE + off : ram_index(m, addr);
}

static void bus_access(void *context, SaturnAccess access, uint32_t addr, uint8_t value)
{
    DpSaturn *s = context;
    DpMachine *m = &s->machine;
    const DpObservers *o = s->observers;
    // Count instruction fetches on the selected CPU, including slave catch-up.
    if (access == SATURN_FETCH && !(addr & 1)) {
#ifdef SATURN_HAS_SH2_CORES
        if (s->runtime.sh->irq_hold) --s->runtime.sh->irq_hold;
#else
        if (s->runtime.state.irq_hold) --s->runtime.state.irq_hold;
#endif
    }
#ifdef SATURN_HAS_DEVICE_READ
    // Device reads must not enter the CPU's recent-load queue.
    if (access == SATURN_DEVICE_WRITE) {
        const int64_t i = device_index(m, addr);
        if (i >= 0) source_set(m, (uint32_t)i, 0);
        return;
    }
    if (access == SATURN_DEVICE_READ) {
        if (o && o->on_rom) {
            const int64_t i = device_index(m, addr);
            const uint32_t origin = i >= 0 ? source_get(m, (uint32_t)i) : 0;
            if (origin) o->on_rom(s->user, origin - 1, i >= RAM_SIZE ? DP_ROM_VRAM : DP_ROM_READ);
        }
        return;
    }
#endif
    if (access == SATURN_FETCH && (addr & 1) == 0) {
        // DEEPEEL_SAT_PCHIT_FETCH=ADDR[,ADDR...]: per-frame execution counts from instruction fetches, so both
        // SH-2s are seen (the DEEPEEL_SAT_PCHIT probe only sees the master). Window _FROM/_TO as for PCHIT.
        static uint32_t fpc[8]; static unsigned fn; static int finit = -1;
        static unsigned long long fc[8], fm[8], fs[8], ff = ~0ull, ffrom = 1280, fto = 1320;
        static int ftrace;
        if (finit < 0) {
            finit = 0;
            ftrace = getenv("DEEPEEL_SAT_PCHIT_FETCH_TRACE") != NULL;
            const char *spec = getenv("DEEPEEL_SAT_PCHIT_FETCH");
            if (spec) { const char *p = spec; while (*p && fn < 8) { char *e; fpc[fn++] = (uint32_t)strtoul(p, &e, 16); if (*e != ',') break; p = e + 1; } }
            if (getenv("DEEPEEL_SAT_PCHIT_FROM")) ffrom = strtoull(getenv("DEEPEEL_SAT_PCHIT_FROM"), NULL, 10);
            if (getenv("DEEPEEL_SAT_PCHIT_TO")) fto = strtoull(getenv("DEEPEEL_SAT_PCHIT_TO"), NULL, 10);
        }
        if (fn) {
            const unsigned long long f = (unsigned long long)s->runtime.state.frame;
            if (f != ff) {
                if (ff >= ffrom && ff <= fto) {
                    fprintf(stderr, "pcfetch frame=%llu", ff);
                    for (unsigned i = 0; i < fn; i++) fprintf(stderr, " %08x=%llu/%llu", fpc[i], fm[i], fs[i]);
                    fputc('\n', stderr);
                }
                ff = f;
                memset(fc, 0, sizeof fc); memset(fm, 0, sizeof fm); memset(fs, 0, sizeof fs);
            }
            for (unsigned i = 0; i < fn; i++) if (addr == fpc[i]) {
                fc[i]++;
                if (s->runtime.state.in_slave) fs[i]++; else fm[i]++;
                if (ftrace && f >= ffrom && f <= fto) {
                    fprintf(stderr, "pcfetchtrace frame=%llu pc=%08x cpu=%u clock=%llu pr=%08x\n",
                            f, addr, s->runtime.state.in_slave ? 1u : 0u,
                            (unsigned long long)s->runtime.state.cycles, (unsigned)DP_SAT_CPU_CUR(&s->runtime).pr);
                }
            }
        }
    }
    if (!o && access == SATURN_FETCH) return;

    if (s->trace_after_cd && access == SATURN_WRITE && value == 0x70 && saturn_physical(addr) == 0x05890018u)
        atomic_store_explicit(&g_trace_armed, 1, memory_order_relaxed);
    if (s->trace_cd && access != SATURN_FETCH) {
        const uint32_t physical = saturn_physical(addr);
        if ((physical >> 16) == 0x0589)
            fprintf(stderr, "C %c %08x %02x pc=%08x\n",
                    access == SATURN_WRITE ? 'W' : 'R', physical, value, DP_SAT_CPU_CUR(&s->runtime).pc);
    }
    if (access == SATURN_READ) stream_note(s, addr);
    if (s->tvstat_armed && access == SATURN_READ && (saturn_physical(addr) & ~1u) == SATURN_VDP2_REGS + 4) s->tvstat_seen = 1;
    if (access == SATURN_WRITE) {
        const uint32_t vdp = saturn_physical(addr) - SATURN_VDP1;
        if (vdp < 0x80000) source_set(m, RAM_SIZE + vdp, 0);
        const int observed = o && o->on_write;
        const int64_t i = ram_index(m, addr);
        if (i >= 0) {
            const uint32_t origin = s->source[i];
            // The runtime reports writes before updating WRAM.
            if (origin && (!observed || (origin & ORIGINAL)) && s->runtime.state.wram[i] != value)
                source_set(m, (uint32_t)i, 0);
        }
        if (observed) o->on_write(s->user, addr, value);
    } else if (o && access == SATURN_READ && o->on_read) {
        o->on_read(s->user, addr, value);
    } else if (o && access == SATURN_FETCH) {
        if (!(addr & 1) && o->on_step) o->on_step(s->user, addr, value, 0);
        if (!(addr & 1) && s->code_rows) code_row(s, addr);
        const int64_t index = rom_index(m, addr);
        if (index >= 0 && o->on_rom)
            o->on_rom(s->user, (uint32_t)index, addr & 1 ? DP_ROM_FETCH : DP_ROM_OPCODE);
    }
}

static int framebuffer_address(uint32_t address)
{
    return saturn_physical(address) - SATURN_VDP1_FB < 0x80000u;
}

static void bus_copy(void *context, uint32_t src, uint32_t dst, unsigned width)
{
    DpSaturn *s = context;
    DpMachine *m = &s->machine;
    const DpObservers *o = s->observers;
    if (o && o->on_copy) {
        const unsigned dest = data_dest(m, dst);
        const unsigned channel = dest == DP_DEST_VRAM ? DP_COPY_GB_VRAM :
                                 dest == DP_DEST_CRAM ? DP_COPY_CRAM :
                                 dest == DP_DEST_SAMPLE ? DP_COPY_SAMPLE : DP_COPY_DMA;
        o->on_copy(s->user, src, width, channel);
    }
    stream_note(s, src);
    uint32_t source[4];
    for (unsigned i = 0; i < width; i++) {
        const int64_t index = ram_index(m, src + i);
        const int64_t disc = disc_rom_index(s, src + i);
        source[i] = disc >= 0 ? ORIGINAL | (uint32_t)(disc + 1) : index >= 0 ? source_get(m, (uint32_t)index) : 0;
    }
    for (unsigned i = 0; i < width; i++) {
        const int64_t index = device_index(m, dst + i);
        if (index >= RAM_SIZE) {
            source_set(m, (uint32_t)index, source[i]);
            continue;
        }
        if (index >= 0 && (disc_rom_index(s, src) >= 0 || fetch(m, src + i) != fetch(m, dst + i)))
            source_set(m, (uint32_t)index, source[i]);
        else if (index >= 0 && !(s->source[index] & ORIGINAL))
            source_set(m, (uint32_t)index, source[i]);
    }
}

// Keep master IDs unchanged. Each SH-2 owns a separate 32-bit pending mask.
#ifdef SATURN_HAS_SH2_CORES
enum { IRQ_SOURCES = 64 };
#else
enum { IRQ_SOURCES = 32 };
#endif

static uint64_t irq_ready(void *user, DpMachine *m)
{
    (void)user;
    Saturn *rt = &((DpSaturn *)m->impl)->runtime;
#ifdef SATURN_HAS_SH2_CORES
    const int master = rt->sh->irq_pipe ? saturn_irq_ready(rt) : -1;
    int slave = -1;
    if (rt->state.slave_on && !rt->state.slave_wait && rt->state.sh2[1].irq_pipe) {
        saturn_select(rt, 1);
        slave = saturn_irq_ready(rt);
        saturn_select(rt, 0);
    }
    const uint64_t high = slave < 0 ? 0 : UINT64_C(1) << (32 + slave);
#else
    const int master = rt->state.irq_pipe ? saturn_irq_ready(rt) : -1;
    const uint64_t high = 0;
#endif
    return high | (master < 0 ? 0 : UINT64_C(1) << master);
}

static int irq_alt(void *user, DpMachine *m, unsigned source, unsigned delay, uint8_t *snapshot)
{
    SaturnState *hw = &((DpSaturn *)m->impl)->runtime.state;
    if (source >= IRQ_SOURCES || !delay || delay > 3 ||
        !(irq_ready(user, m) & (UINT64_C(1) << source))) return 0;
#ifdef SATURN_HAS_SH2_CORES
    uint8_t *pipe = &hw->sh2[source / 32].irq_pipe, *hold = &hw->sh2[source / 32].irq_hold;
#else
    uint8_t *pipe = &hw->irq_pipe, *hold = &hw->irq_hold;
#endif
    // Emptying the pipeline already delays service by one instruction.
    const uint8_t previous = *pipe;
    *pipe = 0;
    *hold = delay - 1;
    save(m, snapshot);
    *pipe = previous;
    *hold = 0;
    return 1;
}

// Technique 2 (event-register probes): an instruction that reads VDP2 TVSTAT forks on the statuses the video
// timing can present (idle, VBlank, HBlank, both).  The machine's own cadence needs ~400k cycles to reach VBlank,
// far past a path's loop cap, so a wait-for-VBlank loop would never see it.
static int event_probe(void *user, DpMachine *m, uint32_t pc, const uint8_t *bytes, unsigned k, uint8_t *snapshot)
{
    (void)user; (void)pc; (void)bytes;
    static const uint8_t status[] = {0x00, 0x08, 0x04, 0x0c, 0x01, 0x02};   // + PAL and ODD-field flags
    DpSaturn *s = m->impl;
    if (k >= sizeof status) return 0;
    const int kept = dp_mach_keep(m, DP_KEEP_CURRENT) != NULL;
    uint8_t *pre = kept ? NULL : dp_mach_snapshot(m);
    if (!pre && !kept) return 0;
    const DpObservers *observers = s->observers;
    s->observers = NULL;
    s->tvstat_armed = 1; s->tvstat_seen = 0;
    run(m);
    s->tvstat_armed = 0;
    s->observers = observers;
    const int hit = s->tvstat_seen;
    if (hit && k == 0 && getenv("DP_SATURN_TRACE")) fprintf(stderr, "P tvstat read at %08x\n", pc);
    if (kept) m->rewind(m, DP_KEEP_CURRENT); else m->load(m, pre);
    if (hit) {
        // TVSTAT is read-only on the bus. Change only the fork's low nibble.
        m->save(m, snapshot);
        uint8_t *tvstat = snapshot + sizeof state_tag + offsetof(SaturnState, vdp2_regs) + 5;
        *tvstat = (*tvstat & 0xf0) | status[k];
    }
    free(pre);
    return hit;
}

const DpPlatformHooks *dp_saturn_hooks(void)
{
    static const DpPlatformHooks hooks = {
        .event_probe = event_probe,
        .irq_source_count = IRQ_SOURCES, .irq_source_ready = irq_ready,
        .irq_source_alt = irq_alt,
    };
    return &hooks;
}

static uint64_t frame(DpMachine *m)
{
    return ((DpSaturn *)m->impl)->runtime.state.frame;
}

// blocks the oracles (Yabause libretro, BizHawk Saturnus) also write: HWRAM, LWRAM, VDP2 VRAM and colour RAM.
#ifdef DP_HAS_SATURN_VULKAN
static int saturn_draw_vdp1(void *user, const uint8_t *vram, unsigned buffer)
{
    DpSaturn *s = user;
    if (!s->video) return 0;
    if (saturn_vulkan_draw_vdp1(s->video, vram, buffer, s->runtime.state.vdp1_regs[3] & 0x10,
                                s->runtime.state.framebuffer[buffer])) return 1;
    s->runtime.draw_vdp1 = NULL;
    fprintf(stderr, "Saturn VDP1: Vulkan draw failed, using software\n");
    return 0;
}
static void saturn_access_vdp1(void *user, unsigned buffer, SaturnVdp1Access access)
{
    DpSaturn *s = user;
    if (s->video && access == SATURN_VDP1_ERASE) {
        // The runtime is about to run the automatic erase on this buffer (the exchange path): replay the
        // same window on the GPU slot.  Same latched parameters, same EWDR fill word, same do-while row quirk.
        const unsigned rot8 = s->runtime.state.vdp1_erase_rot8;
        const unsigned ewlr = s->runtime.state.vdp1_erase_ewlr, ewrr = s->runtime.state.vdp1_erase_ewrr;
        const unsigned x_start = ((ewlr >> 9) & 0x3fu) << 3, x_bound = ((ewrr >> 9) & 0x7fu) << 3;
        saturn_vulkan_erase_vdp1(s->video, buffer, ewlr & 0x1ffu, ewrr & 0x1ffu,
                                 x_start, x_start >= x_bound ? x_start + 8 : x_bound, rot8,
                                 (unsigned)s->runtime.state.vdp1_regs[6] << 8 | s->runtime.state.vdp1_regs[7]);
    }
    if (s->video && !saturn_vulkan_access_vdp1(s->video, buffer,
                                               s->runtime.state.framebuffer[buffer], access))
        fprintf(stderr, "Saturn VDP1: Vulkan framebuffer readback failed\n");
}
#endif

int dp_saturn_window_start(DpMachine *m, const char *title)
{
#ifdef DP_HAS_GUI
    const char *driver = SDL_getenv("SDL_VIDEODRIVER");
    if ((!driver || !SDL_strcmp(driver, "wayland")) && SDL_getenv("WAYLAND_DISPLAY")) {
        // The GTK libdecor plugin can start Rust image-loader threads. On glibc,
        // their stack allocation must also fit the executable's static TLS.
        SDL_setenv("RUST_MIN_STACK", "4194304", 0);
    }
#endif
#ifdef DP_HAS_SATURN_VULKAN
    DpSaturn *s = m->impl;
    const char *backend = getenv("DEEPEEL_SATURN_VIDEO");
    s->video_selected = 1;
    if (backend && !strcmp(backend, "software")) return 0;
    // the window of every program (m0boy consoles/pc); the Vulkan composition draws into it
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO) && pc_frontend_window(&s->pc, title, 960, 720, SDL_WINDOW_VULKAN | SDL_WINDOW_ALLOW_HIGHDPI)) {
        s->video = saturn_vulkan_create_window(s->pc.window);
        if (!s->video) pc_frontend_drop_window(&s->pc);
    }
    if (!s->video) {
        fprintf(stderr, "Saturn video: Vulkan presentation unavailable, using software\n");
        return 0;
    }
    s->direct_window = 1;
    const char *vdp1_gpu = getenv("DEEPEEL_SATURN_VDP1_VULKAN");   // on by default; "0" falls back to the software rasterizer
    if (!vdp1_gpu || strcmp(vdp1_gpu, "0")) {
        s->runtime.draw_vdp1 = saturn_draw_vdp1;
        s->runtime.access_vdp1 = saturn_access_vdp1;
        fprintf(stderr, "Saturn VDP1: Vulkan rasterizer enabled\n");
    }
    fprintf(stderr, "Saturn video: Vulkan direct presentation\n");
    return 1;
#else
    (void)m; (void)title;
    return 0;
#endif
}

int dp_saturn_window_active(DpMachine *m)
{
#ifdef DP_HAS_SATURN_VULKAN
    {   // the software backend has no window: never close the replay over it
        DpSaturn *s = (DpSaturn *)m->impl;
        return s->direct_window || (s->video_selected && !s->video);
    }
#else
    (void)m;
    return 0;
#endif
}

void dp_saturn_window_title(DpMachine *m, const char *title)
{
#ifdef DP_HAS_SATURN_VULKAN
    DpSaturn *s = (DpSaturn *)m->impl;
    if (s->pc.window) SDL_SetWindowTitle(s->pc.window, title);
#else
    (void)m;
    (void)title;
#endif
}

int dp_saturn_window_closed(DpMachine *m)
{
#ifdef DP_HAS_SATURN_VULKAN
    DpSaturn *s = (DpSaturn *)m->impl;
    if (!s->video) return 0;
    pc_frontend_poll(&s->pc, 1);
    const unsigned events = pc_frontend_events(&s->pc);
    saturn_vulkan_window_state(s->video, s->pc.display, events & PC_WINDOW_RESIZED, events & PC_WINDOW_EXPOSED);
    return s->pc.quit;
#else
    (void)m;
    return 0;
#endif
}

#ifdef DP_HAS_SATURN_VULKAN
static void close_video_after_error(DpSaturn *s)
{
    fprintf(stderr, "Saturn video: Vulkan frame failed, using software\n");
    sync_vdp1(s);
    saturn_vulkan_close(s->video);
    s->video = NULL;
    pc_frontend_drop_window(&s->pc);
    s->runtime.draw_vdp1 = NULL;
    s->runtime.access_vdp1 = NULL;
    s->direct_window = 0;
}
#endif

int dp_saturn_window_present(DpMachine *m)
{
#ifdef DP_HAS_SATURN_VULKAN
    DpSaturn *s = m->impl;
    unsigned width, height;
    if (s->video && saturn_vulkan_render(s->video, &s->runtime, NULL, NULL, &width, &height)) return 1;
    if (s->video) close_video_after_error(s);
#else
    (void)m;
#endif
    return 0;
}

#ifdef DP_HAS_SATURN_VULKAN
static void select_video(DpSaturn *s)
{
    if (!s->video_selected) {
        const char *backend = getenv("DEEPEEL_SATURN_VIDEO");
        s->video_selected = 1;
        if (!backend || strcmp(backend, "software")) {
            s->video = saturn_vulkan_create();
            if (s->video) fprintf(stderr, "Saturn video: Vulkan\n");
            else fprintf(stderr, "Saturn video: Vulkan unavailable, using software\n");
        }
    }
}
#endif

static int render_frame(DpSaturn *s, uint32_t *argb, unsigned *width, unsigned *height)
{
    const int timed = frame_debug();
    const uint64_t start = timed ? host_mono_ns() : 0;
    int ok;
#ifdef DP_HAS_SATURN_VULKAN
    select_video(s);
    if (s->video && (s->runtime.state.vdp1_regs[1] & 3u) != 1u) {   // the shader reads 16-bit sprite buffers only
        if (saturn_vulkan_render(s->video, &s->runtime, NULL, argb, width, height)) {
            ok = 0;
            goto out;
        }
        close_video_after_error(s);
    }
#endif
    ok = saturn_render(&s->runtime, argb, width, height);
#ifdef DP_HAS_SATURN_VULKAN
out:
#endif
    if (timed)
        fprintf(stderr, "frametime f=%llu phase=render us=%.1f\n",
                (unsigned long long)s->runtime.state.frame,
                (double)(host_mono_ns() - start) / 1000.0);
    return ok;
}

// Capture declaration.  The logs and the picture are views over buffers the machine refreshes when (and only when) the domain is wanted;
// the registers, memories and the handoff extras are declared in place.  Order is the historical capture order.
typedef struct SatDm {
    DpMachine *m;
    uint8_t cdlog[4112], irqlog[4112], irqlog68[4112], dmalog[4112];
    uint8_t image[320 * 224 * 3];   // the renderer's output cropped to 320x224, RGB888, as the oracle's "image"
    int vdp1_fb, handoff;           // DEEPEEL_SAT_DSY_VDP1_FB / the IP-entry handoff capture
} SatDm;
static const void *sat_cdlog(void *c, size_t *len) { SatDm *d = c; saturn_cd_export_log(&((DpSaturn *)d->m->impl)->runtime, d->cdlog); *len = sizeof d->cdlog; return d->cdlog; }
static const void *sat_irqlog(void *c, size_t *len) { SatDm *d = c; saturn_irqlog_export(&((DpSaturn *)d->m->impl)->runtime, 0, d->irqlog); *len = sizeof d->irqlog; return d->irqlog; }
static const void *sat_irqlog68(void *c, size_t *len) { SatDm *d = c; saturn_irqlog_export(&((DpSaturn *)d->m->impl)->runtime, 1, d->irqlog68); *len = sizeof d->irqlog68; return d->irqlog68; }   // every CPU: clock, pc, vector, source, cpu, level
static const void *sat_dmalog(void *c, size_t *len) { SatDm *d = c; saturn_dmalog_export(&((DpSaturn *)d->m->impl)->runtime, d->dmalog); *len = sizeof d->dmalog; return d->dmalog; }   // SCU DMA bursts: desync sees every texture/FMV upload
static const void *sat_image(void *c, size_t *len)
{
    SatDm *d = c; DpSaturn *s = d->m->impl; uint8_t *image = d->image;
    *len = sizeof d->image;
    int image_captured = 0;
#ifdef DP_HAS_SATURN_VULKAN
    select_video(s);
    if (s->video) {
        image_captured = saturn_vulkan_capture(s->video, &s->runtime, image);
        if (!image_captured) close_video_after_error(s);
    }
#endif
    if (!image_captured) {
        static uint32_t scratch[SATURN_VDP_MAX_W * SATURN_VDP_MAX_H];
        SaturnCapturePicture *picture = s->capture_picture;
        uint32_t *argb = picture ? picture->pixels : scratch;
        unsigned w = 0, h = 0;
        memset(image, 0, sizeof d->image);
        if (render_frame(s, argb, &w, &h) == 0)   // 0 = drawn, -1 = display off (black)
            for (unsigned y = 0; y < 224 && y < h; y++) for (unsigned x = 0; x < 320 && x < w; x++) {
                const uint32_t p = argb[y * w + x]; uint8_t *o = image + (y * 320 + x) * 3;
                o[0] = (uint8_t)(p >> 16); o[1] = (uint8_t)(p >> 8); o[2] = (uint8_t)p;
            }
        if (picture) { picture->width = w; picture->height = h; }
    }
    return image;
}
static int sat_vdp1_pre(void *c) { SatDm *d = c; sync_vdp1(d->m->impl); return 1; }
static const void *sat_fb_display(void *c, size_t *len) { SatDm *d = c; const SaturnState *hw = &((DpSaturn *)d->m->impl)->runtime.state; *len = sizeof hw->framebuffer[0]; return hw->framebuffer[hw->vdp1_draw_fb ^ 1]; }
static const void *sat_fb_draw(void *c, size_t *len) { SatDm *d = c; const SaturnState *hw = &((DpSaturn *)d->m->impl)->runtime.state; *len = sizeof hw->framebuffer[0]; return hw->framebuffer[hw->vdp1_draw_fb]; }
static int sat_handoff_pre(void *c) { SatDm *d = c; saturn_flush(&((DpSaturn *)d->m->impl)->runtime); sync_vdp1(d->m->impl); return 1; }
// The raw state of the handoff capture is written in the exchange layout: a DSY reader of the domain "satstate" finds
// the same bytes whoever arranges the live state.  Static: only a handoff fills it.
static DpSatStateDump handoff_state;
static int sat_handoff_state_pre(void *c) { SatDm *d = c; DP_SAT_STATE_DUMP(&((DpSaturn *)d->m->impl)->runtime, &handoff_state); return 1; }

static void sat_sh2(DpDomainMap *map, const char *name, const SaturnCpu *c)
{
    DpDm *z = dp_dm_domain(map, name);   // bus order: r0-r15 pc pr sr gbr vbr mach macl, big-endian words
    dp_dm_order(z, 1);
    dp_dm_strided(z, "r", c->r, sizeof c->r[0], 4, 16, sizeof c->r[0]);
    dp_dm_field(z, "pc", &c->pc, sizeof c->pc, 4); dp_dm_field(z, "pr", &c->pr, sizeof c->pr, 4); dp_dm_field(z, "sr", &c->sr, sizeof c->sr, 4);
    dp_dm_field(z, "gbr", &c->gbr, sizeof c->gbr, 4); dp_dm_field(z, "vbr", &c->vbr, sizeof c->vbr, 4);
    dp_dm_field(z, "mach", &c->mach, sizeof c->mach, 4); dp_dm_field(z, "macl", &c->macl, sizeof c->macl, 4);
    dp_dm_pad(z, 4);
}

// Selector tags of the Saturn domains (select.h): `--capture .video`, `#notice`, `-.sound` ...  Level = how much a difference there tells.
static const DpDmTag g_sat_tags[] = {
    { "wram", "mem,cpu", DP_LV_WARN },     { "lram", "mem,cpu", DP_LV_WARN },
    { "vram", "video,mem", DP_LV_NOTICE }, { "cram", "video", DP_LV_NOTICE },   { "vdp1", "video,mem", DP_LV_NOTICE },
    { "vdp2reg", "video,reg", DP_LV_DEBUG }, { "vdp1reg", "video,reg", DP_LV_DEBUG },
    { "scu", "irq,dma,reg", DP_LV_DEBUG }, { "cdreg", "cd,reg", DP_LV_DEBUG }, { "cdlog", "cd,log", DP_LV_NOTICE },
    { "irqlog", "irq,log", DP_LV_NOTICE }, { "dmalog", "dma,log", DP_LV_NOTICE },
    { "sh2", "cpu", DP_LV_DEBUG }, { "sh2s", "cpu", DP_LV_DEBUG },
    { "sound", "sound,mem", DP_LV_INFO }, { "scsp", "sound,reg", DP_LV_INFO }, { "irqlog68", "sound,irq,log", DP_LV_INFO },
    { "smpc", "io,reg", DP_LV_INFO }, { "onchip", "cpu,reg", DP_LV_INFO }, { "onchips", "cpu,reg", DP_LV_INFO },
    { "smpcrtc", "io,time", DP_LV_DEBUG }, { "smpcmem", "io", DP_LV_DEBUG }, { "backup", "io,mem", DP_LV_DEBUG }, { "satclock", "time,cpu", DP_LV_DEBUG },
    { "framebuf", "video", DP_LV_DEBUG }, { "vdp1display", "video", DP_LV_DEBUG }, { "vdp1draw", "video", DP_LV_DEBUG },
    { "image", "cd,mem", DP_LV_TRACE }, { "satstate", "cpu,mem", DP_LV_TRACE },
};

static void saturn_declare(DpMachine *m)
{
    DpSaturn *s = m->impl; SaturnState *hw = &s->runtime.state;
    DpDomainMap *map = dp_dm_new();
    SatDm *d = calloc(1, sizeof *d);
    if (!map || !d) { free(d); dp_dm_free(map); return; }
    d->m = m;
    d->vdp1_fb = getenv("DEEPEEL_SAT_DSY_VDP1_FB") != NULL;
    DpDm *z;
    dp_dsy_decoders_builtin();
    dp_dm_types(map, dp_platform_types("saturn"));   // registers with their named bits
    dp_dm_bytes(dp_dm_domain(map, "wram"), "wram", hw->wram + SATURN_WRAM_SIZE, SATURN_WRAM_SIZE);
    dp_dm_bytes(dp_dm_domain(map, "lram"), "lram", hw->wram, SATURN_WRAM_SIZE);
    dp_dm_bytes(dp_dm_domain(map, "vram"), "vram", hw->vdp2, sizeof hw->vdp2);
    dp_dm_bytes(dp_dm_domain(map, "cram"), "cram", hw->cram, sizeof hw->cram);
    dp_dm_view(dp_dm_domain(map, "cdlog"), "log", sat_cdlog, d);
    dp_dm_bytes(dp_dm_domain(map, "sound"), "sound", hw->sound, sizeof hw->sound);
    dp_dm_bytes(dp_dm_domain(map, "vdp2reg"), "regs", hw->vdp2_regs, sizeof hw->vdp2_regs);
    dp_dm_bytes(dp_dm_domain(map, "vdp1"), "vdp1", hw->vdp1, sizeof hw->vdp1);
    dp_dm_bytes(dp_dm_domain(map, "vdp1reg"), "regs", hw->vdp1_regs, sizeof hw->vdp1_regs);
    sat_sh2(map, "sh2", &DP_SAT_CPU_M(hw));
    sat_sh2(map, "sh2s", &DP_SAT_CPU_S(hw));
    dp_dm_bytes(dp_dm_domain(map, "scu"), "scu", hw->scu, sizeof hw->scu);
    dp_dm_bytes(dp_dm_domain(map, "smpc"), "smpc", hw->smpc, sizeof hw->smpc);
    dp_dm_bytes(dp_dm_domain(map, "scsp"), "scsp", hw->scsp, sizeof hw->scsp);
    z = dp_dm_domain(map, "image"); dp_dm_unless(z, &s->omit_capture_image); dp_dm_view(z, "image", sat_image, d);
    dp_dm_view(dp_dm_domain(map, "irqlog"), "log", sat_irqlog, d);
    dp_dm_view(dp_dm_domain(map, "irqlog68"), "log", sat_irqlog68, d);
    dp_dm_view(dp_dm_domain(map, "dmalog"), "log", sat_dmalog, d);
    z = dp_dm_machine_events(map, m); if (z) dp_dm_unless(z, &d->handoff);
    z = dp_dm_domain(map, "vdp1display"); dp_dm_when(z, &d->vdp1_fb); dp_dm_pre(z, sat_vdp1_pre, d); dp_dm_view(z, "fb", sat_fb_display, d);
    z = dp_dm_domain(map, "vdp1draw"); dp_dm_when(z, &d->vdp1_fb); dp_dm_pre(z, sat_vdp1_pre, d); dp_dm_view(z, "fb", sat_fb_draw, d);
    // the full state at the IP entry (the handoff capture): present only then
    z = dp_dm_domain(map, "framebuf"); dp_dm_when(z, &d->handoff); dp_dm_pre(z, sat_handoff_pre, d); dp_dm_bytes(z, "fb", &hw->framebuffer[0][0], sizeof hw->framebuffer);
    z = dp_dm_domain(map, "backup"); dp_dm_when(z, &d->handoff); dp_dm_bytes(z, "backup", hw->backup, sizeof hw->backup);
    z = dp_dm_domain(map, "onchip"); dp_dm_when(z, &d->handoff); dp_dm_bytes(z, "onchip", DP_SAT_ONCHIP_M(hw), sizeof DP_SAT_ONCHIP_M(hw));
    z = dp_dm_domain(map, "onchips"); dp_dm_when(z, &d->handoff); dp_dm_bytes(z, "onchip", DP_SAT_ONCHIP_S(hw), sizeof DP_SAT_ONCHIP_S(hw));
    z = dp_dm_domain(map, "cdreg"); dp_dm_when(z, &d->handoff); dp_dm_bytes(z, "cd", hw->cd, sizeof hw->cd);
    z = dp_dm_domain(map, "smpcrtc"); dp_dm_when(z, &d->handoff); dp_dm_bytes(z, "rtc", hw->smpc_rtc, sizeof hw->smpc_rtc);
    z = dp_dm_domain(map, "smpcmem"); dp_dm_when(z, &d->handoff); dp_dm_bytes(z, "smem", hw->smem, sizeof hw->smem);
    z = dp_dm_domain(map, "satclock"); dp_dm_when(z, &d->handoff);
    dp_dm_field(z, "cycles", &hw->cycles, sizeof hw->cycles, 8); dp_dm_field(z, "frame", &hw->frame, sizeof hw->frame, 8);
    dp_dm_field(z, "slave_cycles", &hw->slave_cycles, sizeof hw->slave_cycles, 8); dp_dm_field(z, "video_phase", &hw->video_phase, sizeof hw->video_phase, 8);
    dp_dm_field(z, "irq_pending", &DP_SAT_IRQ_PENDING_M(hw), sizeof DP_SAT_IRQ_PENDING_M(hw), 8); dp_dm_field(z, "smpc_done", &hw->smpc_done, sizeof hw->smpc_done, 8);
    dp_dm_field(z, "smpc_rtc_next", &hw->smpc_rtc_next, sizeof hw->smpc_rtc_next, 8);
    dp_dm_field(z, "vdp1_drawing", &hw->vdp1_drawing, sizeof hw->vdp1_drawing, 8); dp_dm_field(z, "vdp1_gpu", &hw->vdp1_gpu, sizeof hw->vdp1_gpu, 8);
    dp_dm_field(z, "vdp1_credit", &hw->vdp1_credit, sizeof hw->vdp1_credit, 8); dp_dm_field(z, "vdp1_cur", &hw->vdp1_cur, sizeof hw->vdp1_cur, 8);
    dp_dm_field(z, "vdp1_ret", &hw->vdp1_ret, sizeof hw->vdp1_ret, 8);
    dp_dm_field(z, "ev_n", &hw->ev_n, sizeof hw->ev_n, 8); dp_dm_field(z, "ev_lost", &hw->ev_lost, sizeof hw->ev_lost, 8);
    z = dp_dm_domain(map, "satstate"); dp_dm_when(z, &d->handoff); dp_dm_pre(z, sat_handoff_state_pre, d);
    dp_dm_bytes(z, "state", &handoff_state, s->runtime.cart_ram_enabled ? sizeof handoff_state : offsetof(DpSatStateDump, cart_ram));
    dp_dm_tags(map, g_sat_tags, (unsigned)(sizeof g_sat_tags / sizeof *g_sat_tags));
    m->dmap = map;
    s->dm = d;
}

void dp_saturn_omit_capture_image(DpMachine *m)
{
    ((DpSaturn *)m->impl)->omit_capture_image = 1;
}

int dp_saturn_snapshot(DpMachine *m, unsigned *width, unsigned *height, uint32_t *argb)
{
    return render_frame((DpSaturn *)m->impl, argb, width, height);
}

int dp_saturn_capture_picture(DpMachine *m, DpDsyWriter *writer, uint32_t frame,
                              uint32_t argb[DP_PICTURE_MAX], int *width, int *height)
{
    DpSaturn *s = m->impl;
    SaturnCapturePicture picture = { .pixels = argb };
    s->capture_picture = &picture;
    const int ok = dp_dsy_capture(writer, m, frame);
    s->capture_picture = NULL;
    *width = (int)picture.width;
    *height = (int)picture.height;
    return ok;
}

// Save the normal comparison domains and the full runtime state at the IP entry.
static int capture_handoff(DpSaturn *s)
{
    DpMachine *m = &s->machine;
    SatDm *d = s->dm;
    const int omit_image = s->omit_capture_image;
    s->omit_capture_image = 1;   // the picture is not part of the handoff
    d->handoff = 1;
    DpDomain blocks[40];
    const unsigned n = dp_dm_domains(m->dmap, blocks, 40, NULL);
    d->handoff = 0;
    s->omit_capture_image = omit_image;
    const char *names[40];
    const uint8_t *data[40];
    uint32_t lengths[40];
    for (unsigned i = 0; i < n; ++i) {
        names[i] = blocks[i].name;
        data[i] = blocks[i].data;
        lengths[i] = blocks[i].len;
    }
    DpDsyWriter writer = {0};
    const char *path = s->handoff_capture;
    s->handoff_capture = NULL;
    if (!dp_dsy_open_ex(&writer, path, 1, 30)) {
        perror(path);
        return 0;
    }
    const int ok = dp_dsy_frame(&writer, 1, n, names, data, lengths);
    dp_dm_done(m->dmap);
    dp_dsy_close(&writer);
    if (ok)
        fprintf(stderr, "deepeel saturn: handoff PC=%08x frame=%llu clock=%llu saved to %s\n",
                DP_SAT_CPU_M(&s->runtime.state).pc, (unsigned long long)s->runtime.state.frame,
                (unsigned long long)s->runtime.state.cycles, path);
    else
        fprintf(stderr, "deepeel saturn: could not write handoff to %s\n", path);
    return ok;
}

void dp_saturn_format_backup(DpMachine *m)
{
    DpSaturn *s = m->impl;
    saturn_format_backup(&s->runtime);
}

void dp_saturn_prepare_playback(DpMachine *m)
{
    DpSaturn *s = m->impl;
    // This machine is consumed by playback, where no exploration provenance is exported.
    if (!s->trace_cd && !s->trace_after_cd && !getenv("DEEPEEL_SAT_PCHIT_FETCH")) s->runtime.observe = NULL;
    s->runtime.copy = NULL;
    s->handoff_capture = getenv("DEEPEEL_SAT_HANDOFF");
    s->fast_playback = !getenv("DP_SATURN_TRACE") && !getenv("DEEPEEL_SAT_WATCHPC") &&
                       !getenv("DEEPEEL_SAT_HIST") && !getenv("DEEPEEL_SAT_PCHIT");
}

int dp_saturn_handoff_pending(DpMachine *m)
{
    const DpSaturn *s = m->impl;
    return s->handoff_capture != NULL;
}

unsigned long long dp_saturn_game_entry_frame(DpMachine *m)
{
    const DpSaturn *s = m->impl;
    return (unsigned long long)s->game_entry_frame;
}

int dp_saturn_boot_to_ip(DpMachine *m, int (*interrupted)(void))
{
    DpSaturn *s = m->impl;
    Saturn *runtime = &s->runtime;
    if (!runtime->bios || !s->image->sector_size) return 0;
    // A cold runtime already has the SMPC's default date. A configured
    // clock lets the BIOS proceed without a language or clock dialog.
    runtime->state.smpc_time_set = 1;
    // Keep absolute time and all pending events. The first IP instruction belongs
    // to the caller, including when a capture was requested at that boundary.
    for (uint64_t steps = 0; steps < UINT64_C(1800000000) && runtime->state.frame < 1800; ++steps) {
        if (interrupted && interrupted()) return 0;
        if (saturn_physical(DP_SAT_CPU_M(&runtime->state).pc) == s->image->entry) {
            saturn_flush(runtime);
            return 1;
        }
        if (!saturn_step(runtime)) return 0;
    }
    return 0;
}

int dp_saturn_nvram_load(DpMachine *m, const char *path)
{
    DpSaturn *s = m->impl;
    return saturn_nvram_load(&s->runtime, path, !s->runtime.bios && !s->bios_profile);
}

int dp_saturn_nvram_save(DpMachine *m, const char *path)
{
    return saturn_nvram_save(&((DpSaturn *)m->impl)->runtime, path);
}

typedef struct {
    char key[65];
    char checksum[65];
    struct {
        SaturnState state;
        uint64_t source_hash;
        uint32_t source[RAM_SIZE + 0x80000];   // WRAM and VDP1 command/texture RAM
    } payload;
} SaturnBootCache;

static const uint8_t boot_cache_magic[] = { 'D', 'P', 'S', 'A', 'T', 'B', 'C', DP_SAT_BOOT_CACHE_VERSION };

static int write_boot_cache(FILE *f, const void *data)
{
    return fwrite(boot_cache_magic, sizeof boot_cache_magic, 1, f) == 1 &&
           fwrite(data, sizeof(SaturnBootCache), 1, f) == 1;
}

// A cache entry describes a specific cold start, including the battery-backed
// bytes. Retaining the mapped BIOS also keeps its revision-specific services.
int dp_saturn_boot_cached(DpMachine *m, const char *directory, const char *build_id,
                          int (*interrupted)(void), int *hit)
{
    DpSaturn *s = m->impl;
    Saturn *r = &s->runtime;
    *hit = 0;
    if (!r->bios || !s->image->sector_size) return 0;
    if (!build_id) return dp_saturn_boot_to_ip(m, interrupted);
    if (interrupted && interrupted()) return 0;

    SaturnBootCache *cache = calloc(1, sizeof *cache);
    if (!cache) return 0;
    struct {
        unsigned entry, sector, header;
        int interp_only;
        char bios[65], disc[65], mode2[65], toc[65], initial[65], build[65];
    } identity;
    memset(&identity, 0, sizeof identity);
    identity.entry = s->image->entry;
    identity.sector = r->disc_sector;
    identity.header = r->disc_header;
    identity.interp_only = r->interp_only | ((r->observe != NULL) << 1);
    dp_sha256_hex(r->bios, r->bios_size, identity.bios);
    dp_sha256_hex(r->disc, r->disc_size, identity.disc);
    if (interrupted && interrupted()) { free(cache); return 0; }
    const SaturnToc *toc = &s->image->toc;
    if (toc->mode2_bin) dp_sha256_hex(toc->mode2_bin, toc->mode2_size, identity.mode2);
    // Field by field: the structure also holds pointers, which change from one run to the next.
    struct { SaturnToc toc; uint64_t mode2_size; } table;
    memset(&table, 0, sizeof table);
    memcpy(table.toc.track, toc->track, sizeof table.toc.track);
    table.toc.count = toc->count;
    table.toc.lead_out = toc->lead_out;
    table.toc.mode2_index = toc->mode2_index;
    table.mode2_size = toc->mode2_size;
    dp_sha256_hex((const uint8_t *)&table, sizeof table, identity.toc);
    dp_sha256_hex((const uint8_t *)&r->state, hardware_bytes(s), identity.initial);
    dp_sha256_hex((const uint8_t *)build_id, strlen(build_id), identity.build);
    char key[65];
    dp_sha256_hex((const uint8_t *)&identity, sizeof identity, key);

    char *path = malloc(strlen(directory) + sizeof key + sizeof "/.boot");
    if (!path) { free(cache); return 0; }
    sprintf(path, "%s/%s.boot", directory, key);
    FILE *f = fopen(path, "rb");
    if (f) {
        uint8_t magic[sizeof boot_cache_magic];
        int valid = fread(magic, sizeof magic, 1, f) == 1 &&
                    !memcmp(magic, boot_cache_magic, sizeof magic) &&
                    fread(cache, sizeof *cache, 1, f) == 1 &&
                    fgetc(f) == EOF && !ferror(f);
        fclose(f);
        if (valid && !memcmp(cache->key, key, sizeof key)) {
            char checksum[65];
            dp_sha256_hex((const uint8_t *)&cache->payload, sizeof cache->payload, checksum);
            if (!memcmp(cache->checksum, checksum, sizeof checksum) &&
                !cache->payload.state.in_slave &&
                saturn_physical(DP_SAT_CPU_M(&cache->payload.state).pc) == s->image->entry) {
                memcpy(&r->state, &cache->payload.state, sizeof r->state);
                DP_SAT_RESYNC(r);   // the pointer to the executing SH-2 is not part of the state
                s->source_hash = cache->payload.source_hash;
                memcpy(s->source, cache->payload.source, sizeof s->source);
                r->owed = 0;
                saturn_flush(r);
                *hit = 1;
                free(path);
                free(cache);
                return 1;
            }
        }
    }

    int ok = dp_saturn_boot_to_ip(m, interrupted);
    if (ok) {
        memcpy(cache->key, key, sizeof key);
        cache->payload.source_hash = s->source_hash;
        memcpy(cache->payload.source, s->source, sizeof s->source);
        memcpy(&cache->payload.state, &r->state, sizeof r->state);
        dp_sha256_hex((const uint8_t *)&cache->payload, sizeof cache->payload, cache->checksum);
        if (!saturn_save_file(path, write_boot_cache, cache)) perror(path);
    }
    free(path);
    free(cache);
    return ok;
}

// DEEPEEL_SAT_CAPTURE_LINE=N: stop each playback frame at video line N (of 263) instead of the physical end of
// frame.  BizHawk/mednafen ends its frame when VCounter reaches top blanking - 1 (line 254 in NTSC, vdp2.cpp
// VTimings), so the work the game does in lines 254..263 lands on the NEXT snapshot there: the DSY comparison saw
// a phantom one-frame lead of the native runtime's VBlank work.  Capturing at the same line compares the same
// execution point on both sides.
static unsigned capture_line(void)
{
    static int line = -1;
    if (line < 0) {
        const char *value = getenv("DEEPEEL_SAT_CAPTURE_LINE");
        char *end;
        const long parsed = value ? strtol(value, &end, 10) : 0;
        line = 0;
        if (value && (*end || end == value || parsed < 0 || parsed >= 263))
            fprintf(stderr, "DEEPEEL_SAT_CAPTURE_LINE requires a line from 0 to 262\n");
        else
            line = (int)parsed;
    }
    return (unsigned)line;
}

// First visit per playback frame, before execution. Limit reads to high work RAM.
static void trace_checkpoint(DpSaturn *s, unsigned *pending)
{
    const SaturnCpu *c = &DP_SAT_CPU_M(&s->runtime.state);
    for (unsigned i = 0; i < s->trace_count; ++i) {
        if (!(*pending & (1u << i)) || c->pc != s->trace_pc[i]) continue;
        *pending &= ~(1u << i);
        fprintf(stderr, "checkpoint frame=%" PRIu64 " pc=%08x pr=%08x r0=%08x sp=%08x stack",
                s->runtime.state.frame + 1, c->pc, c->pr, c->r[0], c->r[15]);
        uint32_t off = saturn_physical(c->r[15]) - SATURN_WRAM_H;
        const uint8_t *ram = s->runtime.state.wram + SATURN_WRAM_SIZE;
        for (unsigned n = 0; n < 32 && off <= SATURN_WRAM_SIZE - 4; ++n, off += 4)
            fprintf(stderr, " %02x%02x%02x%02x", ram[off], ram[off + 1], ram[off + 2], ram[off + 3]);
        fputc('\n', stderr);
    }
}

static int step_playback_frame(DpSaturn *s)
{
    Saturn *runtime = &s->runtime;
    const int fast = s->fast_playback && !s->handoff_capture;
    uint64_t last_frame = runtime->state.frame;
    const uint32_t previous = runtime->state.dma_unsupported;
    const uint32_t capture_phase = capture_line() * saturn_line_cycles(runtime);
    uint32_t phase = runtime->state.video_phase;
    int crossed = 0;
    unsigned pending = (1u << s->trace_count) - 1;
    do {
        if (pending) trace_checkpoint(s, &pending);
        const uint32_t pc = DP_SAT_CPU_M(&runtime->state).pc;
        if (!s->game_entry_frame && saturn_physical(pc) == s->image->entry) s->game_entry_frame = runtime->state.frame + 1;
        if (!fast) {
            if (s->handoff_capture && saturn_physical(pc) == s->image->entry &&
                !capture_handoff(s)) return 0;
            if (!run(&s->machine)) return 0;
        } else {
            // Keep precise stepping through the IP handoff and for line and PC probes.
#ifdef SATURN_HAS_REPLAY_BATCH
            const int batch = s->game_entry_frame && !capture_phase && !s->trace_count;
            const int ok = batch ? saturn_replay_batch(runtime) : saturn_step(runtime);
#else
            const int ok = saturn_step(runtime);
#endif
            if (!ok) {
                record_progress(s, previous);
                record_stop(s, pc);
                return 0;
            }
        }
        const uint64_t elapsed = runtime->state.frame - last_frame;
        if (capture_phase) {
            const uint32_t now = runtime->state.video_phase;
            // A step can span frame wrap (or more than one frame in SLEEP).
            crossed = elapsed ? phase < capture_phase || now >= capture_phase || elapsed > 1
                              : phase < capture_phase && now >= capture_phase;
            phase = now;
        } else {
            crossed = elapsed != 0;
        }
        last_frame = runtime->state.frame;
    } while (!crossed);
    if (fast) record_progress(s, previous);
    return 1;
}

static int advance_frame(DpMachine *m, int draw)
{
    (void)draw;
    DpSaturn *s = m->impl;
    const int timed = frame_debug();
    const uint64_t start = timed ? host_mono_ns() : 0;
    if (!step_playback_frame(s)) {
        const SaturnCpu *cpu = &DP_SAT_CPU_M(&s->runtime.state);
        if (!s->runtime.bios && !s->bios_profile)
            dp_dsy_sh2_stop(stderr, cpu->pc, cpu->pr, cpu->r[4]);
        return 0;
    }
    if (timed)
        fprintf(stderr, "frametime f=%llu phase=advance us=%.1f\n",
                (unsigned long long)frame(m), (double)(host_mono_ns() - start) / 1000.0);
    {   // DEEPEEL_SAT_WRAMDUMP=FILE with DEEPEEL_SAT_WRAMDUMP_FRAME=N: raw work RAM (LWRAM then HWRAM) and slave pc at frame N (diagnostic)
        const char *wf = getenv("DEEPEEL_SAT_WRAMDUMP");
        if (wf && getenv("DEEPEEL_SAT_WRAMDUMP_FRAME") && frame(m) == (uint64_t)atol(getenv("DEEPEEL_SAT_WRAMDUMP_FRAME"))) {
            const SaturnState *hw = &((DpSaturn *)m->impl)->runtime.state;
            FILE *o = fopen(wf, "wb"); if (o) { fwrite(hw->wram, 1, sizeof hw->wram, o); fclose(o); }
            fprintf(stderr, "dump f%llu master pc=%08x pr=%08x slave pc=%08x pr=%08x stop=%d/%d\n", (unsigned long long)frame(m), (unsigned)DP_SAT_CPU_M(hw).pc, (unsigned)DP_SAT_CPU_M(hw).pr, (unsigned)DP_SAT_CPU_S(hw).pc, (unsigned)DP_SAT_CPU_S(hw).pr, (int)DP_SAT_CPU_M(hw).stop, (int)DP_SAT_CPU_S(hw).stop);
            if (getenv("DEEPEEL_SAT_CACHEDUMP")) {
                FILE *cf = fopen(getenv("DEEPEEL_SAT_CACHEDUMP"), "wb");
                if (cf) {
                    fwrite(&DP_SAT_CACHE_M(hw), 1, sizeof DP_SAT_CACHE_M(hw), cf);
                    fwrite(&DP_SAT_CACHE_S(hw), 1, sizeof DP_SAT_CACHE_S(hw), cf);
                    fwrite(DP_SAT_ONCHIP_M(hw) + 0x92, 1, 1, cf); fwrite(DP_SAT_ONCHIP_S(hw) + 0x92, 1, 1, cf);
                    fclose(cf);
                }
            }
        }
    }
    static int pc_trace = -1;   // DEEPEEL_SAT_PC=N: the master SH-2 PC at the end of every N-th frame (diagnostic)
    if (pc_trace < 0) pc_trace = getenv("DEEPEEL_SAT_PC") ? atoi(getenv("DEEPEEL_SAT_PC")) : 0;
    if (pc_trace > 0 && frame(m) % (unsigned)pc_trace == 0)
        { const SaturnCpu *c = &DP_SAT_CPU_M(&((DpSaturn *)m->impl)->runtime.state); { const SaturnCd *cb = &((DpSaturn *)m->impl)->runtime.state.cdb; fprintf(stderr, "cd hirq=%04x st=%02x buf=%u pend=%u pendfad=%x fad=%x ", cb->hirq, cb->status, (unsigned)cb->buf_count, (unsigned)cb->pend_count, (unsigned)cb->pend_fad, (unsigned)cb->fad); } fprintf(stderr, "frame %llu pc=%08x r4=%08x r5=%08x r14=%08x sp=%08x\n", (unsigned long long)frame(m), (unsigned)c->pc, (unsigned)c->r[4], (unsigned)c->r[5], (unsigned)c->r[14], (unsigned)c->r[15]); }
    return 1;
}

static unsigned events(DpMachine *m, DpEvent *out, unsigned max)
{
    SaturnState *hw = &((DpSaturn *)m->impl)->runtime.state;
    unsigned n = hw->ev_n < max ? hw->ev_n : max;
    for (unsigned i = 0; i < n; i++)
        out[i] = (DpEvent){ hw->ev[i][0], DP_EV_IRQ, (uint16_t)hw->ev[i][1], hw->ev[i][3], hw->ev[i][2] };
    hw->ev_n = 0;
    return n;
}

void dp_saturn_bind_pads(DpMachine *m, const DpSaturnPad *pads, unsigned count)
{
    DpSaturn *s = m->impl;
    s->pads = pads;
    s->pad_count = count;
}

/* What the play and random sessions press: the pad's own bits, idle first. */
static const uint32_t saturn_pads[] = { 0, 1u << 4, 1u << 7, 1u << 5, 1u << 0, 1u << 1, 1u << 2, 1u << 3,
                                        1u << 6, 1u << 8, 1u << 9, 1u << 10, 1u << 11, 1u << 12 };

// The button bits a set_input mask stands for: a film's 0x40000000+N is an index into the recorded pad table.
uint32_t dp_saturn_input_buttons(DpMachine *m, uint32_t mask)
{
    const DpSaturn *s = m->impl;
    if (!s->pads) return mask;
    const unsigned index = mask - 0x40000000u;
    return index < s->pad_count ? s->pads[index].buttons : 0;
}

// The player window speaks up, down, left, right, b1, b2, start, select, c, a, s, d, v (bits 0-12); the Saturn pad is
// Up Down Left Right A B C Start X Y Z L R: Start, above all, is not the same bit.
static uint32_t human_pad(uint32_t g)
{
    uint32_t p = g & 0x3fu;
    static const uint16_t to[7] = { 1u << 7, 1u << 12, 1u << 6, 1u << 8, 1u << 9, 1u << 11, 1u << 10 };   // start select c a s d v
    for (unsigned i = 0; i < 7; i++) if (g & (64u << i)) p |= to[i];
    return p;
}

static void set_input(DpMachine *m, uint32_t mask)
{
    DpSaturn *s = m->impl;
    if (s->pads) {
        const unsigned index = mask - 0x40000000u;
        s->runtime.state.pad3d_enabled = 1;
        const uint8_t neutral[] = {128, 128, 0, 0};
        memcpy(s->runtime.state.pad3d_axes, index < s->pad_count ? s->pads[index].axes : neutral, 4);
        if (index < s->pad_count) mask = s->pads[index].buttons;
    }
    s->runtime.state.pad[0] = (uint16_t)mask;
    s->runtime.state.pad[1] = (uint16_t)(mask >> 16);
    { static int d = -1; if (d < 0) d = getenv("DEEPEEL_SAT_SMPCDBG") != NULL;
      if (d) fprintf(stderr, "input frame=%llu pad=%04x\n", (unsigned long long)s->runtime.state.frame, (unsigned)mask); }
}

static void saturn_audio_sample(void *user, int16_t left, int16_t right)
{
    DpSaturn *s = user;
    if (s->audio_count + 2 > sizeof s->audio_pcm / sizeof *s->audio_pcm) return;
    s->audio_pcm[s->audio_count++] = left;
    s->audio_pcm[s->audio_count++] = right;
}
// The samples of the SCSP since the last call, for the player window of a campaign (core.c, --pad-file).
static unsigned audio_read(DpMachine *m, int16_t *stereo, unsigned max_frames)
{
    DpSaturn *s = m->impl;
    s->runtime.audio = saturn_audio_sample;
    unsigned frames = s->audio_count / 2;
    if (frames > max_frames) frames = max_frames;
    memcpy(stereo, s->audio_pcm, frames * 2 * sizeof *stereo);
    s->audio_count = 0;
    return frames;
}

#ifdef DP_HAS_GUI
static const SDL_Scancode saturn_keys[] = {
    SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
    SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_RETURN,
    SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_Q, SDL_SCANCODE_W,
};

static int SDLCALL saturn_key_event(void *user, SDL_Event *event)
{
    DpSaturn *s = user;
    if (event->type == SDL_WINDOWEVENT && event->window.event == SDL_WINDOWEVENT_FOCUS_LOST)
        atomic_store(&s->keys, 0);
    if (event->type == SDL_KEYDOWN || event->type == SDL_KEYUP) {
        for (unsigned bit = 0; bit < sizeof saturn_keys / sizeof *saturn_keys; bit++) {
            if (event->key.keysym.scancode != saturn_keys[bit]) continue;
            if (event->type == SDL_KEYDOWN) atomic_fetch_or(&s->keys, 1u << bit);
            else atomic_fetch_and(&s->keys, ~(1u << bit));
        }
    }
    return 1;
}

#endif

static void saturn_live_audio(DpMachine *m);

#ifdef DP_HAS_GUI
static int SDLCALL saturn_emulation_thread(void *user)
{
    DpSaturn *s = user;
    while (SDL_SemWait(s->frame_start) == 0 && !s->stop_thread) {
        s->frame_ok = s->machine.advance_frame(&s->machine, 0);
        saturn_live_audio(&s->machine);
        SDL_SemPost(s->frame_done);
    }
    return 0;
}
#endif

int dp_saturn_live_frame(DpMachine *m, int *closed)
{
#ifdef DP_HAS_GUI
    DpSaturn *s = m->impl;
    if (s->emulation_thread) {
        SDL_SemPost(s->frame_start);
        while (SDL_SemWaitTimeout(s->frame_done, 4) == SDL_MUTEX_TIMEDOUT) {
            if (!*closed && dp_saturn_window_active(m)) *closed = dp_saturn_window_closed(m);
        }
        return s->frame_ok;
    }
#else
    (void)closed;
#endif
    const int ok = m->advance_frame(m, 0);
    saturn_live_audio(m);
    return ok;
}

void dp_saturn_live_start(DpMachine *m, int sound)
{
#ifdef DP_HAS_GUI
    DpSaturn *s = m->impl;
    atomic_init(&s->keys, 0);
    SDL_AddEventWatch(saturn_key_event, s);
    s->controller_init = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) == 0;
    if (!s->controller_init)
        fprintf(stderr, "Saturn controller: %s\n", SDL_GetError());
    if (!getenv("DEEPEEL_SATURN_SINGLE_THREAD")) {
        s->frame_start = SDL_CreateSemaphore(0);
        s->frame_done = SDL_CreateSemaphore(0);
        if (s->frame_start && s->frame_done) {
#if SDL_VERSION_ATLEAST(2, 0, 9)
            s->emulation_thread = SDL_CreateThreadWithStackSize(saturn_emulation_thread, "Saturn SH-2",
                                                              4 * 1024 * 1024, s);
#else
            s->emulation_thread = SDL_CreateThread(saturn_emulation_thread, "Saturn SH-2", s);
#endif
        }
        if (s->emulation_thread) fprintf(stderr, "Saturn: emulation worker active\n");
        else fprintf(stderr, "Saturn: emulation worker unavailable: %s\n", SDL_GetError());
    }
    if (!sound) return;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
        const SDL_AudioSpec format = { .freq = 44100, .format = AUDIO_S16SYS, .channels = 2, .samples = 512 };
        s->audio_init = 1;
        s->audio_device = SDL_OpenAudioDevice(NULL, 0, &format, NULL, 0);
    }
    if (!s->audio_device) {
        fprintf(stderr, "Saturn audio: %s\n", SDL_GetError());
        return;
    }
    s->runtime.audio = saturn_audio_sample;
    SDL_PauseAudioDevice(s->audio_device, 0);
    fprintf(stderr, "Saturn audio: %s (SCSP PCM stereo)\n", SDL_GetCurrentAudioDriver());
#else
    (void)m;
    (void)sound;
#endif
}

uint32_t dp_saturn_live_input(DpMachine *m)
{
#ifdef DP_HAS_GUI
    static FILE *record;
    static int record_init;
    if (!record_init) {
        record_init = 1;
        const char *path = getenv("DEEPEEL_SAT_RECORD");
        if (path && *path) {
            record = fopen(path, "wb");
            if (record) setvbuf(record, NULL, _IONBF, 0);
            else perror(path);
        }
    }
    DpSaturn *s = m->impl;
    uint32_t mask = atomic_load(&s->keys);
    if (s->controller_init) {
        if (s->controller && !SDL_GameControllerGetAttached(s->controller)) {
            SDL_GameControllerClose(s->controller);
            s->controller = NULL;
        }
        for (int i = 0, count = s->controller ? 0 : SDL_NumJoysticks(); i < count; i++) {
            if (SDL_IsGameController(i) && (s->controller = SDL_GameControllerOpen(i))) {
                fprintf(stderr, "Saturn controller: %s\n", SDL_GameControllerName(s->controller));
                break;
            }
        }
        if (s->controller) {
            static const SDL_GameControllerButton buttons[] = {
                SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
                SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
                SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
                SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y,
                SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
            };
            for (unsigned bit = 0; bit < sizeof buttons / sizeof *buttons; bit++)
                if (SDL_GameControllerGetButton(s->controller, buttons[bit])) mask |= 1u << bit;
            const int x = SDL_GameControllerGetAxis(s->controller, SDL_CONTROLLER_AXIS_LEFTX);
            const int y = SDL_GameControllerGetAxis(s->controller, SDL_CONTROLLER_AXIS_LEFTY);
            if (y < -16000) mask |= 1u;
            if (y > 16000) mask |= 2u;
            if (x < -16000) mask |= 4u;
            if (x > 16000) mask |= 8u;
            if (SDL_GameControllerGetAxis(s->controller, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) mask |= 1u << 11;
            if (SDL_GameControllerGetAxis(s->controller, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) mask |= 1u << 12;
        }
    }
    m->set_input(m, mask);
    {   // DEEPEEL_SAT_LIVE_MASKS=FILE: the played input, appended frame by frame as 3D-pad records (the SAT1 layout of the watch masks,
        // header written by `desync run --watch --live-pad`): the reference producer tails the file, so both cores get the same pad
        static FILE *live_masks;
        static int live_init;
        if (!live_init) {
            live_init = 1;
            const char *path = getenv("DEEPEEL_SAT_LIVE_MASKS");
            if (path && *path && !(live_masks = fopen(path, "ab"))) perror(path);
        }
        if (live_masks) {
            const uint8_t rec[6] = { (uint8_t)mask, (uint8_t)((mask >> 8) & 7), 128, 128,
                                     (uint8_t)((mask >> 11) & 1 ? 255 : 0), (uint8_t)((mask >> 12) & 1 ? 255 : 0) };
            fwrite(rec, 1, sizeof rec, live_masks);
            fflush(live_masks);
        }
    }
    if (record) {
        const uint8_t bytes[2] = { (uint8_t)mask, (uint8_t)(mask >> 8) };
        fwrite(bytes, 1, sizeof bytes, record);
    }
    return mask;
#else
    (void)m;
    return 0;
#endif
}

static void saturn_live_audio(DpMachine *m)
{
#ifdef DP_HAS_GUI
    DpSaturn *s = m->impl;
    if (s->audio_count && SDL_GetQueuedAudioSize(s->audio_device) < 44100 * 4 / 10)
        SDL_QueueAudio(s->audio_device, s->audio_pcm, s->audio_count * sizeof *s->audio_pcm);
    s->audio_count = 0;
#else
    (void)m;
#endif
}

void dp_saturn_live_stop(DpMachine *m)
{
#ifdef DP_HAS_GUI
    DpSaturn *s = m->impl;
    if (s->emulation_thread) {
        s->stop_thread = 1;
        SDL_SemPost(s->frame_start);
        SDL_WaitThread(s->emulation_thread, NULL);
    }
    if (s->frame_done) SDL_DestroySemaphore(s->frame_done);
    if (s->frame_start) SDL_DestroySemaphore(s->frame_start);
    SDL_DelEventWatch(saturn_key_event, s);
    s->runtime.audio = NULL;
    if (s->audio_device) SDL_CloseAudioDevice(s->audio_device);
    if (s->audio_init) SDL_QuitSubSystem(SDL_INIT_AUDIO);
    if (s->controller) SDL_GameControllerClose(s->controller);
    if (s->controller_init) SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
#else
    (void)m;
#endif
}

// Generic watch picture: the on-demand VDP renderer reads the machine without changing it, so watch(on) needs no state.
static void watch_picture(DpMachine *m, int on) { (void)m; (void)on; }

static int render_picture(DpMachine *m, uint32_t *argb, unsigned cap, int *w, int *h)
{
    if (cap < SATURN_VDP_MAX_W * SATURN_VDP_MAX_H) return 0;
    unsigned uw, uh;
    render_frame(m->impl, argb, &uw, &uh);  // Display-off frames are valid black frames.
    *w = (int)uw; *h = (int)uh;
    return 1;
}

static void observe(DpMachine *m, const DpObservers *obs, void *user)
{
    DpSaturn *s = m->impl;
    s->observers = obs;
    s->user = user;
}

static void saturn_proc_event(void *context, const SaturnProcEvent *ev)
{
    DpSaturn *s = context;
    static int dbg = -1;
    if (dbg < 0) dbg = getenv("DEEPEEL_SAT_VDPDBG") ? atoi(getenv("DEEPEEL_SAT_VDPDBG")) : 0;
    if (dbg && ev->unit == SATURN_PROC_VDP1) {
        if (ev->phase == SATURN_PROC_START) {
            if (dbg >= 2)
                fprintf(stderr, "vdp1 start f=%llu phase=%u cyc=%llu fb=%u\n",
                        (unsigned long long)ev->frame, (unsigned)s->runtime.state.video_phase,
                        (unsigned long long)s->runtime.state.cycles, (unsigned)s->runtime.state.vdp1_draw_fb);
        } else if (ev->phase == SATURN_PROC_BUSY)
            fprintf(stderr, "vdp1 busy f=%llu start=%llu cur=%03x credit=%d cmds=%llu cost=%llu drawn=%llu span_us=%.1f cpu_us=%.1f\n",
                    (unsigned long long)ev->frame, (unsigned long long)ev->start_frame,
                    (unsigned)ev->command, (int)s->runtime.state.vdp1_credit,
                    (unsigned long long)ev->commands, (unsigned long long)ev->cost,
                    (unsigned long long)ev->pixels, ev->span_us, ev->host_us);
        else if (ev->phase == SATURN_PROC_RESTART)
            fprintf(stderr, "vdp1 restart f=%llu prev_start=%llu cmds=%llu cost=%llu drawn=%llu last=%03x span_us=%.1f cpu_us=%.1f\n",
                    (unsigned long long)ev->frame, (unsigned long long)ev->start_frame,
                    (unsigned long long)ev->commands, (unsigned long long)ev->cost,
                    (unsigned long long)ev->pixels, ev->command, ev->span_us, ev->host_us);
        else if (ev->phase == SATURN_PROC_INVALID)
            fprintf(stderr, "vdp1 invalid f=%llu start=%llu cmds=%llu cost=%llu drawn=%llu last=%03x span_us=%.1f cpu_us=%.1f\n",
                    (unsigned long long)ev->frame, (unsigned long long)ev->start_frame,
                    (unsigned long long)ev->commands, (unsigned long long)ev->cost,
                    (unsigned long long)ev->pixels, ev->command, ev->span_us, ev->host_us);
        else if (ev->phase == SATURN_PROC_DONE)
            fprintf(stderr, "vdp1 end f=%llu start=%llu cmds=%llu cost=%llu drawn=%llu last=%03x span_us=%.1f cpu_us=%.1f\n",
                    (unsigned long long)ev->frame, (unsigned long long)ev->start_frame,
                    (unsigned long long)ev->commands, (unsigned long long)ev->cost,
                    (unsigned long long)ev->pixels, ev->command, ev->span_us, ev->host_us);
    }
    if (dbg && ev->stall && !(ev->phase == SATURN_PROC_BUSY && ev->frame != ev->start_frame + 1)) {
        fprintf(stderr, "%s abnormal blit f=%llu phase=%s us=%.1f span_us=%.1f commands=%llu cost=%llu pixels=%llu cmd=%03x\n",
                ev->unit == SATURN_PROC_VDP1 ? "vdp1" : "vdp2", (unsigned long long)ev->frame,
                ev->phase == SATURN_PROC_BUSY ? "busy" : ev->phase == SATURN_PROC_RESTART ? "restart" :
                ev->phase == SATURN_PROC_INVALID ? "invalid" : ev->phase == SATURN_PROC_DONE ? "done" : "start",
                ev->host_us, ev->span_us, (unsigned long long)ev->commands,
                (unsigned long long)ev->cost, (unsigned long long)ev->pixels, ev->command);
    }
    if (dbg && ev->unit == SATURN_PROC_VDP2) {
        const uint8_t *r = s->runtime.state.vdp2_regs;
#define SAT_R16(o) ((unsigned)(r[(o)] << 8 | r[(o) + 1]))
        fprintf(stderr, "vdp2 f=%llu mode=%ux%u us=%.1f tvm=%04x bgon=%04x chctla=%04x chctlb=%04x pnc=%04x,%04x,%04x,%04x plsz=%04x prina=%04x prinb=%04x prinr=%04x ccctl=%04x wctl=%04x,%04x,%04x,%04x,%04x rpmd=%04x\n",
                (unsigned long long)ev->frame, (unsigned)(ev->command >> 16),
                (unsigned)(ev->command & 0xffff), ev->span_us,
                SAT_R16(0x00), SAT_R16(0x20), SAT_R16(0x28), SAT_R16(0x2a),
                SAT_R16(0x30), SAT_R16(0x32), SAT_R16(0x34), SAT_R16(0x36), SAT_R16(0x3a),
                SAT_R16(0xf8), SAT_R16(0xfa), SAT_R16(0xfc), SAT_R16(0xec),
                SAT_R16(0xd0), SAT_R16(0xd2), SAT_R16(0xd4), SAT_R16(0xd6), SAT_R16(0xd8), SAT_R16(0xb0));
#undef SAT_R16
    }
    if (s->processing_cb) {
        const DpProcEvent out = {
            .unit = ev->unit == SATURN_PROC_VDP1 ? "vdp1" : "vdp2",
            .phase = (uint8_t)ev->phase, .stall = ev->stall, .command = ev->command,
            .frame = ev->frame, .start_frame = ev->start_frame, .commands = ev->commands,
            .cost = ev->cost, .pixels = ev->pixels, .host_us = ev->host_us, .span_us = ev->span_us,
        };
        s->processing_cb(s->processing_user, &out);
    }
}

static void processing(DpMachine *m, void (*fn)(void *user, const DpProcEvent *), void *user)
{
    DpSaturn *s = m->impl;
    s->processing_cb = fn;
    s->processing_user = user;
    s->runtime.processing = fn ? saturn_proc_event : NULL;
    s->runtime.processing_user = fn ? s : NULL;
}

static void close_machine(DpMachine *m)
{
    DpSaturn *s = m->impl;
    if (s->probe_framebuffer)
        fprintf(stderr, "Saturn VDP1 framebuffer through frame %" PRIu64
                        ": SH-2 reads=%" PRIu64 ", SH-2 writes=%" PRIu64 " (nonzero=%" PRIu64
                        ")\n",
                s->runtime.state.frame, s->framebuffer_reads, s->framebuffer_writes,
                s->framebuffer_nonzero_writes);
#ifdef DP_HAS_SATURN_VULKAN
    saturn_vulkan_close(s->video);
    if (s->pc.window) pc_frontend_close(&s->pc);
#endif
    if (getenv("DEEPEEL_SATURN_NATIVE_STATS"))
        fprintf(stderr, "Saturn native SH-2 words=%" PRIu64 "\n", s->runtime.native_steps);
#ifdef SATURN_HAS_REPLAY_BATCH
    if (getenv("DEEPEEL_SATURN_NATIVE_STATS"))
        fprintf(stderr, "Saturn region steps=%" PRIu64 " misses=%" PRIu64 "\n",
                s->runtime.region_steps, s->runtime.region_misses);
#endif
    dp_dm_free(m->dmap);
    dp_dirty_close(s->dirty);
    s->kept[DP_KEEP_BASE].data = NULL;   // borrowed
    for (unsigned k = 0; k < DP_KEEP_SLOTS; k++) { free(s->kept[k].data); free(s->kept[k].stale); }
    free(s->sites);
    if (s->cov_own && s->cov) {
        free(s->cov->rows);
        free(s->cov->table);
        pthread_mutex_destroy(&s->cov->lock);
        free(s->cov);
    }
    free(s->dm);
    dp_saturn_disc_close(s->disc_own);
    free(m->impl);
}

static DpMachine *clone_machine(DpMachine *m, unsigned worker)
{
    (void)worker;
    const DpSaturn *root = m->impl;
    DpMachine *copy = root->bios_profile
        ? dp_machine_saturn_hle(root->image, root->bios_profile)
        : dp_machine_saturn(root->image);
    if (copy) {
        DpSaturn *s = copy->impl;
        dp_saturn_bind_pads(copy, root->pads, root->pad_count);
        s->coverage_words = root->coverage_words;
        s->cov = root->cov;
        s->cov_own = 0;
        s->disc = root->disc;
        s->runtime.observe_opcode = root->runtime.observe_opcode;
        s->shared_stops = root->shared_stops;
        s->shared_dma_unsupported = root->shared_dma_unsupported;
    }
    return copy;
}

static const uint8_t *g_bios;
static size_t g_bios_size;
static int g_hle_boot_full;
void dp_saturn_set_bios(const uint8_t *bios, size_t size) { g_bios = bios; g_bios_size = size; }
void dp_saturn_set_hle_boot(int full) { g_hle_boot_full = full != 0; }

unsigned dp_saturn_hle_skipped_frames(DpMachine *m, const char *emulator, unsigned movie_frames)
{
    const DpSaturn *s = m->impl;
    const SaturnImage *image = s->image;
    const size_t product = image->sector_header + 0x20;
    if (s->runtime.bios || !s->runtime.hle || !saturn_hle_profile_descriptor(s->bios_profile) ||
        !(s->bios_profile == SATURN_BIOS_US_100 || s->bios_profile == SATURN_BIOS_US_100A || s->bios_profile == SATURN_BIOS_US_101) ||
        !image->disc || product + 16 > image->disc_size ||
        memcmp(image->disc + product, "MK-81007  V1.002", 16)) return 0;

    // Clockwork Knight: the first BizHawk US 1.00a capture already executing
    // game code is frame 461; the HLE's corresponding first sample is frame 1.
    // Only the three calibrated recordings share this startup input sequence.
    if ((movie_frames == 52693 && !strcmp(emulator, "BizHawk 2.2.1")) ||
        (movie_frames == 51775 && !strcmp(emulator, "BizHawk 2.3.1")) ||
        (movie_frames == 50667 && !strcmp(emulator, "BizHawk 2.4.2"))) return 460;
    return 0;
}

int dp_saturn_replay_rtc(DpMachine *m, const char *initial_time, unsigned language)
{
    DpSaturn *s = m->impl;
    return saturn_replay_saturnus_rtc(&s->runtime, initial_time, language);
}

void dp_saturn_replay_saturnus_seek(DpMachine *m)
{
    DpSaturn *s = m->impl;
    saturn_cd_set_reference_seek(&s->runtime, 1);
}


// DP_SATURN_HWTRACE=file: every CPU/DMA access to a hardware register as 20-byte little-endian records {frame, pc, addr, value, info},
// info = write | width << 8 | cpu << 16 (the same layout the patched Yabause oracle writes with YB_HWTRACE): see src/core/desync_hw.c.
static FILE *g_hwtrace;
static DpEvLog *g_ev;   // DEEPEEL_EVLOG: cycle-stamped event log (src/core/evlog.c), shared declaration with the Saturnus harness
static void ev_sink(void *user, unsigned kind, unsigned cpu, uint32_t pc, uint32_t a, uint32_t b, uint32_t v)
{
    DpSaturn *s = user;
    static const unsigned map[] = { SEV_IRQ, SEV_DMA, SEV_CDCMD, SEV_EXC };   // SAT_EV_* -> declaration
    if (kind >= 4u) return;
    const unsigned k = map[kind];
    if (!dp_evlog_wants(g_ev, k, s->runtime.state.frame)) return;
    if (k == SEV_IRQ) { b = 0; v = 0; } else if (k == SEV_EXC) { b = 0; v = 0; } else if (k == SEV_CDCMD) v = 0;
    dp_evlog_emit(g_ev, s->runtime.state.frame, s->runtime.state.cycles, cpu, k, pc & 0x1fffffffu, a, b, v);
}
static int hw_region(uint32_t a) { return sev_hw_region(a); }
static void hw_probe(void *user, int write, uint32_t addr, unsigned width, uint32_t value, uint32_t pc, int slave)
{
    DpSaturn *s = user;
    value &= UINT32_MAX >> (8u * (4u - width));
    if (s->probe_framebuffer && framebuffer_address(addr)) {
        if (write) {
            ++s->framebuffer_writes;
            if (value) ++s->framebuffer_nonzero_writes;
        } else {
            ++s->framebuffer_reads;
        }
    }
    {   // DEEPEEL_SAT_WATCHVAL=HEX: log writes of a given value (diagnostic)
        static int64_t wv = -2; if (wv == -2) wv = getenv("DEEPEEL_SAT_WATCHVAL") ? (int64_t)strtoul(getenv("DEEPEEL_SAT_WATCHVAL"), NULL, 16) : -1;
        if (wv >= 0 && write && (uint32_t)value == (uint32_t)wv)
            fprintf(stderr, "wval frame=%llu cpu=%d pc=%08x pr=%08x W%u %08x <- %08x\n",
                    (unsigned long long)s->runtime.state.frame, slave, pc,
                    DP_SAT_CPU_CUR(&s->runtime).pr, width, addr, value);
    }
    {   // DEEPEEL_SAT_WATCHR=HEX_ADDR[:HEX_LEN]: log reads of a physical range (diagnostic)
        static int64_t ra = -2, rl = 16; static int rinit = -1;
        if (rinit < 0) { rinit = 0; const char *e = getenv("DEEPEEL_SAT_WATCHR");
            if (e) { ra = (int64_t)strtoul(e, NULL, 16); const char *c = strchr(e, ':'); if (c) rl = strtol(c + 1, NULL, 16); } }
        if (ra >= 0 && !write && (uint64_t)addr >= (uint64_t)ra && (uint64_t)addr < (uint64_t)ra + (uint64_t)rl)
            fprintf(stderr, "rwatch frame=%llu cpu=%d pc=%08x pr=%08x R%u %08x -> %08x clock=%llu\n",
                    (unsigned long long)s->runtime.state.frame, slave, pc,
                    DP_SAT_CPU_CUR(&s->runtime).pr, width, addr, value,
                    (unsigned long long)s->runtime.state.cycles);
    }
    if (g_ev) {
        const uint64_t fr = s->runtime.state.frame;
        const int hw = hw_region(addr);
        const unsigned k = hw ? (write ? SEV_REGW : SEV_REGR) : (write && dp_evlog_mem_hit(g_ev, addr & 0x1fffffffu, width) ? SEV_MEMW : SEV_COUNT);
        if (k != SEV_COUNT && dp_evlog_wants(g_ev, k, fr)) dp_evlog_emit(g_ev, fr, s->runtime.state.cycles, (unsigned)slave, k, pc & 0x1fffffffu, addr >= 0xfffffe00u ? addr : addr & 0x1fffffffu, width, value);
    }
    const uint32_t physical = addr & 0x1fffffffu;
    if (s->watch_length && write && s->runtime.state.frame >= s->watch_from &&
        physical + width > s->watch_address &&
        physical < (uint64_t)s->watch_address + s->watch_length)
        fprintf(stderr, "wwatch frame=%llu cpu=%d pc=%08x pr=%08x W%u %08x <- %08x clock=%llu gbr=%08x r14=%08x\n",
                (unsigned long long)s->runtime.state.frame, slave, pc,
                DP_SAT_CPU_CUR(&s->runtime).pr, width, addr, value,
                (unsigned long long)s->runtime.state.cycles,
                DP_SAT_CPU_CUR(&s->runtime).gbr,
                DP_SAT_CPU_CUR(&s->runtime).r[14]);
    if (s->watch_length && write && getenv("DEEPEEL_SAT_WATCHSTACK") && s->runtime.state.frame >= s->watch_from &&
        physical + width > s->watch_address && physical < (uint64_t)s->watch_address + s->watch_length) {
        const uint32_t sp = DP_SAT_CPU_CUR(&s->runtime).r[15];
        fprintf(stderr, "  stack sp=%08x:", sp);
        for (unsigned k = 0; k < 10; k++) { const uint32_t a = sp + 4 * k; fprintf(stderr, " %02x%02x%02x%02x", saturn_peek(&s->runtime, a), saturn_peek(&s->runtime, a + 1), saturn_peek(&s->runtime, a + 2), saturn_peek(&s->runtime, a + 3)); }
        fputc('\n', stderr);
    }
    static int sr = -1; if (sr < 0) sr = getenv("DEEPEEL_SAT_WATCHSND") != NULL;   // log the distinct (pc, address) reads of sound RAM / SCSP after frame 950
    if (sr && !write && !slave && s->runtime.state.frame >= 950 && (addr & 0x1fe00000u) == 0x05a00000u) {
        static uint32_t seen[4096][2]; static unsigned ns; int hit = 0;
        for (unsigned i = 0; i < ns; i++) if (seen[i][0] == pc && seen[i][1] == addr) { hit = 1; break; }
        if (!hit && ns < 4096) { seen[ns][0] = pc; seen[ns++][1] = addr; fprintf(stderr, "sndread frame=%llu pc=%08x R%u %08x -> %08x\n", (unsigned long long)s->runtime.state.frame, pc, width, addr, value); }
    }
    if (!g_hwtrace || !hw_region(addr)) return;
    const uint32_t rec[5] = { (uint32_t)s->runtime.state.frame, pc, addr, value, (uint32_t)write | width << 8 | (slave ? 1u << 16 : 0u) };
    fwrite(rec, 4, 5, g_hwtrace);
}

static DpMachine *saturn_machine(const SaturnImage *image, const uint8_t *bios,
                                 size_t size, SaturnBiosProfile profile)
{
#ifdef _WIN32
    DpSaturn *s = calloc(1, sizeof *s);
    if (!s) return NULL;
#else   // whole pages of its own, so that the written ones can be followed (keep)
    const size_t whole = (sizeof(DpSaturn) + DP_DIRTY_PAGE - 1) & ~(size_t)(DP_DIRTY_PAGE - 1);
    DpSaturn *s = aligned_alloc(DP_DIRTY_PAGE, whole);
    if (!s) return NULL;
    memset(s, 0, whole);
#endif
    s->runtime.bios = bios;
    s->runtime.bios_size = size;
    if (!saturn_boot(&s->runtime, image)) { free(s); return NULL; }
    if (bios) {   // the console's battery-backed settings: a set clock and a language, or the BIOS waits at its menu
        const char *language = getenv("DEEPEEL_SAT_LANGUAGE");   // 0 English, 1 Deutsch, 2 français, 3 español, 4 italiano, 5 日本語
        s->runtime.state.smpc_time_set = 1;
        s->runtime.state.smem[3] = (uint8_t)((s->runtime.state.smem[3] & 0xf0) | (language ? atoi(language) & 0x0f : 0));
    }
    if (profile) {
        if (!saturn_hle_boot_mode(&s->runtime, image, profile,
                                  g_hle_boot_full ? SATURN_HLE_BOOT_FULL : SATURN_HLE_BOOT_DIRECT)) { free(s); return NULL; }
    } else if (!bios) {
        if (image->sector_size && image->disc) {
            SaturnBiosProfile chosen = saturn_hle_select_profile(image, NULL, NULL, NULL);
            if (!saturn_hle_boot_mode(&s->runtime, image, chosen,
                                      g_hle_boot_full ? SATURN_HLE_BOOT_FULL : SATURN_HLE_BOOT_DIRECT)) { free(s); return NULL; }
        } else {
            saturn_hle_seed(&s->runtime, NULL);
            DP_SAT_CPU_M(&s->runtime.state).vbr = SATURN_WRAM_H;
            DP_SAT_CPU_M(&s->runtime.state).sr = 0;
        }
    }
    {   // DEEPEEL_SAT_RTC="YYYY-MM-DDThh:mm:ss[,LANGUAGE]": a movie-less run starts with the clock and language set, as a TAS does
        // (Saturnus' standalone harness does too), so the BIOS skips its first-boot Set Language / Set Clock screens
        const char *rtc = getenv("DEEPEEL_SAT_RTC");
        if (rtc && strlen(rtc) >= 19) {
            char when[20];
            memcpy(when, rtc, 19); when[19] = 0;
            if (!saturn_replay_saturnus_rtc(&s->runtime, when, rtc[19] == ',' ? (unsigned)atoi(rtc + 20) : 0))
                fprintf(stderr, "deepeel saturn: DEEPEEL_SAT_RTC ignored (YYYY-MM-DDThh:mm:ss[,language])\n");
        }
    }
    s->bios_profile = profile;
    s->image = image;
    s->shared_stops = s->stops;
    s->shared_dma_unsupported = &s->dma_unsupported;
    s->machine = (DpMachine){
        .name = "saturn", .plat = dp_saturn_platform(), .isa = dp_isa_sh2(),
        .code_base = image->base, .linear = 1, .impl = s, .observed_fetch = 1,
        .work_ram_base = SATURN_WRAM_H, .work_ram_len = SATURN_WRAM_SIZE,
        .ram_size = RAM_SIZE, .ram_view_len = RAM_SIZE, .ram_view = ram_view,
        .ram_index = ram_index, .ram_addr = ram_addr, .ram_source = source_get,
        .ram_source_set = source_set, .data_dest = data_dest,
        .state_bytes = bytes, .save = save, .load = load, .scout_load = scout_load, .keep = keep, .rewind = rewind_to, .load_over = load_over, .written_over = written_over, .rom_index = rom_index,
        .fetch = fetch, .fetch_n = fetch_n, .poke = poke, .pc = pc, .set_pc = set_pc,
        .run = run, .invert_condition = alternate, .get_regs = get_regs,
        .ctx_reg_hash = ctx_hash, .state_hash = state_hash, .observe = observe, .processing = processing, .frame = frame, .watch = watch_picture, .render = render_picture,
        // SaturnState.pad: Up Down Left Right A B C Start X Y Z L R, bits 0 to 12
        .stream_progress = stream_progress,
        .play_pads = saturn_pads, .n_play_pads = sizeof saturn_pads / sizeof *saturn_pads, .input_start = 1u << 7,
        .input_bits = 0x1FFFu, .human_pad = human_pad, .audio_read = audio_read, .events = events, .advance_frame = advance_frame, .set_input = set_input, .frame_ns = 16683333,
        .clone = clone_machine, .close = close_machine,
    };
    const char *pcs = getenv("DEEPEEL_SAT_CHECKPOINTS");
    while (pcs) {
        char *end;
        unsigned long addr = strtoul(pcs, &end, 16);
        if (end == pcs || addr > UINT32_MAX || (*end && *end != ',') ||
            s->trace_count == sizeof s->trace_pc / sizeof *s->trace_pc) {
            fprintf(stderr, "DEEPEEL_SAT_CHECKPOINTS expects 1 to 8 hexadecimal PCs, tracing disabled\n");
            s->trace_count = 0;
            break;
        }
        s->trace_pc[s->trace_count++] = (uint32_t)addr;
        pcs = *end ? end + 1 : NULL;
    }
    s->trace_cd = getenv("DP_SATURN_TRACE_CD") != NULL;
    s->trace_after_cd = getenv("DP_SATURN_TRACE_AFTER_CD") != NULL;
    s->runtime.interp_only = getenv("DEEPEEL_SATURN_INTERP") != NULL;
    s->runtime.observe = bus_access;
    s->runtime.copy = bus_copy;
    s->runtime.user = s;
    if (!g_ev && (g_ev = dp_evlog_open("DEEPEEL_", "saturn", g_evlog_saturn, SEV_COUNT))) { s->runtime.ev = ev_sink; s->runtime.ev_user = s; }
    if (!g_hwtrace && getenv("DP_SATURN_HWTRACE")) g_hwtrace = fopen(getenv("DP_SATURN_HWTRACE"), "wb");
    s->probe_framebuffer = getenv("DEEPEEL_SATURN_FB_PROBE") != NULL;
    const char *watch = getenv("DEEPEEL_SAT_WATCHW");
    if (watch) {
        char *end;
        const unsigned long address = strtoul(watch, &end, 16);
        if (end != watch && address <= 0x1fffffffu && (!*end || *end == ':')) {
            const char *length_arg = *end == ':' ? end + 1 : NULL;
            const unsigned long length = length_arg ? strtoul(length_arg, &end, 16) : 4;
            if ((!length_arg || end != length_arg) && !*end && length && length <= 0x20000000u - address) {
                s->watch_address = (uint32_t)address;
                s->watch_length = (uint32_t)length;
            }
        }
        if (!s->watch_length) fprintf(stderr, "DEEPEEL_SAT_WATCHW requires HEX_ADDRESS[:HEX_LENGTH] on the physical bus\n");
        const char *from = getenv("DEEPEEL_SAT_WATCH_FROM");
        if (from && s->watch_length) {
            errno = 0;
            const unsigned long long first = strtoull(from, &end, 10);
            if (*from >= '0' && *from <= '9' && !*end && !errno)
                s->watch_from = first;
            else {
                fprintf(stderr, "DEEPEEL_SAT_WATCH_FROM requires a nonnegative decimal frame\n");
                s->watch_length = 0;
            }
        }
    }
    if (s->probe_framebuffer || g_hwtrace || g_ev || s->watch_length || getenv("DEEPEEL_SAT_WATCHR") ||
        getenv("DEEPEEL_SAT_WATCHSND"))
        s->runtime.probe = hw_probe;
    for (unsigned i = 0; i < image->count; i++) {
        const SaturnSegment *seg = &image->segments[i];
        const uint32_t start = (uint32_t)ram_index(&s->machine, seg->addr);
        for (uint32_t off = 0; off < seg->size; off++)
            source_set(&s->machine, start + off, ORIGINAL | (seg->addr - image->base + off + 1));
    }
    saturn_declare(&s->machine);
    code_rows_open(s);
    return &s->machine;
}

DpMachine *dp_machine_saturn(const SaturnImage *image)
{
    return saturn_machine(image, g_bios, g_bios_size, SATURN_BIOS_DEFAULT);
}

DpMachine *dp_machine_saturn_hle(const SaturnImage *image, SaturnBiosProfile profile)
{
    if (!profile) return NULL;
    return saturn_machine(image, NULL, 0, profile);
}

void dp_saturn_report(DpMachine *m, FILE *out)
{
    const DpSaturn *s = m->impl;
    const SaturnImage *image = s->image;
    fprintf(out, "Saturn boot image: base=%08" PRIx32 " entry=%08" PRIx32 " size=%zu\n",
            image->base, image->entry, image->size);
    for (unsigned i = 0; i < image->count; i++) {
        const SaturnSegment *seg = &image->segments[i];
        fprintf(out, "  area offset=0x%" PRIx32 " bytes=%" PRIu32 " file_offset=0x%" PRIx64
                " sector=%u header=%u\n", seg->addr - image->base, seg->size,
                seg->file_offset, image->sector_size, image->sector_header);
    }
    const uint64_t dma = atomic_load_explicit(s->shared_dma_unsupported, memory_order_relaxed);
    fprintf(out, "  unsupported SCU DMA requests: %" PRIu64 "\n", dma);
    fprintf(out, "  CD block: disc %s, %" PRIu32 " commands, %" PRIu32 " unhandled (last %02" PRIx32 ")\n",
            image->disc ? "present" : "absent", atomic_load_explicit(&g_cd_commands_max, memory_order_relaxed), s->runtime.state.cdb.unhandled,
            s->runtime.state.cdb.last_unhandled);
    for (unsigned i = SATURN_SLEEP; i <= SATURN_ADDRESS_ERROR; i++) {
        const uint64_t n = atomic_load_explicit(&s->shared_stops[i], memory_order_relaxed);
        if (n) fprintf(out, "  stop %s: %" PRIu64 "\n", saturn_stop_name(i), n);
    }
    fprintf(out, "  last stop pc: %08" PRIx32 " (fault pc %08" PRIx32 ", pr %08" PRIx32 ", previous pc %08" PRIx32 ")\n", atomic_load_explicit(&g_last_stop_pc, memory_order_relaxed),
            atomic_load_explicit(&g_last_fault_pc, memory_order_relaxed), atomic_load_explicit(&g_last_pr, memory_order_relaxed), atomic_load_explicit(&g_last_prev_pc, memory_order_relaxed));
}
