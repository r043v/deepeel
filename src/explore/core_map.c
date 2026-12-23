// Generic, platform-independent map / summary output of the kernel (dp_core_explore).
// One class vector built from the kernel's per-ROM-byte flags feeds the shared squares PNG
// (dp_map_png_from_evidence), the text map and the JSON summary, on every ISA.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "core.h"
#include "core_internal.h"
#include "../report/report.h"

// DP_MAP_* class of one ROM byte (same precedence as the NES projection)
uint8_t *dp_core_map_build(const DpCoreResult *r) {
    if (!r || !r->flags || !r->rom_size) return NULL;
    uint8_t *m = malloc(r->rom_size);
    if (!m) return NULL;
    for (size_t i = 0; i < r->rom_size; i++) {
        uint8_t f = r->flags[i], c;
        if (f & DP_CORE_COPIED) c = DP_MAP_DATA_COPIED;
        else if (f & DP_CORE_NATURAL) c = DP_MAP_CODE_NAT;
        else if (f & DP_CORE_FORCED) c = DP_MAP_CODE_FORCED;
        else if (f & DP_CORE_STATIC) c = DP_MAP_CODE_STATIC;
        else if (f & (DP_CORE_DATA | DP_CORE_COMPRESSED)) c = DP_MAP_DATA_READ;   // an observed data read beats a provisional marking
        else if (r->prov && r->prov[i]) c = DP_MAP_PROB_CODE;   // untrusted-walk marking: probable, never proven
        else if (r->inferred && r->inferred[i]) c = r->inferred[i];
        else c = DP_MAP_UNKNOWN;
        m[i] = c;
    }
    return m;
}

// bytes per class once the known destinations have typed the data
void dp_core_typed_classes(const DpCoreResult *r, uint64_t cls[]) {
    memset(cls, 0, sizeof *cls * DP_MAP_COUNT);
    uint8_t *m = dp_core_map_build(r);
    if (!m) return;
    dp_map_apply_dest(m, r->rom_size, r->dest);
    for (size_t i = 0; i < r->rom_size; i++) cls[m[i] < DP_MAP_COUNT ? m[i] : 0]++;
    free(m);
}

// --map FILE: PNG when the name ends in .png, else the "map v1" digit text
int dp_core_write_map(const char *path, const char *id, const char *rom_name, const DpCoreResult *r) {
    if (!path || !path[0]) return 0;
    uint8_t *m = dp_core_map_build(r);
    if (!m) return -1;
    dp_map_apply_dest(m, r->rom_size, r->dest);   // typed data shows in the .png palette
    size_t pl = strlen(path);
    int ok;
    if (pl >= 4 && !strcmp(path + pl - 4, ".png")) {
        DpFirstLog fl; dp_first_init(&fl, (uint32_t)(r->rom_size < 0x400000 ? r->rom_size : 0x400000));
        for (size_t i = 0; i < r->rom_size && r->first_seen; i++) {
            if (!r->first_seen[i]) continue;
            uint32_t sf = r->src_flags ? r->src_flags[i] & 0xFFFFu : 0;
            uint32_t bit = sf ? (sf & (~sf + 1)) : DP_SRC_FORK_NATURAL;
            if (fl.n == fl.cap) {
                uint32_t nc = fl.cap ? fl.cap * 2 : 1024;
                DpFirstSeen *g = realloc(fl.e, sizeof *g * nc);
                if (!g) break;
                fl.e = g; fl.cap = nc;
            }
            if (fl.n < fl.max) fl.e[fl.n++] = (DpFirstSeen){ (uint32_t)i, bit, r->first_seen[i],
                r->first_actor && r->first_actor[i] ? r->first_actor[i] : 0 };   // P13/A9: the kernel's first-cover actor (play mode of the session that found it)
        }
        const char *base = rom_name ? strrchr(rom_name, '/') : NULL;
        base = base ? base + 1 : (rom_name ? rom_name : id);
        ok = dp_map_png_from_evidence(m, r->rom_size, r->hits, r->data_hits, r->src_flags, &fl, r->rom_title[0] ? r->rom_title : base, id, base, path);   // P13/A9: the kernel's execution hits ride as the heat (dpCh bit 5)
        dp_first_free(&fl);
    } else {
        FILE *f = fopen(path, "w");
        ok = f != NULL;
        if (f) {
            fprintf(f, "%s map v1\n", id);
            for (size_t i = 0; i < r->rom_size; i++) fputc('0' + m[i], f);
            fputc('\n', f);
            fclose(f);
        }
    }
    free(m);
    return ok ? 0 : -1;
}

