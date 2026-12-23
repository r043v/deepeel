// report.h: text / JSON / .cov output of the results.
#ifndef DP_REPORT_H
#define DP_REPORT_H

#include "../explore/results.h"
#include "../common.h"
#include "../core/coverage.h"

void dp_report_text(const DpResults *res, const DpConfig *cfg, DpBuf *out);
void dp_report_json(const DpResults *res, const DpConfig *cfg, DpBuf *out);
// same lines, hits from the played sessions only (the map PNG's deepeel_cov)
// ROM data-read heat per 256-byte page, m0boy's romdata-*.prof format
// same, played reads only (the map PNG's deepeel_rom, m0boy's --rom-profile)

// ---- heat: played usage per memory-map zone (heat.c)
typedef struct DpZone {
    uint16_t bank, lo, hi; // lo/hi inclusive, 0x0000..0x3FFF within the bank
    uint8_t cls;           // DP_MAP_* class of the run
    uint32_t bytes;
    uint64_t exec, reads;  // played instructions executed / ROM bytes read
    uint32_t rank;         // 1 = hottest
    int hot;               // in the hot set (90% of usage)
} DpZone;
typedef struct DpHeat {
    DpZone *z; // ROM order
    int n, used_n, hot_n;
    uint32_t hot_bytes;
    uint64_t exec_total, read_total;
} DpHeat;
// zones of a dp_map_build array, ranked by played usage
int dp_heat_build(const DpResults *res, const uint8_t *map, DpHeat *h);
void dp_heat_free(DpHeat *h);
void dp_heat_top_text(const DpHeat *h, int top, DpBuf *out); // text report
// per-byte played heat for the map image (malloc'd, banks*0x4000)

// classification of a 64-byte block of the ROM for the map views
char dp_block_class(const DpResults *res, int bank, int block);

// ---- .map: classification of 100% of the ROM (see map.c)
enum { DP_MAP_UNKNOWN, DP_MAP_CODE_NAT, DP_MAP_CODE_FORCED, DP_MAP_CODE_STATIC,
       DP_MAP_DATA_COPIED, DP_MAP_DATA_READ, DP_MAP_DATA_STATIC, DP_MAP_TABLE, DP_MAP_PAD,
       DP_MAP_INF_DATA, DP_MAP_INF_CODE, DP_MAP_INF_PAD, DP_MAP_PROB_CODE, DP_MAP_PROB_DATA,
       DP_MAP_DATA_MUSIC, DP_MAP_DATA_SAMPLE, DP_MAP_DATA_CRAM, DP_MAP_DATA_VRAM,
       DP_MAP_DATA_AUDIO, DP_MAP_DATA_TEXT, DP_MAP_DATA_OAM, DP_MAP_DATA_SAVE, DP_MAP_COUNT };
// typed class <-> DP_DEST_* (0: neither)
static inline uint8_t dp_map_class_dest(int c) {
    static const uint8_t dest[DP_MAP_COUNT] = {
        [DP_MAP_DATA_VRAM] = DP_DEST_VRAM, [DP_MAP_DATA_OAM] = DP_DEST_OAM, [DP_MAP_DATA_CRAM] = DP_DEST_CRAM,
        [DP_MAP_DATA_MUSIC] = DP_DEST_MUSIC, [DP_MAP_DATA_SAMPLE] = DP_DEST_SAMPLE, [DP_MAP_DATA_SAVE] = DP_DEST_SRAM,
        [DP_MAP_DATA_AUDIO] = DP_DEST_AUDIO, [DP_MAP_DATA_TEXT] = DP_DEST_TEXT };
    return c >= 0 && c < DP_MAP_COUNT ? dest[c] : 0;
}
// the data of a map by what it is, one type per byte
enum { DP_DT_GRAPHICS, DP_DT_SPRITES, DP_DT_PALETTE, DP_DT_MUSIC, DP_DT_SAMPLES, DP_DT_AUDIO, DP_DT_TABLES, DP_DT_TEXT,
       DP_DT_SAVE, DP_DT_UNTYPED, DP_DT_COUNT };
