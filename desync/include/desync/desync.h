// desync.h: compares two DSY4 captures, frame by frame, and reports the first divergence with the state of the last N frames.
#ifndef DP_DESYNC_H
#define DP_DESYNC_H
#include "dsy4/writer.h"
#ifdef __cplusplus
extern "C" {
#endif
int dp_dsy_inspect(int count, char **paths, FILE *out, int json,
                   int domain_count, char **domains, int sampled, const char *platform);
int dp_dsy_is_hash(const char *path);   // a "DSH1" per-frame hash file

typedef struct DpDsyIgnore { char block[24]; uint32_t lo, hi; } DpDsyIgnore;   // byte range left out of the comparison
typedef struct DpDsyOptions {
    unsigned window;            // frames of full state kept on both sides (default 32)
    uint32_t from;              // start at this frame (a jump through the snapshot table, then the diffs); offsets apply after
    int offset_a, offset_b;     // frames skipped at the start of each stream (alignment)
    int lag_b;                  // --lag-b N: B is N frames behind A (pair A frame F with B frame F-N)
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
    const char *m68k_rom;       // validate candidate WRAM return addresses against calls in a linear ROM
} DpDsyOptions;
// inspect with a mask (`ignore`, the same ranges as the capture comparator) and a persistence verdict over `sustain` frames (0: none).
// `platform` (e.g. "neogeo") enables the platform's landmark decoding in the divergence report; NULL or "" keeps it raw.
int dp_dsy_inspect_ex(int count, char **paths, FILE *out, int json, int domain_count, char **domains, int sampled,
                      const DpDsyIgnore *ignore, unsigned nignore, int sustain, const char *platform);
// returns 0 identical (frames compared in *compared), 1 diverged (report printed to `out`), -1 error
int dp_dsh_compare(const char *pa, const char *pb, const DpDsyOptions *o, FILE *out, uint32_t *compared);   // hash-level comparison (either side .dsh or DSY)
int dp_dsy_sectors(const char *capture, const char *path, uint32_t first, uint32_t last, const char *domain, FILE *out);
int dp_dsy_compare(const char *path_a, const char *path_b, DpDsyOptions *o, FILE *out, uint32_t *compared);   // o->offset_b is updated when --search re-aligns
#ifdef __cplusplus
}
#endif
#endif
