// `desync audible A.dsy B.dsy`: do two captures SOUND the same?  For a build that does not promise the sample stream byte for byte
// (a native port timed by the game's own interrupts), judged on what is heard instead:
//   PCM     each channel, over windows of --window frames: AC level (RMS) and shape of the magnitude spectrum (phase ignored);
//   writes  each sound register, in order: the same values, each at most --frame-tol frames apart (desync event records).
// Every worst value is printed, passing or not, so that a tolerance can be chosen from what is measured.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "desync/desync.h"
#include "dsy4/reader.h"

enum { MAX_CH = 8, MAX_PORT = 1024 };
typedef struct { double *s; size_t n, cap; } Samples;
typedef struct { uint32_t frame, value; } Write;
typedef struct { Write *w; size_t n, cap; } Port;
typedef struct {
    Samples ch[MAX_CH];
    size_t *end; uint32_t frames, cap;   // samples per channel up to the end of each record
    uint32_t *frame;
    Port port[MAX_PORT];
} Side;

typedef struct { int type[16]; unsigned n, channels, bytes; } Layout;   // type: 0 pad, 1 u8, 2 s16
static int parse_layout(const char *text, Layout *l) {
    char buf[128]; snprintf(buf, sizeof buf, "%s", text);
    memset(l, 0, sizeof *l);
    for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) {
        const int type = !strcmp(t, "u8") ? 1 : !strcmp(t, "s16") ? 2 : !strcmp(t, "pad") ? 0 : -1;
        if (type < 0 || l->n == 16 || (type && l->channels == MAX_CH)) return 0;
        l->type[l->n++] = type; l->channels += type != 0; l->bytes += type == 2 ? 2 : 1;
    }
    return l->channels != 0;
}

