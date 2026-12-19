#ifndef DEEPEEL_DSY_READER_H
#define DEEPEEL_DSY_READER_H
// One reader for the DSY1/DSY2 captures, shared by `desync inspect`, `timeline`, `explain` and the DSY1 comparator.
// A capture is the magic, then records: u32 frame, u16 block count, blocks {u8 name length, name, u32 length, bytes}.
#include <stdint.h>
#include <stdio.h>

#define DSY_NAME_MAX 32
// hash/same come from a DSY4 stream (the writer's dp_dsy_hash of the whole block, and "unchanged since the previous record"): 0 for older formats.
typedef struct { char name[DSY_NAME_MAX]; uint32_t len; uint8_t *d; uint64_t hash; int same; } DsyBlk;
typedef struct { uint32_t frame; unsigned n; DsyBlk *b; uint64_t tick; int key; } DsyRec;   // tick: machine clock of the record (DSY4; 0 = frame boundary / unknown)

typedef struct {
    FILE *f; const char *path; long size; uint32_t last;
    int strict;            // names are 1..23 characters of [A-Za-z0-9_-.], unique within the record
    int allow_empty;       // zero-length blocks are legal (always legal when strict)
    int quiet;             // no message on stderr (the caller reports the status)
    int check_order;       // frames must strictly increase (an error message is printed)
    int in_progress;       // the file is still being written: an incomplete tail record is a clean end
    const char *const *want; int nwant;   // keep only these blocks (NULL: all); the others are skipped unread
    char magic;            // '1', '2' or '3' (diffs against the previous record, rebuilt by dsy_next) once opened; a DSY4 stream reads as '3' with v4 set
    int v4;                // DSY4: per-block hash, page deltas, zstd, self-describing header (meta), index rebuilt by scan when the footer is missing
    int verify;            // DSY4: check every rebuilt block against its stored hash (a mismatch is an error: corrupted capture or writer bug)
    char *meta; uint32_t metalen;   // DSY4 header text: "platform=..." lines, then the domain map (the .map sidecar's lines, "#tag" included)
    long data_off;         // first record
    int idx_tried;         // the footer-less index scan ran (dsy_seek does it once, unless the capture is still being written)
    uint32_t interval; int aligned;   // DSY3 header
    struct { uint32_t frame; uint64_t off; } *idx; unsigned nidx;   // the snapshot table of a finished DSY3 capture (NULL: none)
    DsyRec base;           // DSY3: the previous record's wanted blocks
} DsyReader;

// version: '1', '2', '3', or 0 for any. Prints the reason on stderr and returns 0 on failure.
int dsy_open(DsyReader *r, const char *path, int version);
void dsy_close(DsyReader *r);
// Jump to the last full record at or before `frame` (needs the snapshot table); the next dsy_next returns that record, the diffs follow.
// 0 when the capture has no table: the caller reads on from where it is.
int dsy_seek(DsyReader *r, uint32_t frame);
// Position the reader so the next dsy_next returns the first record whose frame is >= `frame`: a jump through the table when there is
// one, then the diffs of the records in between are applied (and dropped).  0 when the capture ends first.
int dsy_goto(DsyReader *r, uint32_t frame);
// 1 record read, 0 end (or an incomplete tail while in_progress), -1 error (already reported when check_order/ in_progress apply)
int dsy_next(DsyReader *r, DsyRec *rec);
void dsy_rec_free(DsyRec *rec);
const DsyBlk *dsy_find(const DsyRec *rec, const char *name);
// Headers only (DSY4): the next record's frame, tick and per-block {name, kind, len, hash}, payloads skipped unread: finding where two
// captures first differ costs the file's block headers, not its bytes.  kind: 0 full, 1 page delta, 2 unchanged.  1 read, 0 end, -1 error.
typedef struct { uint32_t frame; uint64_t tick; int key; unsigned n; struct { char name[DSY_NAME_MAX]; uint8_t kind; uint32_t len; uint64_t hash; uint32_t stored; } b[64]; uint32_t stored; } DsyHdr;   // stored: bytes the block / the record take in the file
int dsy_next_hdr(DsyReader *r, DsyHdr *h);
// Index of a capture without a footer (killed run, live capture read after the fact): one header scan, then dsy_seek/dsy_goto work.
int dsy_rebuild_index(DsyReader *r);
#endif