// --romdata FILE: ROM data-read profile, one "page count" line per 256-byte page read (m0boy's
// romdata-*.prof, its --rom-profile input): it weights flash residency/streaming by real reads
int dp_core_write_romdata(const char *path, const DpCoreResult *r) {
    if (!path || !path[0]) return 0;
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    for (size_t p = 0; r->page_reads && p < (r->rom_size + 255) >> 8; p++)
        if (r->page_reads[p]) fprintf(f, "%zx %u\n", p, r->page_reads[p]);
    return fclose(f) ? -1 : 0;
}

// --evidence FILE: the map keeps one class per byte; this keeps every proof, as runs of equal bytes
int dp_core_write_evidence(const char *path, const char *id, const DpCoreResult *r) {
    if (!path || !path[0]) return 0;
    if (!r->flags) return -1;
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "# deepeel %s evidence v1: start end(inclusive) flags(DP_CORE_*) sources(DP_SRC_*) probable inferred-class destination(DP_DEST_*)\n", id);
    size_t start = 0;
    uint32_t flags = 0, src = 0, prov = 0, inf = 0, dest = 0;
    for (size_t i = 0; i <= r->rom_size; i++) {
        uint32_t nf = 0, ns = 0, np = 0, ni = 0, nd = 0;
        if (i < r->rom_size) {
            nf = r->flags[i];
            ns = r->src_flags ? r->src_flags[i] & 0xFFFFu : 0;
            np = r->prov && r->prov[i];
            ni = r->inferred ? r->inferred[i] : 0;
            nd = r->dest ? r->dest[i] : 0;
        }
        if (i && i < r->rom_size && nf == flags && ns == src && np == prov && ni == inf && nd == dest) continue;
        if (i && (flags | src | prov | inf | dest))
            fprintf(f, "%zx %zx %02x %04x %u %u %u\n", start, i - 1, flags, src, prov, inf, dest);
        start = i; flags = nf; src = ns; prov = np; inf = ni; dest = nd;
    }
    return fclose(f) ? -1 : 0;
}