static void *grow(void *p, size_t *cap, size_t need, size_t size) {
    if (need <= *cap) return p;
    size_t c = *cap ? *cap * 2 : 4096; while (c < need) c *= 2;
    p = realloc(p, c * size); if (!p) { fprintf(stderr, "desync audible: out of memory\n"); exit(2); }
    *cap = c; return p;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int load(const char *path, Side *s, const char *pcm, const Layout *l, const char *writes, unsigned write_kind,
                const uint8_t *wanted) {
    DsyReader r;
    if (!dsy_open(&r, path, 0)) return 0;
    const char *want[2] = { pcm, writes }; r.want = want; r.nwant = 2;
    DsyRec rec; int rc; size_t total = 0, frame_cap = 0, end_cap = 0; int heard = 0;
    while ((rc = dsy_next(&r, &rec)) == 1) {
        const DsyBlk *a = dsy_find(&rec, pcm), *e = dsy_find(&rec, writes);
        if (a) {
            heard = 1;
            for (uint32_t at = 0; at + l->bytes <= a->len; at += l->bytes, total++) {
                const uint8_t *p = a->d + at;
                for (unsigned i = 0, c = 0; i < l->n; i++) {
                    if (!l->type[i]) { p++; continue; }
                    Samples *ch = &s->ch[c++];
                    ch->s = grow(ch->s, &ch->cap, total + 1, sizeof *ch->s);
                    ch->s[total] = l->type[i] == 1 ? (double)*p : (double)(int16_t)(p[0] | p[1] << 8);
                    ch->n = total + 1; p += l->type[i] == 2 ? 2 : 1;
                }
            }
        }
        for (uint32_t at = 0; e && at + 16 <= e->len; at += 16) {
            const uint32_t kind = le32(e->d + at + 4) & 0xffff, arg = le32(e->d + at + 4) >> 16;
            if (kind != write_kind || arg >= MAX_PORT || !wanted[arg]) continue;
            Port *port = &s->port[arg];
            port->w = grow(port->w, &port->cap, port->n + 1, sizeof *port->w);
            port->w[port->n].frame = rec.frame; port->w[port->n++].value = le32(e->d + at + 12);
        }
        s->end = grow(s->end, &end_cap, s->frames + 1, sizeof *s->end);
        s->frame = grow(s->frame, &frame_cap, s->frames + 1, sizeof *s->frame);
        s->end[s->frames] = total; s->frame[s->frames++] = rec.frame;
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    if (rc < 0) return 0;
    if (!heard) { fprintf(stderr, "desync audible: %s has no domain \"%s\"\n", path, pcm); return 0; }
    return 1;
}

static double level(const double *x, size_t n, double *mean) {
    double m = 0, q = 0;
    for (size_t i = 0; i < n; i++) m += x[i];
    m /= (double)n;
    for (size_t i = 0; i < n; i++) q += (x[i] - m) * (x[i] - m);
    *mean = m; return sqrt(q / (double)n);
}

// Magnitude of bins 1..n/2 (Hann window, one Goertzel recurrence per bin).
static void spectrum(const double *x, size_t n, double mean, double *tmp, double *mag) {
    for (size_t i = 0; i < n; i++) tmp[i] = (x[i] - mean) * (0.5 - 0.5 * cos(2 * M_PI * (double)i / (double)n));
    for (size_t k = 1; k <= n / 2; k++) {
        const double c = 2 * cos(2 * M_PI * (double)k / (double)n);
        double s1 = 0, s2 = 0;
        for (size_t i = 0; i < n; i++) { const double v = tmp[i] + c * s1 - s2; s2 = s1; s1 = v; }
        const double p = s1 * s1 + s2 * s2 - c * s1 * s2;
        mag[k - 1] = p > 0 ? sqrt(p) : 0;
    }
}

int dp_desync_audible(int argc, char **argv) {
    const char *path[2] = { NULL, NULL }, *pcm = "audio", *layout_text = "s16,s16", *writes = "events", *ports = NULL;
    unsigned window = 4, write_kind = 4, frame_tol = 1; long list = -1; int show = 0; uint32_t from = 0; unsigned shift = 0;
    double level_tol = 0.15; const char *spectrum_min = "0.95"; int bad_args = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--pcm") && i + 1 < argc) pcm = argv[++i];
        else if (!strcmp(argv[i], "--layout") && i + 1 < argc) layout_text = argv[++i];
        else if (!strcmp(argv[i], "--window") && i + 1 < argc) window = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--level-tol") && i + 1 < argc) level_tol = atof(argv[++i]);
        else if (!strcmp(argv[i], "--spectrum-min") && i + 1 < argc) spectrum_min = argv[++i];
        else if (!strcmp(argv[i], "--writes") && i + 1 < argc) writes = argv[++i];
        else if (!strcmp(argv[i], "--write-kind") && i + 1 < argc) write_kind = (unsigned)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--ports") && i + 1 < argc) ports = argv[++i];
        else if (!strcmp(argv[i], "--list") && i + 1 < argc) list = (long)strtoul(argv[++i], NULL, 16);
        else if (!strcmp(argv[i], "--show")) show = 1;
        else if (!strcmp(argv[i], "--from") && i + 1 < argc) from = (uint32_t)strtoul(argv[++i], NULL, 0);
        else if (!strcmp(argv[i], "--frame-tol") && i + 1 < argc) frame_tol = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shift") && i + 1 < argc) shift = (unsigned)atoi(argv[++i]);
        else if (argv[i][0] != '-' && !path[0]) path[0] = argv[i];
        else if (argv[i][0] != '-' && !path[1]) path[1] = argv[i];
        else bad_args = 1;
    }
    Layout l;
    uint8_t wanted[MAX_PORT]; memset(wanted, !ports, sizeof wanted);
    for (const char *p = ports; p && *p;) {   // hexadecimal ranges: 4a-52,80-9e
        char *end; unsigned long first = strtoul(p, &end, 16), last = first;
        if (end == p) { bad_args = 1; break; }
        if (*end == '-') last = strtoul(end + 1, &end, 16);
        for (unsigned long k = first; k <= last && k < MAX_PORT; k++) wanted[k] = 1;
        p = *end == ',' ? end + 1 : end;
        if (*end && *end != ',') { bad_args = 1; break; }
    }
    if (bad_args || !path[1] || !window || !parse_layout(layout_text, &l)) {
        fprintf(stderr, "usage: desync audible A.dsy B.dsy [--pcm DOMAIN] [--layout u8,pad,s16] [--window FRAMES] [--level-tol RATIO]\n"
                        "       [--spectrum-min COSINE[,PER-CHANNEL...]] [--writes DOMAIN] [--write-kind N] [--ports HEX[-HEX],...] [--frame-tol N] [--list PORT]\n"
                        "       [--from FRAME (judge the PCM from there: a port boots in no time)] [--show (every window)]\n"
                        "       [--shift N (judge A's frame f against B's f+N: what a one-frame slip costs)]\n");
        return 2;
    }
    static Side side[2];
    for (int i = 0; i < 2; i++) if (!load(path[i], &side[i], pcm, &l, writes, write_kind, wanted)) return 2;
    if (shift && side[1].frames <= shift) { fprintf(stderr, "desync audible: --shift %u leaves B empty\n", shift); return 2; }
    const uint32_t frames = shift ? side[0].frames < side[1].frames - shift ? side[0].frames : side[1].frames - shift
                                  : side[0].frames < side[1].frames ? side[0].frames : side[1].frames;
    if (!frames) { fprintf(stderr, "desync audible: empty capture\n"); return 2; }
    if (list >= 0 && list < MAX_PORT) {   // one register's writes side by side, with the frame each landed in
        const Port *a = &side[0].port[list], *b = &side[1].port[list];
        for (size_t k = 0; k < a->n || k < b->n; k++) {
            printf("%5zu", k);
            if (k < a->n) printf("   A f%-6u %02X", a->w[k].frame, a->w[k].value); else printf("   %-12s", "");
            if (k < b->n) printf("   B f%-6u %02X", b->w[k].frame, b->w[k].value);
            putchar('\n');
        }
        return 0;
    }
    int failed = !shift && side[0].frames != side[1].frames;
    if (failed) printf("records: %u in A, %u in B\n", side[0].frames, side[1].frames);

    const char *next_min = spectrum_min;
    double shape_min = 0;
    for (unsigned c = 0, i = 0; c < l.channels; c++, i++) {
        while (!l.type[i]) i++;
        if (*next_min) {   // one value per channel, the last one for the rest
            char *end; shape_min = strtod(next_min, &end);
            next_min = *end == ',' ? end + 1 : end;
        }
        const double floor_level = l.type[i] == 1 ? 1.0 : 128.0;   // below this the channel is silence
        double worst_level = 0, worst_shape = 1, *tmp = NULL, *ma = NULL, *mb = NULL; size_t room = 0;
        uint32_t level_at = 0, shape_at = 0, heard = 0, length_bad = 0;
        for (uint32_t f = 0; f < frames; f += window) {
            const uint32_t g = f + window < frames ? f + window - 1 : frames - 1;
            const uint32_t fb = f + shift, gb = g + shift;   // B's side of the window
            if (side[0].frame[f] < from) continue;
            const size_t a0 = f ? side[0].end[f - 1] : 0, b0 = fb ? side[1].end[fb - 1] : 0;
            const size_t na = side[0].end[g] - a0, nb = side[1].end[gb] - b0, n = na < nb ? na : nb;
            if ((na > nb ? na - nb : nb - na) > 4 + n / 100) length_bad++;
            if (n < 16) continue;
            double mean_a, mean_b;
            const double *xa = side[0].ch[c].s + a0, *xb = side[1].ch[c].s + b0;
            const double va = level(xa, n, &mean_a), vb = level(xb, n, &mean_b);
            const double top = va > vb ? va : vb;
            if (top < floor_level) continue;
            heard++;
            const double d = fabs(va - vb) / top;
            if (d > worst_level) { worst_level = d; level_at = side[0].frame[f]; }
            if (n > room) {
                room = n;
                tmp = realloc(tmp, n * sizeof *tmp); ma = realloc(ma, n * sizeof *ma); mb = realloc(mb, n * sizeof *mb);
                if (!tmp || !ma || !mb) return 2;
            }
            spectrum(xa, n, mean_a, tmp, ma); spectrum(xb, n, mean_b, tmp, mb);
            double ab = 0, aa = 0, bb = 0;
            for (size_t k = 0; k < n / 2; k++) { ab += ma[k] * mb[k]; aa += ma[k] * ma[k]; bb += mb[k] * mb[k]; }
            const double shape = aa > 0 && bb > 0 ? ab / sqrt(aa * bb) : 0;
            if (shape < worst_shape) { worst_shape = shape; shape_at = side[0].frame[f]; }
            if (show) printf("  channel %u frame %-6u level A %.1f B %.1f (%.3f) spectrum %.4f\n", c, side[0].frame[f], va, vb, d, shape);
        }
        free(tmp); free(ma); free(mb);
        const int bad = worst_level > level_tol || worst_shape < shape_min || length_bad;
        failed |= bad;
        printf("channel %u: %u audible windows of %u frames; level differs at most %.3f (frame %u), spectrum at least %.4f (frame %u)",
               c, heard, window, worst_level, level_at, worst_shape, shape_at);
        if (length_bad) printf("; %u windows with another number of samples", length_bad);
        printf(bad ? "  OUT OF TOLERANCE\n" : "\n");
    }

    size_t compared = 0; unsigned used = 0; uint32_t worst_gap = 0;
    uint32_t first_frame = 0; unsigned first_port = MAX_PORT; size_t first_write = 0;
    const uint32_t last = side[0].frame[frames - 1];
    for (unsigned p = 0; p < MAX_PORT; p++) {
        const Port *a = &side[0].port[p], *b = &side[1].port[p];
        if (!a->n && !b->n) continue;
        used++;
        const size_t n = a->n < b->n ? a->n : b->n;
        size_t k = 0;
        for (; k < n; k++) {
            const uint32_t x = a->w[k].frame, y = b->w[k].frame, gap = x > y ? x - y : y - x;
            if (a->w[k].value != b->w[k].value || gap > frame_tol) break;
            if (gap > worst_gap) worst_gap = gap;
            compared++;
        }
        uint32_t frame;
        if (k < n) {
            frame = a->w[k].frame < b->w[k].frame ? a->w[k].frame : b->w[k].frame;
            printf("port %02X: write %zu is %02X at frame %u in A, %02X at frame %u in B  OUT OF TOLERANCE\n", p, k,
                   a->w[k].value, a->w[k].frame, b->w[k].value, b->w[k].frame);
        } else {
            const Port *longer = a->n > b->n ? a : b;
            if (longer->n == n) continue;
            frame = longer->w[n].frame;
            // A capture may end between two writes.
            if (frame >= last || last - frame <= frame_tol) continue;
            printf("port %02X: %zu writes in A, %zu in B, the first unmatched at frame %u  OUT OF TOLERANCE\n",
                   p, a->n, b->n, frame);
        }
        failed = 1;
        if (first_port == MAX_PORT || frame < first_frame) {
            first_frame = frame;
            first_port = p;
            first_write = k;
        }
    }
    if (first_port != MAX_PORT) {
        printf("earliest write mismatch: frame %u, port %02X, write %zu\n", first_frame, first_port, first_write);
        // Distinguish an early batch of identical writes from a changed value.
        const Port *a = &side[0].port[first_port], *b = &side[1].port[first_port];
        if (first_write < a->n && first_write < b->n &&
            a->w[first_write].value == b->w[first_write].value) {
            const uint32_t x = a->w[first_write].frame, y = b->w[first_write].frame;
            unsigned group = 0;
            for (unsigned p = 0; p < MAX_PORT; p++) {
                const Port *u = &side[0].port[p], *v = &side[1].port[p];
                const size_t n = u->n < v->n ? u->n : v->n;
                for (size_t i = 0; i < n; i++) {
                    if (u->w[i].frame > x || v->w[i].frame > y) break;
                    if (u->w[i].frame == x && v->w[i].frame == y && u->w[i].value == v->w[i].value) {
                        group++;
                        break;
                    }
                }
            }
            printf("timing: B is %u frame(s) %s (A %u, B %u), same value at the same write index on %u port(s)\n",
                   x > y ? x - y : y - x, x > y ? "early" : "late", x, y, group);
        }
    }
    printf("writes: %zu matched on %u ports, at most %u frame(s) apart\n", compared, used, worst_gap);
    printf("audible: %s\n", failed ? "DIFFERENT" : "same within tolerance");
    return failed;
}
