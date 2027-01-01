/* Frame boundary driver shared by the independent Lua and generated C builds. */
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

/* One revision per domain in the order below. Keep the shared prefix identical. */
#define SHARED_NAMES "input", "screen", "palette", "rng", "fps"
static const uint8_t shared_schema[] = {1, 1, 1, 1, 1};
#ifndef FEMTO_REFERENCE
static const uint8_t native_schema[] = {1, 2, 2}; /* audio, logic, gc_roots */
#endif

#ifdef FEMTO_REFERENCE
#include "p8_emu.h"
#include "p8_parser.h"
#include "p8_lua.h"
#include "p8_input.h"
#include "queue.h"
#include "p8_audio.h"
extern queue_t m_sound_queue;
extern void render_sounds(int16_t *, int);
const char *femto8_version = "DSY4";

static const char *script;
static unsigned limit;

static void reference_frame(void) {
    unsigned i = m_frames;
    uint16_t buttons = m0_scripted(script, i);
    uint8_t input[] = {buttons, buttons >> 8};
    const char *names[] = {SHARED_NAMES, "p8_schema"};
    m_buttons[0] = buttons;
    p8_update_input();
    unsigned frame = ++m_frames;
    if (m_fps != 30 && m_fps != 60) fail("unsupported frame rate");
    uint8_t fps = m_fps;
    int16_t samples[SAMPLE_RATE / 30];
    render_sounds(samples, SAMPLE_RATE / fps);
    const uint8_t *data[] = {input, m_memory + MEMORY_SCREEN, m_memory + MEMORY_PALETTES,
                             m_memory + MEMORY_RNG_STATE, &fps, shared_schema};
    uint32_t sizes[] = {2, 8192, 32, 8, 1, sizeof shared_schema};
    if (frame != i + 1) fail("frame counter mismatch");
    if (!dp_dsy_frame(&writer, frame, sizeof sizes / sizeof *sizes, names, data, sizes))
        fail("DSY4 write");
}

/* Lua can present indefinitely before initialization returns. */
void __wrap_p8_flip(void) {
    reference_frame();
    if (m_frames == limit) {
        if (!dp_dsy_flush(&writer)) fail("DSY4 flush");
        dp_dsy_close(&writer);
        exit(0);
    }
}

static void start_reference(const char *cart) {
    /* Allocate the same buffers as p8_init, without opening SDL or an audio device. */
    m_memory = calloc(1, MEMORY_SIZE);
    m_cart_memory = calloc(1, CART_MEMORY_SIZE);
    m_temp_cart_memory = calloc(1, CART_MEMORY_SIZE);
    m_overlay_memory = calloc(1, MEMORY_SCREEN_SIZE);
    m_file_buffer = calloc(1, FILE_BUFFER_SIZE);
    m_decompression_buffer = calloc(1, DECOMPRESSION_BUFFER_SIZE);
    m_lua_script = calloc(1, LUA_SCRIPT_SIZE);
    m_temp_lua_script = calloc(1, LUA_SCRIPT_SIZE);
    if (!m_memory || !m_cart_memory || !m_temp_cart_memory || !m_overlay_memory ||
        !m_file_buffer || !m_decompression_buffer || !m_lua_script || !m_temp_lua_script)
        fail("out of memory");
    if (parse_cart_file(cart, m_cart_memory, m_file_buffer, m_decompression_buffer, m_lua_script, NULL))
        fail("cannot parse cartridge");
    _queue_init(&m_sound_queue);
    p8_reset_cart();
    p8_seed_rng_state(0);
    if (lua_init_script(cart, m_lua_script) || lua_init()) fail("Lua initialization");
}
#else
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
#endif

int main(int argc, char **argv) {
    if (argc != 6 && argc != 7) fail("expected CART OUT FRAMES INPUT RESTORE_AT [GC_INTERVAL]");
    if (!dp_dsy_open_capture(&writer, argv[2], 1)) fail(strerror(errno));
    unsigned count = strtoul(argv[3], NULL, 10), at = strtoul(argv[5], NULL, 10);
#ifdef FEMTO_REFERENCE
    if (at) fail("restore is native only");
    script = argv[4];
    limit = count;
    if (count) start_reference(argv[1]);
    while (m_frames < count) {
        if (lua_update() || lua_draw()) fail("Lua callback");
        reference_frame();
    }
#else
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
#endif
    if (!dp_dsy_flush(&writer)) fail("DSY4 flush");
    dp_dsy_close(&writer);
    return 0;
}