// --summary FILE: compact JSON, same shape as the NES summary
int dp_core_write_summary(const char *path, const char *id, const DpCoreResult *r) {
    if (!path || !path[0]) return 0;
    uint8_t *m = dp_core_map_build(r);
    if (!m) return -1;
    uint64_t cls[DP_MAP_COUNT] = { 0 };
    for (size_t i = 0; i < r->rom_size; i++) cls[m[i] < DP_MAP_COUNT ? m[i] : 0]++;
    uint64_t swept_only = 0;   // read only by whole-ROM sweeps (checksum): counted unknown, reported apart
    for (size_t i = 0; i < r->rom_size && r->src_flags; i++) swept_only += m[i] == DP_MAP_UNKNOWN && (r->src_flags[i] & SRC_SWEEP);
    FILE *f = fopen(path, "w");
    if (!f) { free(m); return -1; }
    #define U(x) ((unsigned long long)(x))
    fprintf(f, "{\"deepeel\":\"%s\",\"platform\":\"%s\",\"engine\":\"kernel\",\"rom_size\":%zu,\"classes\":{",
            DEEPEEL_VERSION, id, r->rom_size);
    for (int k = 0; k < DP_MAP_COUNT; k++)
        fprintf(f, "%s\"%s\":%llu", k ? "," : "", k == DP_MAP_PAD ? "pad" : k == DP_MAP_INF_PAD ? "inferred-pad" : dp_map_class_name(k), U(cls[k]));
    DpBuf types;
    dp_buf_init(&types);
    uint64_t typed[DP_MAP_COUNT];
    dp_core_typed_classes(r, typed);
    dp_data_types_json(typed, &types);
    fprintf(f, "},\"data_types\":%.*s", (int)types.len, (const char *)types.p);
    dp_buf_free(&types);
    fprintf(f, ",\"swept_only\":%llu,\"known_pct\":%.3f,\"counters\":{\"steps\":%llu,\"paths\":%llu,\"forks\":%llu,"
               "\"saturation\":%llu,\"closure_roots\":%llu,\"closure_capped\":%llu,\"event_probes\":%llu,"
               "\"cells\":%llu,\"compressed_bytes\":%llu,\"copy_bytes\":%llu,\"seed_refused_cap\":%llu,\"cooperative_yields\":%llu,\"state_repeats\":%llu,\"exact_states\":%llu,\"deferred\":%llu,\"pending_dropped\":%llu}",
            U(swept_only), r->rom_size ? 100.0 * (double)(r->rom_size - cls[0]) / (double)r->rom_size : 0.0,
            U(r->steps), U(r->paths), U(r->forks), U(r->sat_total), U(r->closure_roots), U(r->closure_capped),
            U(r->event_probes), U(r->cells), U(r->compressed_bytes), U(r->copy_bytes), U(r->seed_refused_cap), U(r->cooperative_yields), U(r->state_repeats), U(r->exact_states), U(r->deferred), U(r->pending_dropped));
    // Physical ROM offsets are grouped in 16 KiB chunks solely for the common
    // residual format. These chunks do not imply the machine's bank mapping.
    size_t ranges = 0, emitted = 0;
    fprintf(f, ",\"map\":{\"residual_bytes\":%llu,\"residual\":[", U(cls[DP_MAP_UNKNOWN]));
    for (size_t i = 0; i < r->rom_size;) {
        if (m[i] != DP_MAP_UNKNOWN) { i++; continue; }
        size_t start = i, boundary = ((i / 0x4000) + 1) * 0x4000;
        if (boundary > r->rom_size) boundary = r->rom_size;
        while (i < boundary && m[i] == DP_MAP_UNKNOWN) i++;
        if (emitted < 16384) {
            const char *before = start % 0x4000 ? dp_map_class_name(m[start - 1]) : "bank-edge";
            const char *after = i < boundary ? dp_map_class_name(m[i]) : "bank-edge";
            fprintf(f, "%s{\"bank\":%zu,\"lo\":%zu,\"hi\":%zu,\"len\":%zu,\"before\":\"%s\",\"after\":\"%s\"}",
                    emitted ? "," : "", start / 0x4000, start % 0x4000,
                    (i - 1) % 0x4000, i - start, before, after);
            emitted++;
        }
        ranges++;
    }
    fprintf(f, "],\"residual_ranges\":%zu,\"residual_omitted\":%zu,\"coordinate_unit\":16384}",
            ranges, ranges - emitted);
    size_t starts = 0, starts_emitted = 0;
    fputs(",\"instruction_starts\":[", f);
    for (size_t i = 0; i < r->rom_size; i++) {
        uint8_t flags = r->flags[i] & (DP_CORE_START_NATURAL | DP_CORE_START_FORCED);
        if (!flags) continue;
        if (starts_emitted < 16384) {
            fprintf(f, "%s{\"index\":%zu,\"natural\":%s,\"forced\":%s}", starts_emitted ? "," : "", i,
                    (flags & DP_CORE_START_NATURAL) ? "true" : "false",
                    (flags & DP_CORE_START_FORCED) ? "true" : "false");
            starts_emitted++;
        }
        starts++;
    }
    fprintf(f, "],\"instruction_starts_total\":%zu,\"instruction_starts_omitted\":%zu}\n",
            starts, starts - starts_emitted);
    #undef U
    free(m);
    return fclose(f) == 0 ? 0 : -1;
}
