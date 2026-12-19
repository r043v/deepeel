// desync.h: generic per-frame machine-state exchange ("DSY1") and the desync finder that compares two streams
// (deepeel/m0boy vs BizHawk or any other emulator) while keeping the full state of the last N frames.
#ifndef DP_DESYNC_H
#define DP_DESYNC_H
#include <stdint.h>
#include <stdio.h>

// File layout: "DSY1", then per frame: u32 frame, u16 nblocks, per block: u8 namelen, name, u32 len, bytes.
// Blocks are named memory areas or register images ("wram", "vram", "regs", "oam", ...): a producer emits the same
// names on both sides; a name present on one side only is reported, not compared.
// "DSY3" (written when the snapshot interval is > 1): the same records, but only every `interval`-th record carries every block in full;
// between them a block is a list of changed byte runs against the previous record.  Header after the magic: u8 aligned, u32 interval.
// Block layout in DSY3: u8 namelen, name, u8 kind (0 full, 1 diff), u32 len, then the bytes (kind 0) or u32 runs and {u32 off, u32 n, bytes}.
// dsy_next (dsy_reader.h) rebuilds the full blocks, so a consumer never sees the difference.
// "DSY4" (DEEPEEL_DSY_FORMAT=4; docs/DESYNC.fr.md "DSY4"): the DSY3 snapshot/diff scheme with, per block, the 64-bit hash of the whole block in the stream
// (a first divergence between two captures is found from the block headers alone: dsy_next_hdr), 256-byte page deltas instead of byte runs, zstd
// instead of LZ4, an "unchanged" kind with no payload, a record tick, a self-describing header (platform line + domain map with tags) and a
// snapshot index that is rebuilt by a header scan when the footer is missing (killed run).  Header after the magic: u8 aligned, u32 interval,
// u32 meta length, meta text.  Record: u32 frame, u16 blocks, u8 flags (bit0 key), u64 tick.  Block: u8 namelen, name, u8 kind (0 full, 1 pages,
// 2 same), u8 codec (0 raw, 1 zstd), u32 len, u64 hash, then for kinds 0/1: u32 payload size, [u32 packed size], bytes.
typedef struct DpDsyBase DpDsyBase;
typedef struct DpDsyAsync DpDsyAsync;
typedef struct DpDsyWriter { FILE *f; int aligned; unsigned interval, since; DpDsyBase *prev; DpDsyAsync *async; struct DsyJob *spare; FILE *hf; int hash_only, live; struct DsyIdx *idx; unsigned nidx, cidx; char *path; int named;
    int v4, hdr_done, zlevel; void *zctx; char *meta; uint32_t metalen; uint64_t tick; } DpDsyWriter;   // v4: DEEPEEL_DSY_FORMAT=4 (below); tick: stamped on the next records (0 = frame boundary)
uint64_t dp_dsy_hash(const void *data, size_t len);   // the per-block hash of the .dsh stream (and of the DSY blocks a comparison hashes on the fly)
// A DSY3 capture ends with a snapshot table (footer "DSIX": count, {u32 frame, u64 offset} per full record, u64 table offset, "DSIX"):
// a reader jumps to the last full record at or before the frame it wants and replays the diffs from there (dsy_seek, dsy_reader.h).
// Background writing: dp_dsy_frame copies the blocks and returns; a thread does the diff, the LZ4 pass and the fwrite.  A producer that
// reads the file while it grows (a live watch) must not use it, or calls dp_dsy_flush.  DEEPEEL_DSY_ASYNC=0 opts out.
int dp_dsy_async_start(DpDsyWriter *w);
int dp_dsy_flush(DpDsyWriter *w);   // wait for the queued records, then fflush; 0 when a write failed
int dp_dsy_open_ex(DpDsyWriter *w, const char *path, int aligned, unsigned interval);   // interval <= 1: a full record every frame (DSY3 still)
unsigned dp_dsy_env_interval(void);   // DEEPEEL_DSY_SNAP: a full snapshot every N records (default 240: the snapshot table makes a jump cost the same at any spacing; 1 = a full record every frame, still DSY3)
struct DpMachine;
int dp_dsy_open_capture(DpDsyWriter *w, const char *path, int aligned);
int dp_dsy_capture(DpDsyWriter *w, struct DpMachine *m, uint32_t frame);
int dp_dsy_inspect(int count, char **paths, FILE *out, int json,
                   int domain_count, char **domains, int sampled, const char *platform);
