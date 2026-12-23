// writer.h: the DSY4 capture writer (format: docs/DSY4.fr.md).  One record per frame, one named block per memory area.
#ifndef DSY4_WRITER_H
#define DSY4_WRITER_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

// "DSY4" is the only capture format.  Blocks are named memory areas or register images ("wram", "vram", "regs", "oam", ...): a producer emits
// the same names on both sides; a name present on one side only is reported, not compared.  Only every `interval`-th record carries every
// block in full; between them a block is a list of changed 256-byte pages (XOR against the previous image) or "unchanged".  Per block the
// 64-bit hash of the whole block rides in the stream (a first divergence between two captures is found from the block headers alone:
// dsy_next_hdr); payloads are zstd when that is strictly smaller; a record carries its tick; the header is self-describing (platform line +
// domain map with tags); the snapshot index is rebuilt by a header scan when the footer is missing (killed run).  Header after the magic:
// u8 aligned, u32 interval, u32 meta length, meta text.  Record: u32 frame, u16 blocks, u8 flags (bit0 key), u64 tick.  Block: u8 namelen,
// name, u8 kind (0 full, 1 pages, 2 same), u8 codec (0 raw, 1 zstd), u32 len, u64 hash, then for kinds 0/1: u32 payload size, [u32 packed size], bytes.
// dsy_next (dsy_reader.h) rebuilds the full blocks, so a consumer never sees the deltas.
typedef struct DpDsyBase DpDsyBase;
typedef struct DpDsyAsync DpDsyAsync;
typedef struct DpDsyWriter { FILE *f; int aligned; unsigned interval, since; DpDsyBase *prev; DpDsyAsync *async; struct DsyJob *spare; FILE *hf; int hash_only, live; struct DsyIdx *idx; unsigned nidx, cidx; char *path; int named;
    int hdr_done, zlevel; void *zctx; char *meta; uint32_t metalen; uint64_t tick; } DpDsyWriter;   // tick: stamped on the next records (0 = frame boundary)
uint64_t dp_dsy_hash(const void *data, size_t len);   // the per-block hash of the .dsh stream (and of the DSY blocks a comparison hashes on the fly)
// A capture ends with a snapshot table (footer "DSIX": count, {u32 frame, u64 offset} per full record, u64 table offset, "DSIX"):
// a reader jumps to the last full record at or before the frame it wants and replays the diffs from there (dsy_seek, dsy_reader.h).
// Background writing: dp_dsy_frame copies the blocks and returns; a thread does the page diff, the zstd pass and the fwrite.  A producer that
// reads the file while it grows (a live watch) must not use it, or calls dp_dsy_flush.  DEEPEEL_DSY_ASYNC=0 opts out.
int dp_dsy_async_start(DpDsyWriter *w);
int dp_dsy_flush(DpDsyWriter *w);   // wait for the queued records, then fflush; 0 when a write failed
int dp_dsy_open_ex(DpDsyWriter *w, const char *path, int aligned, unsigned interval);   // interval <= 1: a full record every frame
unsigned dp_dsy_env_interval(void);   // DEEPEEL_DSY_SNAP: a full snapshot every N records (default 240: the snapshot table makes a jump cost the same at any spacing; 1 = a full record every frame)
int dp_dsy_open_capture(DpDsyWriter *w, const char *path, int aligned);
int dp_dsy_open(DpDsyWriter *w, const char *path);
int dp_dsy_frame(DpDsyWriter *w, uint32_t frame, unsigned n, const char *const *names, const uint8_t *const *data, const uint32_t *len);
void dp_dsy_close(DpDsyWriter *w);
int dp_dsy_domain_wanted(const char *name, uint32_t frame);   // the environment's domain selection: a producer skips assembling what is not recorded
size_t dp_queue_limit_bytes(void);   // bound of the background writers' queues: DEEPEEL_QUEUE_MB, default 1024
typedef struct DpDomain { const char *name; const uint8_t *data; uint32_t len; } DpDomain;   // one named memory area
#ifdef __cplusplus
}
#endif
#endif