const char *dp_data_type_name(int t);
int dp_data_type(int map_class);   // DP_DT_* of a DP_MAP_* class, -1 when it is not data
uint64_t dp_data_types_count(const uint64_t cls[DP_MAP_COUNT], uint64_t count[DP_DT_COUNT]);   // returns the data bytes
void dp_data_types_text(const uint64_t cls[DP_MAP_COUNT], DpBuf *out);
void dp_data_types_json(const uint64_t cls[DP_MAP_COUNT], DpBuf *out);   // {"graphics":{"bytes":..,"pct":..},...}
int dp_map_is_inferred(int c);     // deduced, not observed
typedef struct DpMapSummary {
    uint64_t total, known, unknown, code, data, pad, inferred, probable, probable_data;
    uint64_t cls[DP_MAP_COUNT];
    uint32_t pad_fringe_refused;  // filler runs a plausible pointer aims at: not inferred
} DpMapSummary;
// malloc'd per-byte class array (banks*0x4000), caller frees
uint8_t *dp_map_build(const DpResults *res, DpMapSummary *sum);
// sticky inferred classes persisted beside coverage.bin (a resumed run never loses an inferred byte)
// what each exploration method added, in % of the whole ROM: tas, random, fork, attract, static+inferred
const char *dp_map_class_name(int c);
enum { DP_MAP_KINDS = 4 };
extern const char *const dp_map_kind_name[DP_MAP_KINDS];
// per ROM byte, where a copy moved it: 0 none, 1 VRAM tiles, 2 VRAM map, 3 OAM, 4 WRAM (caller frees);
// count[q] = bytes of kind q + 1
uint8_t *dp_map_kinds(const DpResults *res, uint64_t count[DP_MAP_KINDS]);
int dp_map_is_code(int c);
int dp_map_is_data(int c);
void dp_map_apply_dest(uint8_t *classes, size_t n, const uint8_t *dest);   // typed-data classes from the DP_DEST_* map
void dp_map_summary_text(const DpMapSummary *s, DpBuf *out);
// the unclassified ranges (largest first), from a dp_map_build array
void dp_map_residual_text(const DpResults *res, const uint8_t *m, DpBuf *out);
// one unclassified range (rom coordinates: lo/hi inside the bank)
typedef struct DpResidualRange {
    uint16_t bank, lo, hi; // lo/hi inclusive, 0x0000..0x3FFF within the bank
    uint32_t len;
} DpResidualRange;
// every unclassified range of a dp_map_build array, up to cap of them;
// returns the total number of ranges (even beyond cap)
int dp_map_residual_list(const DpResults *res, const uint8_t *m, DpResidualRange *out, int cap);
// Neighboring classes are descriptive evidence, not a proven cause.
const char *dp_residual_mechanism(const uint8_t *m, const DpResidualRange *r);
// Class immediately before/after the range, or -1 at a bank boundary.
int dp_residual_neighbor(const uint8_t *m, const DpResidualRange *r, int after);
// per-mechanism rollup of the residual unknown (ranges, bytes, biggest)
void dp_residual_anatomy_text(const DpResults *res, const uint8_t *m, DpBuf *out);
// compact machine-readable profile of one run (rom identity, config echo,
// map summary, full residual list, every counter, tree and play facts):
// the aggregation input of a multi-ROM campaign
struct DpTree;
// rom_path feeds the legend's name fallback (the internal title comes first);
// cfg rides into the "deepeel_meta" tEXt chunk (version + settings + result)
// re-render the squares image from a saved .map text (no re-exploration):
// the text is embedded verbatim as "deepeel_map", meta rides in "deepeel_meta"
int dp_map_png_from_maptext(const char *text, size_t len, int banks, const char *title,
                            const char *meta, const char *path, const char *sysname,
                            const char *filename, unsigned rom_size);
// As above, retaining evidence and played heat from a previously saved PNG.
int dp_map_png_from_saved(const char *text, size_t len, int banks, const char *title,
                          const char *meta, const char *path, const char *sysname,
                          const char *filename, unsigned rom_size, const char *saved_png);
// Platform-neutral projection: classes and played heat are indexed by ROM byte.
int dp_map_png_from_evidence(const uint8_t *classes, size_t size, const uint32_t *played_exec,
                             const uint32_t *played_data, const uint32_t *sources,
                             const DpFirstLog *first, const char *title, const char *sysname,
                             const char *filename, const char *path);
// dpCv: lossless class vector (RLE) embedded in the map PNG; decode returns 1
// when the runs fill exactly n bytes
void dp_map_cv_encode(const uint8_t *m, size_t n, DpBuf *out);
int dp_map_cv_decode(const uint8_t *p, size_t len, uint8_t *m, size_t n);
int dp_map_cv_to_text(const uint8_t *cv, size_t len, int banks, DpBuf *out);
extern unsigned dp_map_png_budget; // pixel budget of the squares image (default 16 Mpx)

#endif
