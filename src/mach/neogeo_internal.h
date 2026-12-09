#ifndef DP_NEOGEO_INTERNAL_H
#define DP_NEOGEO_INTERNAL_H

#include "neogeo_machine.h"

enum { NG_DP_PORT = 0x1000000, NG_DP_Z80 = 0x1010000, NG_DP_MAIN = 0x2000000, NG_DP_RAM = 0x20800 };
enum { NG_DP_COIN1 = DP_IN_Y, NG_DP_COIN2 = DP_IN_Z, NG_DP_SERVICE = DP_IN_MODE, NG_DP_TEST = DP_IN_TEST };
enum { NG_CAPTURE_DOMAINS = 26 };

typedef struct {
    uint32_t base, size;
} DpNgRegion;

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
    uint64_t event_count[4][NG_EVENT_COUNT], event_hash[4][NG_EVENT_COUNT];
    uint8_t *trace;
    size_t trace_len, trace_cap;
    uint32_t pixels[NG_WIDTH * NG_HEIGHT];
    uint8_t vram[0x11000], palette[0x4000], video[64], video_ctrl[32], clock[64], cpu[96], sound[48],
            board[224], ym[544], audio[143], inputs[6], event_summary[4 * NG_EVENT_COUNT * 16];
} DpNeoGeo;

static inline DpNeoGeo *dp_ng(DpMachine *m) { return m->impl; }
void dp_ng_trace(DpNeoGeo *d, const NgEvent *e);
unsigned dp_ng_domains(DpMachine *m, DpDomain *out, unsigned max);
uint64_t dp_ng_state_hash(DpMachine *m);
uint64_t dp_ng_context_hash(DpMachine *m);
int dp_ng_dump(DpMachine *m, struct DpDsyWriter *w, uint32_t frame);
void dp_ng_sync_events(DpNeoGeo *d);
#endif
