#ifndef DP_NEOGEO_INTERNAL_H
#define DP_NEOGEO_INTERNAL_H

#include "neogeo_machine.h"

enum { NG_DP_PORT = 0x1000000, NG_DP_Z80 = 0x1010000, NG_DP_MAIN = 0x2000000, NG_DP_RAM = 0x20800 };
enum { NG_DP_COIN1 = DP_IN_Y, NG_DP_COIN2 = DP_IN_Z, NG_DP_SERVICE = DP_IN_MODE, NG_DP_TEST = DP_IN_TEST };
enum { NG_CAPTURE_DOMAINS = 26 };

typedef struct {
    uint32_t base, size;
} DpNgRegion;

/* values derived at capture time that the declared fields point at (see ng_refresh) */
typedef struct {
    NgMainState c;
    uint8_t lspc_sys, z_r;
    uint64_t audio_next, audio_busy;
    const uint8_t *pal_live;
    const uint32_t *picture;
    uint8_t pending[1 + 2 * 7], *pending_p;
    size_t pending_len;
} NgScratch;

typedef struct {
    DpMachine dp;
    NgMachine *ng;
    NgRoms roms;
    DpNgRegion regions[NG_LSPC + 1];
    const DpObservers *obs;
    void *user;
    uint32_t source[NG_DP_RAM];
    int sound_cpu, watch, capture, picture, raw_events, failed;
    int bios_exit_count;
    uint32_t last_main_pc;
    struct { uint64_t count, hash; } ev[4][NG_EVENT_COUNT];   /* the bus_digest domain, as recorded */
    NgScratch sc;
    uint8_t *trace;
    size_t trace_len, trace_cap;
    uint32_t pixels[NG_WIDTH * NG_HEIGHT];
} DpNeoGeo;

static inline DpNeoGeo *dp_ng(DpMachine *m) { return m->impl; }
void dp_ng_trace(DpNeoGeo *d, const NgEvent *e);
void dp_ng_declare(DpNeoGeo *d);   /* the capture map: called at creation, one per instance */
uint64_t dp_ng_state_hash(DpMachine *m);
uint64_t dp_ng_context_hash(DpMachine *m);
void dp_ng_sync_events(DpNeoGeo *d);
#endif
