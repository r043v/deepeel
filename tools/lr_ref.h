/* Shared by the *_compare_reference probes: the libretro types they use and the loader that resolves a
 * reference core's entry points (dlopen). Nothing of any core is copied: only the public libretro ABI. */
#ifndef DP_TOOLS_LR_REF_H
#define DP_TOOLS_LR_REF_H
#include <dlfcn.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

struct lr_system_info { const char *library_name, *library_version, *valid_extensions; bool need_fullpath, block_extract; };
struct lr_game_info { const char *path; const void *data; size_t size; const char *meta; };

typedef bool (*lr_environment_t)(unsigned cmd, void *data);
typedef void (*lr_video_t)(const void *data, unsigned w, unsigned h, size_t pitch);
typedef void (*lr_poll_t)(void);
typedef int16_t (*lr_input_state_t)(unsigned port, unsigned device, unsigned index, unsigned id);

typedef struct {
    void *lib;
    void (*run)(void);
    void (*reset)(void);   /* retro_reset: NULL when the core has none */
    void (*set_env)(lr_environment_t);
    void (*set_video)(lr_video_t);
    void (*set_poll)(lr_poll_t);
    void (*set_input)(lr_input_state_t);
    void (*set_audio)(void (*)(int16_t, int16_t));
    void (*set_audio_batch)(void (*)(int16_t *, size_t));
    unsigned (*api)(void);
    void (*init)(void);
    bool (*load)(const struct lr_game_info *);
    void *(*mem_data)(unsigned);
    size_t (*mem_size)(unsigned);
    void (*get_info)(struct lr_system_info *);
} LrCore;

/* 0 when every mandatory entry point resolved (retro_reset and retro_get_system_info are optional), 2 otherwise */
static int lr_core_open(LrCore *c, const char *so) {
    *c = (LrCore){0};
    c->lib = dlopen(so, RTLD_NOW | RTLD_LOCAL);
    if (!c->lib) { fprintf(stderr, "dlopen %s: %s\n", so, dlerror()); return 2; }
    const struct { const char *sym; void *dst; int optional; } t[] = {
        { "retro_run", &c->run, 0 }, { "retro_reset", &c->reset, 1 },
        { "retro_set_environment", &c->set_env, 0 }, { "retro_set_video_refresh", &c->set_video, 0 },
        { "retro_set_input_poll", &c->set_poll, 0 }, { "retro_set_input_state", &c->set_input, 0 },
        { "retro_set_audio_sample", &c->set_audio, 0 }, { "retro_set_audio_sample_batch", &c->set_audio_batch, 0 },
        { "retro_api_version", &c->api, 0 }, { "retro_init", &c->init, 0 }, { "retro_load_game", &c->load, 0 },
        { "retro_get_memory_data", &c->mem_data, 0 }, { "retro_get_memory_size", &c->mem_size, 0 },
        { "retro_get_system_info", &c->get_info, 1 },
    };
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) {
        void *p = dlsym(c->lib, t[i].sym);
        if (!p && !t[i].optional) { fprintf(stderr, "missing %s\n", t[i].sym); return 2; }
        *(void **)t[i].dst = p;
    }
    return 0;
}
#endif