int dp_dsy_open(DpDsyWriter *w, const char *path);
int dp_dsy_frame(DpDsyWriter *w, uint32_t frame, unsigned n, const char *const *names, const uint8_t *const *data, const uint32_t *len);
void dp_dsy_close(DpDsyWriter *w);

int dp_dsy_is_hash(const char *path);   // a "DSH1" per-frame hash file

typedef struct DpDsyIgnore { char block[24]; uint32_t lo, hi; } DpDsyIgnore;   // byte range left out of the comparison
typedef struct DpDsyOptions {
    unsigned window;            // frames of full state kept on both sides (default 32)
    uint32_t from;              // start at this frame (a jump through the snapshot table, then the diffs); offsets apply after
    int offset_a, offset_b;     // frames skipped at the start of each stream (alignment)
    unsigned show;              // differing bytes listed per block (default 32)
    const DpDsyIgnore *ignore; unsigned nignore;
    const char **domains; int domain_count;
    int soft_domains;           // a selected domain absent from a capture is skipped, not an error (--select classes/levels)
    int live_b;                 // compare only complete records of the growing reference
    int ranges;                 // list the differing bytes as merged ranges (gap <= 16) instead of one per line
    int baseline;               // bytes that already differ at the first compared frame are ignored: the first NEW divergence (HLE vs real boot)
    const char *ring_dir;       // when set, the window's frames of both sides are written there at the divergence
    unsigned search;            // --search N: B can drift by up to N frames (boot of a different length): re-align at the first frame and
                                // whenever a compared frame differs by more than a few thousand bytes, reporting each offset change
    uint32_t until;             // --until FRAME (with --persist): run to that A frame, then list the live differences by the frame they appeared
    unsigned persist;           // --persist N: report only bytes that stay different over N consecutive compared frames, so
                                // streaming buffers and copies caught halfway are walked past
    unsigned tolerance;         // --tolerance N: frames differing by at most N bytes are walked past (transients) and summarised;
                                // the DESYNC report fires on the first frame above the tolerance
} DpDsyOptions;
// inspect with a mask (`ignore`, the same ranges as the DSY1 comparator) and a persistence verdict over `sustain` frames (0: none).
// `platform` (e.g. "neogeo") enables the platform's landmark decoding in the divergence report; NULL or "" keeps it raw.
int dp_dsy_inspect_ex(int count, char **paths, FILE *out, int json, int domain_count, char **domains, int sampled,
                      const DpDsyIgnore *ignore, unsigned nignore, int sustain, const char *platform);
// returns 0 identical (frames compared in *compared), 1 diverged (report printed to `out`), -1 error
int dp_dsh_compare(const char *pa, const char *pb, const DpDsyOptions *o, FILE *out, uint32_t *compared);   // hash-level comparison (either side .dsh or DSY)
int dp_dsy_sectors(const char *capture, const char *path, uint32_t first, uint32_t last, const char *domain, FILE *out);
void dp_dsy_sh2_stop(FILE *out, uint32_t pc, uint32_t pr, uint32_t r4);
int dp_dsy_compare(const char *path_a, const char *path_b, DpDsyOptions *o, FILE *out, uint32_t *compared);   // o->offset_b is updated when --search re-aligns
// gb-boot: a real boot ROM against the boot ROM HLE at the hand-off (src/core/desync_gbboot.c); 0 identical, 1 diverged, 2 error
int dp_desync_gbboot(int argc, char **argv);
int dp_platform_explore_cmd(const char *name, const char *out[3]);   // shared by desync run and the auto campaign
#endif
