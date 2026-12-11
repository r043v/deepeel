#ifndef DEEPEEL_DSY_READER_H
#define DEEPEEL_DSY_READER_H
// One reader for the DSY1/DSY2 captures, shared by `desync inspect`, `timeline`, `explain` and the DSY1 comparator.
// A capture is the magic, then records: u32 frame, u16 block count, blocks {u8 name length, name, u32 length, bytes}.
#include <stdint.h>
#include <stdio.h>

#define DSY_NAME_MAX 32
typedef struct { char name[DSY_NAME_MAX]; uint32_t len; uint8_t *d; } DsyBlk;
typedef struct { uint32_t frame; unsigned n; DsyBlk *b; } DsyRec;

typedef struct {
    FILE *f; const char *path; long size; uint32_t last;
    int strict;            // names are 1..23 characters of [A-Za-z0-9_-.], unique within the record
    int allow_empty;       // zero-length blocks are legal (always legal when strict)
    int quiet;             // no message on stderr (the caller reports the status)
    int check_order;       // frames must strictly increase (an error message is printed)
    int in_progress;       // the file is still being written: an incomplete tail record is a clean end
    const char *const *want; int nwant;   // keep only these blocks (NULL: all); the others are skipped unread
    char magic;            // '1', '2' or '3' (diffs against the previous record, rebuilt by dsy_next) once opened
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
#endif
