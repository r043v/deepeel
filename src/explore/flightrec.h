// flightrec.h: platform-generic flight recorder and live divergence detector.
// Keeps a RAM-quota-bounded ring of opcode-by-opcode execution & hardware
// events (CPU steps, MMIO/port I/O, DMA/HDMA transfers), a rolling ring of
// full machine-state snapshots and DSY4 hardware dumps, periodic jumpable
// disk checkpoints (--from-state compatible), and a frame-aligned dual-screen
// analyzer against any live reference feed (DpMdRefFeed / DEEPEEL_REF_FEED).
// Works identically with or without the SDL2 --watch window on every DpMachine.
#ifndef DP_FLIGHTREC_H
#define DP_FLIGHTREC_H

#include <stddef.h>
#include <stdint.h>
#include "../core/dpmachine.h"

enum {
    DP_FE_STEP    = 1, // CPU opcode: addr=pc, val=op, aux=first 4 bytes, meta=len
    DP_FE_IO      = 2, // MMIO/port access: addr=port/addr, val=byte, meta=write|(reg_slot<<1)
    DP_FE_DMA     = 3, // hardware DMA/HDMA/copy: addr=src, aux=len, meta=channel/mode
    DP_FE_FRAME   = 4, // frame boundary: addr=pc, aux=input_mask, meta=diff_pct_x100 (0xFFFF=none)
    DP_FE_DIVERGE = 5  // divergence trigger: addr=diff_px, aux=tot_px, meta=diff_pct_x100, val=ref_idx
};

typedef struct DpFlightEvent {
    uint32_t frame;
    uint32_t seq;   // per-frame step/event counter (or ref_vframe on DIVERGE)
    uint32_t addr;
    uint32_t aux;
    uint16_t meta;
    uint8_t  kind;
    uint8_t  val;
} DpFlightEvent;

typedef struct DpFlightConfig {
    const char *dir;          // output root for jump checkpoints & divergence bundles (NULL = auto on demand)
    const char *platform;     // machine/platform name (e.g. "snes", "gb", "md")
    const char *rom_path;     // ROM path (for summary & replay command)
    const char *movie_path;   // movie path (for summary & replay command)
    uint32_t    ram_mb;       // total RAM budget in MiB (0 = disabled; default 128)
    uint32_t    ram_snap_every;  // frames between in-RAM full snapshots (default 1)
    uint32_t    disk_snap_every; // frames between periodic disk jump snapshots (default 1000; 0 = off)
    double      diverge_pct;  // screen diff threshold in percent (default 5.0; <=0 disables screen trigger)
    uint8_t     diverge_tol;  // per-channel RGB tolerance 0..255 (default 16)
    uint32_t    diverge_frames; // consecutive differing compared frames required (default 1)
    int         stop_on_diverge; // 1: signal stop after dumping the divergence bundle
    int         disk_auto;    // 1: allow periodic jump checkpoints even when dir was defaulted
    uint32_t    dump_on_input; // pad bits whose press (rising edge) triggers a full dump of that frame (0 = off)
} DpFlightConfig;

typedef struct DpFlightRec DpFlightRec;

// Create a flight recorder sized to cfg->ram_mb and machine state size.
// Returns NULL if disabled (ram_mb == 0) or allocation fails.
DpFlightRec *dp_flight_create(const DpFlightConfig *cfg, DpMachine *m);
void dp_flight_destroy(DpFlightRec *fr);

// Hot-path recording hooks (lock-free, single-writer on the replay thread).
void dp_flight_step(DpFlightRec *fr, uint32_t pc, const uint8_t *bytes, unsigned len);
void dp_flight_io(DpFlightRec *fr, uint32_t addr, uint8_t val, int write, unsigned reg_slot);
void dp_flight_dma(DpFlightRec *fr, uint32_t src, uint32_t len, unsigned channel_meta);

// Called once per completed frame (works with or without --watch).
// `px/w/h` may be NULL/0 when the machine has no renderer.
// Returns 1 when a divergence triggered and `stop_on_diverge` was requested.
int dp_flight_on_frame(DpFlightRec *fr, DpMachine *m, uint64_t frame, uint32_t input_mask,
                       const uint32_t *px, int w, int h, uint64_t rom_cov_bytes);

// Trigger an immediate manual dump (e.g. watch hotkey 'D' or SIGUSR1).
void dp_flight_request_dump(DpFlightRec *fr, const char *reason);

// Pure screen-comparison helper (exposed for unit tests & external callers).
// Compares two ARGB8888 frames (nearest-mapped if dimensions differ) with
// per-channel tolerance `tol`.  Returns differing pixel percentage [0..100].
double dp_flight_compare_screens(const uint32_t *a, int aw, int ah,
                                 const uint32_t *b, int bw, int bh,
                                 uint8_t tol, uint32_t *diff_px_out,
                                 uint32_t *tot_px_out, double *mae_out);

// Query stats (useful for tests & summary reporting).
typedef struct DpFlightStats {
    uint64_t total_events;
    uint32_t ev_cap;
    uint32_t snap_cap;
    uint32_t snap_count;
    uint32_t dsy_cap;
    uint32_t disk_snaps;
    uint32_t diverges;
    uint32_t last_diverge_frame;
    double   last_diff_pct;
    double   max_diff_pct;
    char     last_dump_dir[512];
} DpFlightStats;
void dp_flight_stats(const DpFlightRec *fr, DpFlightStats *out);

// Global manual-dump flag (set by watch window hotkey 'D' or SIGUSR1).
void dp_flight_global_request_dump(void);
void dp_flight_global_request_dump_why(const char *why);   // same, with the reason recorded in the bundle
int  dp_flight_global_take_dump(void);

#endif
