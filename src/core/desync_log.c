// deepeel desync log A.dsy B.dsy [--domain NAME] [--entry N] [--header N] [--context K] [--ignore-word W]...
// Compares an ORDERED EVENT LOG exported as a DSY domain, independently of the frames the entries landed in.
// Convention (the machine's `domains`, the oracle's memory block): `header` bytes whose first u32 is the total number of
// entries ever logged, then a ring of entries of `entry` bytes, oldest first, newest last.  Each frame the reader
// extracts the entries logged since the previous frame; the two sequences are then aligned on their longest common run
// (a boot ROM or HLE stand-in may log a different prefix), or compared from an explicit starting point.
// The first mismatch on the chosen alignment is reported with its frame numbers.  Used for the Saturn CD block (`cdlog`: command words in, response words out).
#include "dsy_reader.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *e, *raw; uint32_t *frame; size_t n, cap; unsigned lost; } Seq;

static int load(const char *path, const char *domain, unsigned header, unsigned entry,
                int live, uint32_t first_frame, unsigned filter_byte, const uint8_t excluded_op[256], Seq *q) {
    DsyReader r = {0}; const char *want[1] = { domain };
    if (!dsy_open(&r, path, 0)) return 0;   // dsy_open clears the reader: the options come after it
    r.want = want; r.nwant = 1; r.allow_empty = 1; r.in_progress = live; r.check_order = 1;
    DsyRec rec; uint32_t prev = 0; int seen = 0, status;
    while ((status = dsy_next(&r, &rec)) == 1) {
        const DsyBlk *b = dsy_find(&rec, domain);
        if (b && b->len >= header + entry) {
            uint32_t total = b->d[0] | b->d[1] << 8 | b->d[2] << 16 | (uint32_t)b->d[3] << 24;
            unsigned ring = (b->len - header) / entry;
            if (rec.frame < first_frame) {
                prev = total;
                seen = 1;
                dsy_rec_free(&rec);
                continue;
            }
            if (!seen) { prev = total > ring ? total - ring : 0; seen = 1; if (total > ring) q->lost = total - ring; }
            if (getenv("DP_LOG_DEBUG")) fprintf(stderr, "f%u total %u prev %u\n", rec.frame, total, prev);
            uint32_t fresh = total - prev;
            if (fresh > ring) { q->lost += fresh - ring; fresh = ring; }
            for (uint32_t k = 0; k < fresh; k++) {
                const uint8_t *event = b->d + header + (ring - fresh + k) * entry;
                if (excluded_op[event[filter_byte]]) continue;
                if (q->n == q->cap) { q->cap = q->cap ? q->cap * 2 : 256; q->e = realloc(q->e, q->cap * entry); q->frame = realloc(q->frame, q->cap * sizeof *q->frame); }
                memcpy(q->e + q->n * entry, event, entry);
                q->frame[q->n++] = rec.frame;
            }
            prev = total;
        }
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    if (status < 0) return 0;
    if (!seen) fprintf(stderr, "%s: no complete %s log domain\n", path, domain);
    return seen;
}

static unsigned cd_word(const uint8_t *event, unsigned word) {
    return event[2 * word] | event[2 * word + 1] << 8;
}

static void show_cd(const uint8_t *event) {
    const unsigned cr1 = cd_word(event, 0), cr2 = cd_word(event, 1);
    const unsigned cr3 = cd_word(event, 2), cr4 = cd_word(event, 3);
    const unsigned response = cd_word(event, 4);
    const unsigned start = (cr1 & 0xff) << 16 | cr2;
    const unsigned end = (cr3 & 0xff) << 16 | cr4;
    const unsigned selector = cr3 >> 8;
    switch (cr1 >> 8) {
    case 0x10:
        printf(" | Play Disc");
        if (start != 0xffffff && (start & 0x800000)) {
            const unsigned fad = start & 0x7fffff;
            printf(" FAD=0x%06x", fad);
            if (fad >= 150) printf(" LBA=%u", fad - 150);
        } else printf(" start-code=0x%06x", start);
        if (start != 0xffffff && end != 0xffffff && (start & end & 0x800000))
            printf(" sectors=%u", end & 0x7fffff);
        else printf(" end-code=0x%06x", end);
        break;
    case 0x11:
        if (start == 0xffffff) printf(" | Pause Disc");
        else if (!start) printf(" | Stop Disc");
        else if (start & 0x800000) printf(" | Seek Disc FAD=0x%06x", start & 0x7fffff);
        else printf(" | Seek Disc target-code=0x%06x", start);
        break;
    case 0x30:
        printf(" | Set CD Device Connection filter=%u", selector);
        break;
    case 0x40:
        printf(" | Set Filter Range filter=%u FAD=0x%06x sectors=%u", selector, start, end);
        break;
    case 0x42:
        printf(" | Set Filter Subheader filter=%u file=%u channel=%u submode=0x%02x mask=0x%02x coding=0x%02x mask=0x%02x",
               selector, cr3 & 255, cr1 & 255, cr4 >> 8, cr2 >> 8, cr4 & 255, cr2 & 255);
        break;
    case 0x44:
        printf(" | Set Filter Mode filter=%u mode=0x%02x", selector, cr1 & 255);
        break;
    case 0x46:
        printf(" | Set Filter Connection filter=%u", selector);
        if (cr1 & 1) printf(" match-partition=%u", cr2 >> 8);
        if (cr1 & 2) printf(" miss-filter=%u", cr2 & 255);
        break;
    case 0x48:
        printf(" | Reset Selector flags=0x%02x selector=%u", cr1 & 0xff, selector);
        break;
    case 0x51:
        printf(" | Get Sector Number selector=%u", selector);
        if (!(response & 0x8000)) printf(" buffered=%u", cd_word(event, 7));
        break;
    case 0x54:
        printf(" | Get Sector Info selector=%u offset=%u", selector, cr2);
        if (!(response & 0x8000))
            printf(" reply-FAD=0x%06x", (response & 0xff) << 16 | cd_word(event, 5));
        break;
    case 0x61: case 0x62: case 0x63:
        printf(" | %s selector=%u offset=%u", cr1 >> 8 == 0x62 ? "Delete Sector Data" :
               cr1 >> 8 == 0x63 ? "Get and Delete Sector Data" : "Get Sector Data", selector, cr2);
        if (cr4 == 0xffff) printf(" sectors=all");
        else printf(" sectors=%u", cr4);
        if (cr1 >> 8 != 0x62 && (response & 0xc000) == 0x4000)
            printf(" DTREQ drive-FAD=0x%06x", (cd_word(event, 6) & 0xff) << 16 | cd_word(event, 7));
        break;
    case 0x74:
        printf(" | Read File id=%u sector-offset=%u filter=%u", end, start, selector);
        break;
    }
}

static void show(const char *tag, const Seq *q, size_t i, unsigned entry, const uint8_t *other, int decode_cd) {
    if (i >= q->n) { printf("    %s #%zu: (none)\n", tag, i); return; }
    printf("    %s #%zu f%u:", tag, i, q->frame[i]);
    const uint8_t *bytes = (q->raw ? q->raw : q->e) + i * entry;
    for (unsigned w = 0; w + 1 < entry; w += 2) {
        if (w == entry / 2) printf("  ->");
        printf(" %04x%s", bytes[w] | bytes[w + 1] << 8, other && memcmp(q->e + i * entry + w, other + w, 2) ? "*" : "");
    }
    if (decode_cd) show_cd(bytes);
    printf("\n");
}

static void show_frame_gap(const Seq *a, size_t i, const Seq *b, size_t j) {
    if (!i || !j || i >= a->n || j >= b->n) return;
    uint32_t gap_a = a->frame[i] - a->frame[i - 1];
    uint32_t gap_b = b->frame[j] - b->frame[j - 1];
    if (gap_a != gap_b)
        printf("      Frames since previous entry: A +%u, B +%u\n", gap_a, gap_b);
}

// --mask-op HH=w,w: the 16-bit words w (0-7: command CR1..CR4, response CR1..CR4) of the entries whose command opcode is HH are
// ignored (zeroed in both logs): a field that depends on the INPUT (disc size, ...) rather than on the behaviour under test.
typedef struct { unsigned op, words; } Mask;
static void apply_mask(Seq *q, unsigned entry, const Mask *m, int nm) {
    for (size_t i = 0; i < q->n; i++) for (int k = 0; k < nm; k++) {
        uint8_t *e = q->e + i * entry;
        if (e[1] != m[k].op) continue;
        for (unsigned w = 0; w < 8 && w * 2 + 1 < entry; w++) if (m[k].words >> w & 1) e[w * 2] = e[w * 2 + 1] = 0;
    }
}

int dp_desync_log(int argc, char **argv) {
    const char *a = NULL, *b = NULL, *domain = "cdlog"; unsigned entry = 16, header = 16, ctx = 4, list = 0; Mask mask[16]; int nm = 0; unsigned ign = 0;
    int live_a = 0, live_b = 0, frame_alignment = 0, prefix = 0, decode_cd = 0;
    uint32_t first_a = 0, first_b = 0;
    unsigned report_word = 0;
    int report = 0;
    uint8_t skip_op[256] = {0}, only_op[256] = {0};
    int only = 0;
    unsigned filter_byte = 1;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--domain") && i + 1 < argc) domain = argv[++i];
        else if (!strcmp(argv[i], "--entry") && i + 1 < argc) entry = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--header") && i + 1 < argc) header = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--mask-op") && i + 1 < argc && nm < 16) {
            char *eq; mask[nm].op = (unsigned)strtoul(argv[++i], &eq, 16); mask[nm].words = 0;
            while (*eq == '=' || *eq == ',') mask[nm].words |= 1u << (strtoul(eq + 1, &eq, 10) & 7);
            nm++;
        }
        else if (!strcmp(argv[i], "--ignore-word") && i + 1 < argc) ign |= 1u << (atoi(argv[++i]) & 31);
        else if ((!strcmp(argv[i], "--skip-op") || !strcmp(argv[i], "--only-op")) && i + 1 < argc) {
            const char *option = argv[i];
            const char *arg = argv[++i];
            char *end;
            const unsigned long op = strtoul(arg, &end, 16);
            if (end == arg || *end || *arg == '-' || op > 255) {
                fprintf(stderr, "desync log: invalid %s %s\n", option, arg);
                return 2;
            }
            if (!strcmp(option, "--only-op")) {
                only = 1;
                only_op[op] = 1;
            } else skip_op[op] = 1;
        }
        else if (!strcmp(argv[i], "--filter-byte") && i + 1 < argc) {
            const char *arg = argv[++i];
            char *end;
            const unsigned long byte = strtoul(arg, &end, 10);
            if (end == arg || *end || *arg == '-' || byte >= UINT32_MAX) {
                fprintf(stderr, "desync log: invalid --filter-byte %s\n", arg);
                return 2;
            }
            filter_byte = (unsigned)byte;
        }
        else if (!strcmp(argv[i], "--report-word") && i + 1 < argc) {
            const char *arg = argv[++i];
            char *end;
            const unsigned long word = strtoul(arg, &end, 10);
            if (end == arg || *end || *arg == '-' || word >= 32) {
                fprintf(stderr, "desync log: invalid --report-word %s\n", arg);
                return 2;
            }
            report_word = (unsigned)word;
            report = 1;
        }
        else if (!strcmp(argv[i], "--live-a")) live_a = 1;
        else if (!strcmp(argv[i], "--live-b")) live_b = 1;
        else if (!strcmp(argv[i], "--saturn-cd")) decode_cd = 1;
        else if (!strcmp(argv[i], "--prefix")) prefix = 1;
        else if (!strcmp(argv[i], "--frame-alignment")) frame_alignment = 1;
        else if ((!strcmp(argv[i], "--from-a") || !strcmp(argv[i], "--from-b")) && i + 1 < argc) {
            const char *option = argv[i];
            const char *arg = argv[++i];
            char *end;
            const unsigned long long frame = strtoull(arg, &end, 10);
            if (end == arg || *end || *arg == '-' || !frame || frame > UINT32_MAX) {
                fprintf(stderr, "desync log: invalid %s frame %s\n", option, arg);
                return 2;
            }
            if (!strcmp(option, "--from-a")) first_a = (uint32_t)frame;
            else first_b = (uint32_t)frame;
        }
        else if (!strcmp(argv[i], "--list") && i + 1 < argc) list = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--context") && i + 1 < argc) ctx = (unsigned)atoi(argv[++i]);
        else if (argv[i][0] != '-' && !a) a = argv[i];
        else if (argv[i][0] != '-' && !b) b = argv[i];
        else { fprintf(stderr, "desync log: unexpected argument %s\n", argv[i]); return 2; }
    }
    if (!a || !b || entry < 2 || filter_byte >= entry || header < 4 || header > UINT32_MAX - entry || (report && (2 * report_word + 1 >= entry || list))) { fprintf(stderr, "usage: deepeel desync log A.dsy B.dsy [--saturn-cd] [--domain cdlog] [--entry 16] [--header 16] [--context 4] [--live-a] [--live-b] [--frame-alignment] [--prefix] [--from-a FRAME] [--from-b FRAME] [--report-word W] [--skip-op HH] [--only-op HH] [--filter-byte N]\n"); return 2; }
    if (decode_cd && (strcmp(domain, "cdlog") || entry != 16 || header != 16 || filter_byte != 1)) {
        fprintf(stderr, "desync log: --saturn-cd requires the standard cdlog layout\n");
        return 2;
    }
    if (only) for (unsigned op = 0; op < 256; op++) skip_op[op] |= !only_op[op];
    Seq x = {0}, y = {0};
    if (!load(a, domain, header, entry, live_a, first_a, filter_byte, skip_op, &x) || !load(b, domain, header, entry, live_b, first_b, filter_byte, skip_op, &y)) return 2;
    if ((!list || decode_cd) && (ign || nm)) for (Seq *q = &x; q; q = q == &x ? &y : NULL) {
        if (!q->n) continue;
        q->raw = malloc(q->n * entry);
        if (!q->raw) { fprintf(stderr, "desync log: out of memory preserving event context\n"); return 2; }
        memcpy(q->raw, q->e, q->n * entry);
    }
    apply_mask(&x, entry, mask, nm); apply_mask(&y, entry, mask, nm);
    if (ign) for (Seq *q = &x; q; q = q == &x ? &y : NULL)   // --ignore-word W: 16-bit word W (entry byte 2W) is zeroed in both logs (clock, source numbering...)
        for (size_t i = 0; i < q->n; i++) for (unsigned w = 0; w < 32 && w * 2 + 1 < entry; w++) if (ign >> w & 1) q->e[i * entry + w * 2] = q->e[i * entry + w * 2 + 1] = 0;
    if (list) {   // --list N: print the first N entries of each log, no comparison
        if (x.lost || y.lost)
            fprintf(stderr, "%s: incomplete event history (A lost %u, B lost %u before filtering)\n",
                    domain, x.lost, y.lost);
        for (size_t k = 0; k < list; k++) show("A", &x, k, entry, NULL, decode_cd);
        for (size_t k = 0; k < list; k++) show("B", &y, k, entry, NULL, decode_cd);
        return 0;
    }
    printf("%s: A %zu entries (%u lost before the first frame), B %zu entries (%u lost)\n", domain, x.n, x.lost, y.n, y.lost);
    // longest common run over every alignment (the logs are short: a few thousand entries)
    size_t best = 0, bi = 0, bj = 0;
    if (prefix) {
        while (best < x.n && best < y.n && !memcmp(x.e + best * entry, y.e + best * entry, entry)) best++;
    } else for (size_t i = 0; i < x.n; i++) for (size_t j = 0; j < y.n; j++) {
        if (i && j && !memcmp(x.e + (i - 1) * entry, y.e + (j - 1) * entry, entry)) continue;   // not the start of a run
        size_t l = 0; while (i + l < x.n && j + l < y.n && !memcmp(x.e + (i + l) * entry, y.e + (j + l) * entry, entry)) l++;
        if (l > best) { best = l; bi = i; bj = j; }
    }
    if (!best && !prefix) { printf("no entry in common\n"); return 1; }
    if (prefix && best) printf("common prefix: %zu entries, A f%u = B f%u\n", best, x.frame[0], y.frame[0]);
    else if (prefix) printf("common prefix: 0 entries\n");
    else printf("longest common run: %zu entries, A #%zu (f%u) = B #%zu (f%u)\n", best, bi, x.frame[bi], bj, y.frame[bj]);
    if (frame_alignment && best) {
        const int64_t first = (int64_t)y.frame[bj] - x.frame[bi];
        int64_t min = first, max = first, last = first;
        for (size_t k = 0; k < best; k++) {
            last = (int64_t)y.frame[bj + k] - x.frame[bi + k];
            if (last < min) min = last;
            if (last > max) max = last;
        }
        printf("  End of run: A f%u = B f%u\n", x.frame[bi + best - 1], y.frame[bj + best - 1]);
        printf("  B - A: %+" PRId64 " to %+" PRId64 " frames (range %+" PRId64 " to %+" PRId64 ")\n",
               first, last, min, max);
    }
    if (report) {
        size_t first = best, last = best, count = 0;
        const uint8_t *raw_a = x.raw ? x.raw : x.e;
        const uint8_t *raw_b = y.raw ? y.raw : y.e;
        for (size_t k = 0; k < best; k++) {
            if (!memcmp(raw_a + (bi + k) * entry + 2 * report_word,
                        raw_b + (bj + k) * entry + 2 * report_word, 2)) continue;
            if (!count) first = k;
            last = k;
            count++;
        }
        printf("word %u differs in %zu/%zu aligned entries\n", report_word, count, best);
        if (count) {
            printf("  First aligned difference:\n");
            show("A", &x, bi + first, entry, NULL, decode_cd);
            show("B", &y, bj + first, entry, NULL, decode_cd);
            if (last != first) {
                printf("  Last aligned difference:\n");
                show("A", &x, bi + last, entry, NULL, decode_cd);
                show("B", &y, bj + last, entry, NULL, decode_cd);
            }
        }
    }
    size_t ea = bi + best, eb = bj + best;
    if (ea == x.n && eb == y.n) { printf("the logs agree to their end\n"); return 0; }
    const char *result = prefix ? "FIRST DIVERGENCE" : "DIVERGENCE after the run";
    if (ea == x.n || eb == y.n) result = ea == x.n ? "A ends before B" : "B ends before A";
    printf("%s: A #%zu, B #%zu\n", result, ea, eb);
    for (size_t k = best > ctx ? best - ctx : 0; k < best; k++) {
        show("A", &x, bi + k, entry, NULL, decode_cd);
        show("B", &y, bj + k, entry, NULL, decode_cd);
        if (frame_alignment && k) show_frame_gap(&x, bi + k, &y, bj + k);
    }
    for (unsigned k = 0; k < ctx; k++) {
        show("A", &x, ea + k, entry, ea + k < x.n && eb + k < y.n ? y.e + (eb + k) * entry : NULL, decode_cd);
        show("B", &y, eb + k, entry, ea + k < x.n && eb + k < y.n ? x.e + (ea + k) * entry : NULL, decode_cd);
        if (frame_alignment && !k && best) show_frame_gap(&x, ea, &y, eb);
    }
    return 1;
}
