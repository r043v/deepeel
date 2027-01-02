/* Frame boundary driver of the generated C builds. */
#include "dsy4/writer.h"
#include "m0_host_util.h"
#include <errno.h>

static void fail(const char *msg) {
    fprintf(stderr, "PICO-8 capture: %s\n", msg);
    exit(2);
}

#ifdef P8_COUNT_INSTRUCTIONS
#include "instructions.h"
#else
#define MEASURE(name, call) call
#define REPORT() ((void)0)
#endif

static void le32(uint8_t *p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) p[i] = v >> (8 * i);
}

static DpDsyWriter writer;

/* One revision per domain, in the order below. */
#define SHARED_NAMES "input", "screen", "palette", "rng", "fps"
static const uint8_t shared_schema[] = {1, 1, 1, 1, 1};
static const uint8_t native_schema[] = {1, 2, 2}; /* audio, logic, gc_roots */

#include "p8main.h"
#include "p8_audio.h"
#include "logic.h"

void p8_error(const char *msg, const char *what) {
    fprintf(stderr, "frame %u: %s %s\n", p8_frames, msg, what);
    exit(2);
}

static void rng_word(void *data, uint32_t size, void *ctx) {
    uint8_t **cursor = ctx;
    if (size > 4) return; /* the library state saves cartdata after the RNG */
    if (size != 4) fail("unexpected RNG layout");
    le32(*cursor, *(uint32_t *)data);
    *cursor += size;
}

static void save(void *data, uint32_t size, void *ctx) {
    if (fwrite(data, 1, size, ctx) != size) fail("state write");
}

static void load(void *data, uint32_t size, void *ctx) {
    if (fread(data, 1, size, ctx) != size) fail("state read");
}

/* Restore inside the same process: saved pointers never leave their address space. */
static void restore(void) {
    FILE *f = tmpfile();
    if (!f) fail("temporary state");
    p8_state_io(save, f, 0);
    p8_frame(0);
    rewind(f);
    p8_state_io(load, f, 1);
    fclose(f);
}

int main(int argc, char **argv) {
    if (argc != 6 && argc != 7) fail("expected CART OUT FRAMES INPUT RESTORE_AT [GC_INTERVAL]");
    if (!dp_dsy_open_capture(&writer, argv[2], 1)) fail(strerror(errno));
    unsigned count = strtoul(argv[3], NULL, 10), at = strtoul(argv[5], NULL, 10);
    unsigned gc_interval = argc == 7 ? strtoul(argv[6], NULL, 10) : 10;
    prepare_bindings();
    p8_start();
#ifdef P8_COUNT_INSTRUCTIONS
    start_counter();
    unsigned long long game_cost, audio_cost, gc_cost;
#endif
    for (unsigned i = 0; i < count; ++i) {
        uint16_t buttons = m0_scripted(argv[4], i);
        uint8_t input[] = {buttons, buttons >> 8};
        const char *names[] = {SHARED_NAMES, "p8_schema", "audio", "logic", "gc_roots", "p8_native"};
        if (at && i == at) restore();
        MEASURE(game_cost, p8_frame(buttons));
        unsigned frame = p8_frames;
        if (p8_fps != 30 && p8_fps != 60) fail("unsupported frame rate");
        uint8_t fps = p8_fps, rng[8], *cursor = rng, palette[32], pcm[735];
        memcpy(palette, p8g.pal_draw, 16);
        memcpy(palette + 16, p8g.pal_screen, 16);
        p8_lib_state_io(rng_word, &cursor);
        /* Absolute boundaries also preserve the fractional sample on odd restores. */
        unsigned samples = (uint64_t)frame * 22050 / fps - (uint64_t)i * 22050 / fps;
        MEASURE(audio_cost, p8_audio_render(pcm, samples));
        if (dp_dsy_domain_wanted("gc_roots", frame)) capture_roots();
#ifdef P8_COUNT_INSTRUCTIONS
        gc_cost = 0;
#endif
        if (gc_interval && frame % gc_interval == 0) {
            P8_COUNT_SITE(gc_periodic);
            MEASURE(gc_cost, p8_gc());
        }
        REPORT();
        if (dp_dsy_domain_wanted("logic", frame)) capture_logic();
        const uint8_t *data[] = {input, p8_screen, palette, rng, &fps, shared_schema, pcm, logic, missing_roots, native_schema};
        uint32_t sizes[] = {2, 8192, 32, 8, 1, sizeof shared_schema, samples, used,
                            global_count ? global_count : 1, sizeof native_schema};
        if (frame != i + 1) fail("frame counter mismatch");
        if (!dp_dsy_frame(&writer, frame, sizeof sizes / sizeof *sizes, names, data, sizes))
            fail("DSY4 write");
    }
    if (!dp_dsy_flush(&writer)) fail("DSY4 flush");
    dp_dsy_close(&writer);
    return 0;
}
