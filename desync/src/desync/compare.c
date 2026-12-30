#define _GNU_SOURCE
#include "desync/decode.h"
#include "dsy4/reader.h"
#include "dsy4/domain_map.h"
#include "dsy4/typemap.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
typedef DsyBlk Blk;
typedef DsyRec Rec;

#define ignored dp_dsy_ignored
#define rec_free dsy_rec_free
#define find dsy_find
// Per-block state of the two filters: `mask` hides a byte (--baseline: it differed at the first compared frame;
// --persist: it did not last), `run` counts the consecutive frames a byte has been different.
static struct Track { char name[24]; uint8_t *mask; uint16_t *run; uint32_t len; } g_trk[16];
static int g_ntrk;
static void track_free(void) { for (int i = 0; i < g_ntrk; i++) { free(g_trk[i].mask); free(g_trk[i].run); } g_ntrk = 0; }
static struct Track *track_find(const char *name) {
    for (int k = 0; k < g_ntrk; k++) if (!strcmp(g_trk[k].name, name)) return &g_trk[k];
    return NULL;
}
static struct Track *track_get(const Blk *a, const Blk *b) {
    struct Track *t = track_find(a->name);
    if (t || g_ntrk >= 16) return t;
    t = &g_trk[g_ntrk];
    t->len = a->len < b->len ? a->len : b->len;
    t->mask = calloc(t->len ? t->len : 1, 1);
    t->run = NULL;
    if (!t->mask) return NULL;
    snprintf(t->name, sizeof t->name, "%s", a->name);
    g_ntrk++;
    return t;
}
static void baseline_take(const Blk *a, const Blk *b) {
    struct Track *t = track_get(a, b);
    if (t) for (uint32_t i = 0; i < t->len; i++) t->mask[i] = a->d[i] != b->d[i];
}
int dp_dsy_ignored(const DpDsyOptions *o, const char *blk, uint32_t i) {
    const struct Track *t = track_find(blk);
    if (t && i < t->len && t->mask[i]) return 1;
    for (unsigned k = 0; k < o->nignore; k++) if (!strcmp(o->ignore[k].block, blk) && i >= o->ignore[k].lo && i <= o->ignore[k].hi) return 1;
    return 0;
}
// Count this frame; returns how many bytes of the block have now differed `o->persist` frames in a row.
// Equal 64-byte chunks only reset their counters: most of a megabyte block is equal on most frames.
static uint32_t persist_step(const DpDsyOptions *o, const Blk *a, const Blk *b) {
    struct Track *t = track_get(a, b);
    if (!t || (!t->run && !(t->run = calloc(t->len ? t->len : 1, sizeof *t->run)))) return 0;
    uint32_t held = 0;
    for (uint32_t lo = 0; lo < t->len; lo += 64) {
        const uint32_t n = t->len - lo < 64 ? t->len - lo : 64;
        if (!memcmp(a->d + lo, b->d + lo, n)) { memset(t->run + lo, 0, n * sizeof *t->run); continue; }
        for (uint32_t i = lo; i < lo + n; i++) {
            if (a->d[i] == b->d[i] || ignored(o, a->name, i)) t->run[i] = 0;
            else { if (t->run[i] < UINT16_MAX) ++t->run[i]; held += t->run[i] >= o->persist; }
        }
    }
    return held;
}
// Once a byte persisted, hide every other differing byte so the report lists the persistent ones only.
static void persist_mask(const DpDsyOptions *o) {
    for (int k = 0; k < g_ntrk; k++)
        if (g_trk[k].run) for (uint32_t i = 0; i < g_trk[k].len; i++) if (g_trk[k].run[i] < o->persist) g_trk[k].mask[i] = 1;
}
// --persist N --until F: when did each difference that is still alive at F appear? Oldest first, neighbours of equal age merged.
typedef struct { uint32_t since, at; int trk; } Onset;
static int onset_cmp(const void *pa, const void *pb) {
    const Onset *a = pa, *b = pb;
    if (a->since != b->since) return a->since < b->since ? -1 : 1;
    if (a->trk != b->trk) return a->trk - b->trk;
    return a->at < b->at ? -1 : a->at > b->at;
}
static void persist_onsets(FILE *out, const DpDsyOptions *o, uint32_t frame, uint32_t held, unsigned show) {
    Onset *v = malloc((held ? held : 1) * sizeof *v);
    if (!v) return;
    uint32_t n = 0;
    for (int k = 0; k < g_ntrk; k++)
        for (uint32_t i = 0; g_trk[k].run && i < g_trk[k].len; i++)
            if (n < held && g_trk[k].run[i] >= o->persist) v[n++] = (Onset){ frame - g_trk[k].run[i] + 1, i, k };
    qsort(v, n, sizeof *v, onset_cmp);
    fprintf(out, "persist: %u byte(s) differing at A frame %u for %u frames or more, oldest first\n", n, frame, o->persist);
    for (uint32_t i = 0, shown = 0; i < n && shown < show; shown++) {
        uint32_t j = i + 1;
        while (j < n && v[j].since == v[i].since && v[j].trk == v[i].trk && v[j].at - v[j - 1].at <= 16) j++;
        fprintf(out, "  since f%u  %-10s +%05x..+%05x  %u byte(s)\n", v[i].since, g_trk[v[i].trk].name, v[i].at, v[j - 1].at, j - i);
        i = j;
    }
    free(v);
}
static uint32_t block_diffs(const DpDsyOptions *o, const Blk *a, const Blk *b, uint32_t *first) {
    uint32_t n = 0, m = a->len < b->len ? a->len : b->len;
    if (!memcmp(a->d, b->d, m)) { *first = m; return a->len != b->len; }
    for (uint32_t i = 0; i < m; i++) if (a->d[i] != b->d[i] && !ignored(o, a->name, i)) { if (!n) *first = i; n++; }
    return n + (a->len != b->len);
}
static int skip_to(DsyReader *f, int n, Rec *r) { for (int i = 0; i < n; i++) { if (dsy_next(f, r) != 1) return 0; rec_free(r); } return 1; }
// reopen a stream and skip to the record index `skip` (used after --search adopts a new offset)
static int dsy_reseek(DsyReader *f, const char *path, const DpDsyOptions *o, int skip, Rec *r) {
    dsy_close(f);
    if (!dsy_open(f, path, 0)) return 0;
    f->want = o->domains;
    f->nwant = o->domain_count;
    f->in_progress = o->live_b;
    return skip_to(f, skip, r);
}

// --search: a B stream whose boot ran longer (a real BIOS against an HLE hand-off) drifts by whole frames. The
// candidates are compared on a sample (every 37th byte, the same offsets of every block) of the records, small
// enough to hold 2N+K of them; the exact comparison keeps running on the full blocks once the offset is adopted.
#define DRIFT_STRIDE 37
#define DRIFT_K 5          // frame pairs scored per candidate offset
#define DRIFT_TRIGGER 4096 // re-search when a compared frame differs by more than this many bytes
typedef struct { char name[24]; uint32_t n; uint8_t *d; } Sample;
static unsigned sample_build(const Rec *r, Sample *out, unsigned max) {
    unsigned k = 0;
    for (unsigned i = 0; i < r->n && k < max; i++) {
        uint32_t cnt = 0;
        for (uint32_t j = DRIFT_STRIDE / 2; j < r->b[i].len; j += DRIFT_STRIDE) cnt++;
        out[k].d = malloc(cnt ? cnt : 1);
        if (!out[k].d) break;
        snprintf(out[k].name, sizeof out[k].name, "%s", r->b[i].name);
        uint32_t t = 0;
        for (uint32_t j = DRIFT_STRIDE / 2; j < r->b[i].len; j += DRIFT_STRIDE) out[k].d[t++] = r->b[i].d[j];
        out[k].n = cnt;
        k++;
    }
    return k;
}
static void samples_free(Sample *s, unsigned n) { for (unsigned i = 0; i < n; i++) free(s[i].d); }
static uint32_t sample_diff(const Sample *a, unsigned na, const Sample *b, unsigned nb) {
    uint32_t tot = 0;
    for (unsigned i = 0; i < na; i++)
        for (unsigned j = 0; j < nb; j++) {
            if (strcmp(a[i].name, b[j].name)) continue;
            const uint32_t m = a[i].n < b[j].n ? a[i].n : b[j].n;
            for (uint32_t k = 0; k < m; k++) if (a[i].d[k] != b[j].d[k]) tot++;
            break;
        }
    return tot;
}
// score every candidate offset dcur-N..dcur+N of B against the K records of A starting at compared index n;
// returns the best absolute B offset (records are read by index: B record index = A record index + offset)
static int drift_search(const char *pa, const char *pb, const DpDsyOptions *o, unsigned n, int dcur, FILE *out, uint32_t *best_cost, uint32_t *cur_cost) {
    const int N = (int)o->search;
    const unsigned W = 2u * N + DRIFT_K, MAXB = 32;
    DsyReader fa = {0}, fb = {0};
    Rec r = {0};
    Sample (*A)[MAXB] = calloc(DRIFT_K, sizeof *A), (*B)[MAXB] = calloc(W, sizeof *B);
    unsigned *an = calloc(DRIFT_K, sizeof *an), *bn = calloc(W, sizeof *bn);
    int found = INT_MIN;
    if (!A || !B || !an || !bn) goto done;
    if (!dsy_open(&fa, pa, 0) || !dsy_open(&fb, pb, 0)) goto done;
    fa.want = fb.want = o->domains;
    fa.nwant = fb.nwant = o->domain_count;
    if (!skip_to(&fa, o->offset_a + n, &r)) goto done;
    for (unsigned k = 0; k < DRIFT_K; k++) {
        if (dsy_next(&fa, &r) != 1) goto done;
        an[k] = sample_build(&r, A[k], MAXB);
        rec_free(&r);
    }
    for (unsigned w = 0; w < W; w++) bn[w] = UINT32_MAX;
    if (!skip_to(&fb, o->offset_b + dcur - N + n, &r)) goto done;
    for (unsigned w = 0; w < W; w++) {
        if (dsy_next(&fb, &r) != 1) break;
        bn[w] = sample_build(&r, B[w], MAXB);
        rec_free(&r);
    }
    {   // candidate j pairs A frame k with B frame j + k; j = N is the current offset
        uint32_t best = UINT32_MAX, cur = UINT32_MAX;
        int bestj = N;
        for (int j = 0; j <= 2 * N; j++) {
            uint32_t cost = 0;
            for (unsigned k = 0; k < DRIFT_K; k++) {
                if (bn[j + k] == UINT32_MAX) { cost = UINT32_MAX; break; }
                cost += sample_diff(A[k], an[k], B[j + k], bn[j + k]);
            }
            if (cost == UINT32_MAX) continue;
            if (j == N) cur = cost;
            if (cost < best || (cost == best && abs(j - N) < abs(bestj - N))) { best = cost; bestj = j; }
        }
        if (cur != UINT32_MAX && best < cur) {
            *best_cost = best;
            *cur_cost = cur;
            found = o->offset_b + dcur - N + bestj;
            fprintf(out, "drift: at compared frame %u: B offset %d -> %d (sampled diff %u -> %u over %u frame(s))\n",
                    n, o->offset_b + dcur, found, cur, best, DRIFT_K);
        }
    }
done:
    for (unsigned k = 0; k < DRIFT_K; k++) samples_free(A[k], an[k]);
    for (unsigned w = 0; w < W; w++) samples_free(B[w], bn[w] == UINT32_MAX ? 0 : bn[w]);   // UINT32_MAX marks a B frame not read
    free(A); free(B); free(an); free(bn);
    rec_free(&r);
    dsy_close(&fa); dsy_close(&fb);
    return found;
}
static void ring_dump(const char *dir, char side, const Rec *r) {
    char p[1024];
    mkdir(dir, 0755);
    for (unsigned i = 0; i < r->n; i++) {
        snprintf(p, sizeof p, "%s/%c-f%06u-%s.bin", dir, side, r->frame, r->b[i].name);
        FILE *f = fopen(p, "wb");
        if (f) { fwrite(r->b[i].d, 1, r->b[i].len, f); fclose(f); }
    }
}

// the "events" block is 16-byte entries (clock, kind | arg << 16, pc, value): name the first pair that differs
static void decode_block(FILE *out, const DpDsyOptions *o, const Blk *a, const Blk *b) {
    const DpDsyDecoder *d;
    for (unsigned i = 0; (d = dp_dsy_decoder_at(i)); i++) if (d->block) d->block(out, o, a, b);
}
static void decode_record(FILE *out, const Rec *r, char side) {
    const DpDsyDecoder *d;
    for (unsigned i = 0; (d = dp_dsy_decoder_at(i)); i++) if (d->record) d->record(out, r, side);
}

static void explain_events(FILE *out, const Blk *a, const Blk *b) {
    static const char *kn[] = { "?", "irq", "dma", "bank", "reg" };
    unsigned na = a->len / 16, nb = b->len / 16, n = na < nb ? na : nb, i = 0;
    while (i < n && !memcmp(a->d + i * 16, b->d + i * 16, 16)) i++;
    if (i == n && na == nb) return;
    for (unsigned side = 0; side < 2; side++) {
        const Blk *x = side ? b : a; unsigned cnt = side ? nb : na;
        if (i >= cnt) { fprintf(out, "    event #%u: %c has none (%u event(s))\n", i, side ? 'B' : 'A', cnt); continue; }
        const uint8_t *q = x->d + i * 16; uint32_t v[4];
        for (unsigned k = 0; k < 4; k++) v[k] = q[k * 4] | q[k * 4 + 1] << 8 | q[k * 4 + 2] << 16 | (uint32_t)q[k * 4 + 3] << 24;
        unsigned kind = v[1] & 0xFFFF; 
        fprintf(out, "    event #%u %c: %s arg=%u clock=%u pc=%08x value=%08x\n", i, side ? 'B' : 'A', kind < 5 ? kn[kind] : "?", v[1] >> 16, v[0], v[2], v[3]);
    }
}

// "  (m68k_regs.pc+1)": the declared field holding a differing byte, from the capture's .map sidecar (domain_map.h)
static uint32_t counter_le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static const char *field_label(const DpDmNames *nm, const char *block, uint32_t off, const uint8_t *a, const uint8_t *b, uint32_t len, char *buf, size_t cap) {
    uint32_t fo = 0;
    char t[80];
    if (dp_types_label(dp_dm_names_types(nm), block, off, a, b, len, t, sizeof t)) { snprintf(buf, cap, "  (%s)", t); return buf; }   // typed contents: "TVMD.DISP 0->1"
    const char *f = dp_dm_names_at(nm, block, off, &fo);
    if (!f) return "";
    // A counter difference can span nonadjacent bytes. Report the full offset.
    if (strstr(f, "instructions") && fo <= len && len - fo >= 4 &&
        dp_dm_names_at(nm, block, fo + 3, NULL) == f &&
        (len - fo == 4 || dp_dm_names_at(nm, block, fo + 4, NULL) != f)) {
        uint32_t x = counter_le32(a + fo), y = counter_le32(b + fo);
        snprintf(buf, cap, "  (%s LE32 A=%u B=%u A-B=%lld)", f, x, y, (long long)x - y);
        return buf;
    }
    if (off > fo) snprintf(buf, cap, "  (%s+%u)", f, off - fo); else snprintf(buf, cap, "  (%s)", f);
    return buf;
}

/* A differing stack slot may be the only trace of a call still in
 * progress. Only report even return PCs following a direct BSR or JSR. */
static uint32_t be_long(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | p[2] << 8 | p[3];
}
/* A shared return address can explain different saved registers. For
 * MOVEM.L predecrement the high mask bit names the lowest stack slot. */
static void saved_registers(FILE *out, FILE *rom, const DpDsyOptions *o,
                            const Blk *a, const Blk *b, uint32_t k, uint32_t call,
                            uint32_t target, unsigned *limit) {
    uint8_t bytes[4];
    if (target > 0xffffff || (target & 1) || fseek(rom, target, SEEK_SET) ||
        fread(bytes, 1, 4, rom) != 4 || bytes[0] != 0x48 || bytes[1] != 0xe7) return;
    unsigned mask = bytes[2] * 256u + bytes[3], count = 0;
    for (unsigned bits = mask; bits; bits >>= 1) count += bits & 1;
    if (k < count * 4) return;
    uint32_t slot = k - count * 4;
    for (unsigned r = 0; r < 16 && *limit; ++r) {
        if (!(mask & (0x8000u >> r))) continue;
        uint32_t x = be_long(a->d + slot), y = be_long(b->d + slot);
        slot += 4;
        if (x == y) continue;
        unsigned i = slot - 4;
        while (i < slot && !ignored(o, a->name, i)) ++i;
        if (i != slot) continue;
        fprintf(out, "    possible M68K MOVEM.L %c%u +%04x: A=%08x B=%08x, call %06x -> %06x",
                r < 8 ? 'D' : 'A', r & 7, slot - 4, x, y, call, target);
        /* MOVEQ #step,Dn followed by ADD.W Dn,Dr immediately before the call. */
        if (r < 8 && call >= 4 && !fseek(rom, call - 4, SEEK_SET) &&
            fread(bytes, 1, 4, rom) == 4 && (bytes[0] & 0xf1) == 0x70 && bytes[1] &&
            bytes[2] == 0xd0 + 2 * r && bytes[3] == 0x40 + ((bytes[0] >> 1) & 7)) {
            int step = (int8_t)bytes[1], delta = (int16_t)(x - y);
            if (delta && !(delta % step))
                fprintf(out, ", ADD.W step=%d (A-B=%+d step%s modulo 65536)", step, delta / step, abs(delta / step) == 1 ? "" : "s");
        }
        fputc('\n', out);
        --*limit;
    }
}
static void return_sites(FILE *out, const DpDsyOptions *o, const Blk *a, const Blk *b, unsigned limit) {
    FILE *rom = fopen(o->m68k_rom, "rb");
    if (!rom) { fprintf(out, "  cannot open M68K ROM: %s\n", o->m68k_rom); return; }
    uint32_t len = a->len < b->len ? a->len : b->len;
    for (uint32_t k = 0; limit && len >= 4 && k <= len - 4; k += 2) {
        int shared = !memcmp(a->d + k, b->d + k, 4);
        uint32_t start = k > 64 ? k - 64 : 0;
        if (shared && !memcmp(a->d + start, b->d + start, k - start)) continue;
        unsigned j = 0;
        while (j < 4 && !ignored(o, a->name, k + j)) ++j;
        if (j != 4) continue;
        for (int side = 0; side < 2 && limit; ++side) {
            uint32_t pc = be_long((side ? b : a)->d + k);
            uint8_t op[6];
            if (pc < 6 || pc > 0xffffff || (pc & 1) || fseek(rom, pc - 6, SEEK_SET) ||
                fread(op, 1, 6, rom) != 6) continue;
            uint32_t target, size;
            if (op[0] == 0x4e && op[1] == 0xb9) { target = be_long(op + 2); size = 6; }
            else if (op[2] == 0x61 && !op[3]) { target = pc - 2 + (int16_t)(op[4] * 256 + op[5]); size = 4; }
            else if (op[4] == 0x61 && op[5]) { target = pc + (int8_t)op[5]; size = 2; }
            else continue;
            if (shared) {
                saved_registers(out, rom, o, a, b, k, pc - size, target, &limit);
                break;
            }
            fprintf(out, "    possible M68K return %c +%04x: %06x -> %06x, return %06x\n",
                    side ? 'B' : 'A', k, pc - size, target & 0xffffff, pc);
            --limit;
        }
    }
    fclose(rom);
}

int dp_dsy_compare(const char *pa, const char *pb, DpDsyOptions *o, FILE *out, uint32_t *compared) {
    if (dp_dsy_is_hash(pa) || dp_dsy_is_hash(pb)) return dp_dsh_compare(pa, pb, o, out, compared);
    DsyReader fa = {0}, fb = {0};
    if (!dsy_open(&fa, pa, 0) || !dsy_open(&fb, pb, 0)) {
        dsy_close(&fa); dsy_close(&fb);
        fprintf(out, "desync: cannot open %s / %s as DSY captures\n", pa, pb);
        return -1;
    }
    fa.want = fb.want = o->domains;
    fa.nwant = fb.nwant = o->domain_count;
    fb.in_progress = o->live_b;
    char mp[1100], lbl[96]; snprintf(mp, sizeof mp, "%s.map", pa);
    DpDmNames *names = dp_dm_names_load(mp);
    if (!names && fa.meta) names = dp_dm_names_parse(fa.meta);   // a DSY4 capture describes itself
    unsigned W = o->window ? o->window : 32, show = o->show ? o->show : 32;
    Rec tmp = {0};
    if (o->from) {
        const uint32_t bf = o->lag_b > 0 && o->from > (uint32_t)o->lag_b ? o->from - (uint32_t)o->lag_b : o->from;
        if (!dsy_goto(&fa, o->from) || !dsy_goto(&fb, bf)) {
            fprintf(out, "desync: capture ended before frame %u\n", o->from);
            dsy_close(&fa); dsy_close(&fb);
            return -1;
        }
    } else if (o->lag_b > 0 && !skip_to(&fa, o->lag_b, &tmp)) {
        fprintf(out, "desync: capture ended before the requested lag\n");
        dsy_close(&fa); dsy_close(&fb);
        return -1;
    }
    if (!skip_to(&fa, o->offset_a, &tmp) || !skip_to(&fb, o->offset_b, &tmp)) {
        fprintf(out, "desync: capture ended before the requested offset\n");
        dsy_close(&fa); dsy_close(&fb);
        return -1;
    }
    Rec *ra = calloc(W, sizeof *ra), *rb = calloc(W, sizeof *rb);
    uint32_t n = 0, tolerated = 0, t_max = 0, t_first = 0; int rc = 0;
    if (o->search) {   // the boot lengths differ (HLE vs real BIOS): find the offset before the first comparison
        uint32_t bc = 0, cc = 0;
        const int found = drift_search(pa, pb, o, 0, 0, out, &bc, &cc);
        if (found != INT_MIN) {
            o->offset_b = found;
            if (!dsy_reseek(&fb, pb, o, o->offset_b, &tmp)) {
                fprintf(out, "desync: capture ended at the searched offset %d\n", found);
                dsy_close(&fa); dsy_close(&fb); free(ra); free(rb);
                return -1;
            }
        }
    }
    unsigned identical_run = 0;
    for (;; n++) {
        Rec *a = &ra[n % W], *b = &rb[n % W];
        rec_free(a); rec_free(b);
        int sa = dsy_next(&fa, a);
        int sb = sa == 1 ? dsy_next(&fb, b) : 0;
        if (sa < 0 || sb < 0) { rc = -1; break; }
        if (!sa || !sb) break;
        for (int i = 0; i < o->domain_count; i++) {
            if ((find(a, o->domains[i]) && find(b, o->domains[i])) || o->soft_domains) continue;
            fprintf(out, "desync: domain %s missing from A frame %u or B frame %u\n",
                    o->domains[i], a->frame, b->frame);
            rc = -1;
            break;
        }
        if (rc < 0) break;
        if (!n && !o->domain_count) {
            unsigned shared = 0;
            for (unsigned i = 0; i < a->n; ++i) {
                if (find(b, a->b[i].name)) ++shared;
                else fprintf(out, "  block %-10s only in A\n", a->b[i].name);
            }
            for (unsigned i = 0; i < b->n; ++i)
                if (!find(a, b->b[i].name)) fprintf(out, "  block %-10s only in B\n", b->b[i].name);
            if (!shared && (a->n || b->n)) {
                fprintf(out, "desync: no common domains in A frame %u and B frame %u\n", a->frame, b->frame);
                rc = -1;
                break;
            }
        }
        uint32_t bad = 0, total = 0;
        if (o->baseline && !n) {
            for (unsigned i = 0; i < a->n; i++) { const Blk *y = find(b, a->b[i].name); if (y) baseline_take(&a->b[i], y); }
            fprintf(out, "baseline: the bytes that differ at the first compared frame (A f%u / B f%u) are ignored\n", a->frame, b->frame);
        }
        for (unsigned i = 0; i < a->n; i++) {
            const Blk *y = find(b, a->b[i].name);
            uint32_t first = 0;
            if (!y) continue;
            const uint32_t d = block_diffs(o, &a->b[i], y, &first);
            total += d;
            if (d) bad++;
        }
        if (o->search && total > DRIFT_TRIGGER && n) {   // the streams slipped: find the offset again and re-do this frame
            uint32_t bc = 0, cc = 0;
            const int found = drift_search(pa, pb, o, n, 0, out, &bc, &cc);
            if (found != INT_MIN) {
                o->offset_b = found;
                if (!dsy_reseek(&fb, pb, o, o->offset_b + n + 1, &tmp)) {
                    fprintf(out, "desync: capture ended at the searched offset %d\n", found);
                    rc = -1;
                    break;
                }
                rec_free(a); rec_free(b);
                n--;
                continue;
            }
        }
        for (unsigned i = 0; i < a->n; i++) {
            const Blk *y = find(b, a->b[i].name);
            uint32_t first = 0;
            if (y && block_diffs(o, &a->b[i], y, &first)) bad++;
        }
        if (o->persist) {
            uint32_t held = 0;
            for (unsigned i = 0; i < a->n; i++) { const Blk *y = find(b, a->b[i].name); if (y) held += persist_step(o, &a->b[i], y); }
            if (o->until) {
                if (a->frame < o->until) continue;
                persist_onsets(out, o, a->frame, held, show);
                total = held; rc = held != 0;
                break;
            }
            if (!held) continue;
            persist_mask(o);
            fprintf(out, "persist: %u byte(s) have differed for %u frames, since A frame %u\n", held, o->persist, a->frame - o->persist + 1);
            total = held;
        }
        if (!bad) {
            if (++identical_run == 8) {
                decode_record(out, a, 'A');
                decode_record(out, b, 'B');
            }
            continue;
        }
        identical_run = 0;
        if (o->tolerance && total <= o->tolerance) {   // transient: walked past, summarised at the end
            if (!tolerated++) t_first = n;
            if (total > t_max) t_max = total;
            continue;
        }
        decode_record(out, a, 'A');
        decode_record(out, b, 'B');
        rc = 1;
        fprintf(out, "DESYNC at compared frame %u (A frame %u, B frame %u)\n", n, a->frame, b->frame);
        for (unsigned i = 0; i < a->n; i++) {
            const Blk *y = find(b, a->b[i].name);
            if (!y) {
                if (n) fprintf(out, "  block %-10s only in A\n", a->b[i].name);
                continue;
            }
            uint32_t first = 0, d = block_diffs(o, &a->b[i], y, &first);
            if (!d) continue;
            fprintf(out, "  block %-10s %u byte(s) differ (len A %u, B %u), first at +%04x%s\n", a->b[i].name, d, a->b[i].len, y->len, first, field_label(names, a->b[i].name, first, a->b[i].d, y->d, a->b[i].len < y->len ? a->b[i].len : y->len, lbl, sizeof lbl));
            if (o->m68k_rom && !strcmp(a->b[i].name, "wram")) return_sites(out, o, &a->b[i], y, show);
            unsigned shown = 0;
            if (o->ranges && !strcmp(a->b[i].name, "image")) {   // the picture: differing pixels per scanline (320 px of 3 bytes)
                const uint32_t m = a->b[i].len < y->len ? a->b[i].len : y->len;
                for (uint32_t row = 0; row * 960 < m && shown < show; row++) {
                    uint32_t cnt = 0, fx = 0;
                    for (uint32_t x = 0; x < 320 && row * 960 + x * 3 + 2 < m; x++) {
                        const uint8_t *pa = a->b[i].d + row * 960 + x * 3, *pb = y->d + row * 960 + x * 3;
                        if (pa[0] != pb[0] || pa[1] != pb[1] || pa[2] != pb[2]) { if (!cnt) fx = x; cnt++; }
                    }
                    if (cnt) { fprintf(out, "    line %3u  %u px differ, first at x=%u\n", row, cnt, fx); shown++; }
                }
            } else
            if (o->ranges) {   // merged runs: [lo-hi] n bytes, first A/B values
                const uint32_t m = a->b[i].len < y->len ? a->b[i].len : y->len;
                for (uint32_t k = 0; k < m && shown < show;) {
                    if (a->b[i].d[k] == y->d[k] || ignored(o, a->b[i].name, k)) { k++; continue; }
                    uint32_t lo = k, hi = k, cnt = 0;
                    for (uint32_t j = k; j < m && j <= hi + 16; j++) if (a->b[i].d[j] != y->d[j] && !ignored(o, a->b[i].name, j)) { hi = j; cnt++; }
                    fprintf(out, "    +%05x..+%05x  %u byte(s)  first A=%02x B=%02x%s\n", lo, hi, cnt, a->b[i].d[lo], y->d[lo], field_label(names, a->b[i].name, lo, a->b[i].d, y->d, m, lbl, sizeof lbl));
                    shown++; k = hi + 1;
                }
            } else
            for (uint32_t k = 0; k < a->b[i].len && k < y->len && shown < show; k++)
                if (a->b[i].d[k] != y->d[k] && !ignored(o, a->b[i].name, k)) { fprintf(out, "    +%04x  A=%02x  B=%02x%s\n", k, a->b[i].d[k], y->d[k], field_label(names, a->b[i].name, k, a->b[i].d, y->d, a->b[i].len < y->len ? a->b[i].len : y->len, lbl, sizeof lbl)); shown++; }
            if (!strcmp(a->b[i].name, "events")) explain_events(out, &a->b[i], y);
            decode_block(out, o, &a->b[i], y);
        }
        if (n) for (unsigned i = 0; i < b->n; i++)
            if (!find(a, b->b[i].name)) fprintf(out, "  block %-10s only in B\n", b->b[i].name);
        // history: the window's earlier frames, oldest first, with the per-block difference count (all ignored bytes excluded)
        unsigned have = n + 1 < W ? n + 1 : W;
        fprintf(out, "  window (%u frames kept%s):\n", have, o->ring_dir ? ", dumped" : "");
        for (unsigned k = have; k-- > 0;) {
            Rec *wa = &ra[(n - k) % W], *wb = &rb[(n - k) % W];
            fprintf(out, "    A f%u / B f%u:", wa->frame, wb->frame);
            for (unsigned i = 0; i < wa->n; i++) {
                const Blk *y = find(wb, wa->b[i].name); uint32_t first = 0;
                fprintf(out, " %s=%u", wa->b[i].name, y ? block_diffs(o, &wa->b[i], y, &first) : 0);
            }
            fputc('\n', out);
            if (o->ring_dir) { ring_dump(o->ring_dir, 'A', wa); ring_dump(o->ring_dir, 'B', wb); }
        }
        break;
    }
    if (!rc && tolerated) fprintf(out, "tolerated %u frame(s) within %u byte(s), first at compared frame %u\n", tolerated, t_max, t_first);
    if (!rc) fprintf(out, "identical over %u frame(s)\n", n);
    track_free();
    if (compared) *compared = n;
    for (unsigned i = 0; i < W; i++) { rec_free(&ra[i]); rec_free(&rb[i]); }
    free(ra); free(rb); dsy_close(&fa); dsy_close(&fb); dp_dm_names_free(names);
    return rc;
}

typedef struct {
    const char *status;
    char domain[24];
    uint32_t matched, frame_a, frame_b, offset;
    uint8_t value_a, value_b;
    int code;
    uint32_t diff_bytes;                 // differing bytes of the first diverging frame (selected domains, ignored ranges excluded)
    char domains[8][24]; int ndomains;   // the domains that differ in that frame
    const char *persistence;             // with sustain: "sustained" | "transient" | "unresolved"
    uint32_t healed_frame;               // transient: the first frame that matches again
    uint32_t sus_frame, sus_offset;      // transient first difference: where the first sustained one starts (0: none found)
    char sus_domain[24]; uint8_t sus_a, sus_b;
    char note[256];                      // platform landmark decoding of the diverging frame ("" when none)
} DsyResult;

static int selected_domain(const char *name, int count, char **domains) {
    if (!count) return 1;
    for (int i = 0; i < count; i++)
        if (!strcmp(name, domains[i])) return 1;
    return 0;
}

// Linear scan for the first run of `sustain` consecutive differing frames (a transient first difference hides it).
static void find_sustained(const char *pa, const char *pb, int domain_count, char **domains, const DpDsyOptions *options, int sustain, DsyResult *r) {
    DsyReader fa = {0}, fb = {0}; Rec a = {0}, b = {0};
    if (!dsy_open(&fa, pa, 1) || !dsy_open(&fb, pb, 1)) goto out;
    fa.quiet = fb.quiet = 1;
    int run = 0; uint32_t start = 0, off = 0; char dom[24] = ""; uint8_t va = 0, vb = 0;
    while (dsy_next(&fa, &a) == 1 && dsy_next(&fb, &b) == 1) {
        int any = 0; uint32_t foff = 0; const char *fdom = NULL; uint8_t fva = 0, fvb = 0;
        for (unsigned i = 0; i < a.n; i++) {
            const Blk *x = &a.b[i], *y = find(&b, x->name); uint32_t first = 0;
            if (!y || x->len != y->len || !selected_domain(x->name, domain_count, domains) || !block_diffs(options, x, y, &first)) continue;
            if (!any) { any = 1; foff = first; fdom = x->name; fva = x->d[first]; fvb = y->d[first]; }
        }
        if (any) {
            if (!run++) { start = a.frame; off = foff; snprintf(dom, sizeof dom, "%s", fdom); va = fva; vb = fvb; }
            if (run >= sustain) { r->sus_frame = start; r->sus_offset = off; strcpy(r->sus_domain, dom); r->sus_a = va; r->sus_b = vb; break; }
        } else run = 0;
        rec_free(&a); rec_free(&b);
    }
out:
    rec_free(&a); rec_free(&b); dsy_close(&fa); dsy_close(&fb);
}

static DsyResult inspect_pair(const char *pa, const char *pb, int domain_count, char **domains, int sampled, const DpDsyOptions *options, int sustain, const char *platform) {
    DsyReader fa = {0}, fb = {0};
    DsyResult r = {.status = "invalid_stream", .code = 2};
    Rec a = {0}, b = {0};
    uint32_t last = 0;
    if (!dsy_open(&fa, pa, 1) || !dsy_open(&fb, pb, 1)) goto done;
    fa.quiet = fb.quiet = 1;

    for (;;) {
        int sa = dsy_next(&fa, &a), sb = dsy_next(&fb, &b);
        r.frame_a = sa == 1 ? a.frame : 0;
        r.frame_b = sb == 1 ? b.frame : 0;
        if (sa < 0 || sb < 0) break;
        if (!sa && !sb) {
            r.status = r.matched ? "match" : "empty_stream";
            r.code = r.matched ? 0 : 2;
            break;
        }
        if ((sa && a.frame <= last) || (sb && b.frame <= last)) break;
        if (!sa || !sb || a.frame != b.frame || (last && !sampled && a.frame != last + 1)) {
            r.status = "unaligned";
            r.code = 2;
            break;
        }
        if (!a.n || !b.n) {
            r.status = "no_domains";
            break;
        }
        for (int i = 0; i < domain_count; i++) {
            if (!find(&a, domains[i]) || !find(&b, domains[i])) {
                r.status = find(&a, domains[i]) ? "domain_missing_in_b" : "domain_missing_in_a";
                snprintf(r.domain, sizeof r.domain, "%s", domains[i]);
                goto done;
            }
        }
        for (unsigned i = 0; i < a.n; i++) {
            const Blk *x = &a.b[i], *y = find(&b, x->name);
            if (!selected_domain(x->name, domain_count, domains)) continue;
            if (!y || x->len != y->len) {
                r.status = y ? "domain_size_mismatch" : "domain_missing_in_b";
                strcpy(r.domain, x->name);
                goto done;
            }
        }
        for (unsigned i = 0; i < b.n; i++) {
            if (!domain_count && !find(&a, b.b[i].name)) {
                r.status = "domain_missing_in_a";
                strcpy(r.domain, b.b[i].name);
                goto done;
            }
        }
        for (unsigned i = 0; i < a.n; i++) {
            const Blk *x = &a.b[i], *y = find(&b, x->name);
            uint32_t first = 0, d;
            if (!selected_domain(x->name, domain_count, domains) || !(d = block_diffs(options, x, y, &first))) continue;
            if (r.code != 1) {
                r.offset = first; r.value_a = x->d[first]; r.value_b = y->d[first];
                r.status = "diverged"; r.code = 1; strcpy(r.domain, x->name);
                const DpDsyDecoder *dec = dp_dsy_decoder_find(platform);
                if (dec && dec->note) dec->note(&a, &b, r.note, sizeof r.note);
            }
            r.diff_bytes += d;
            if (r.ndomains < 8) snprintf(r.domains[r.ndomains++], sizeof r.domains[0], "%s", x->name);
        }
        if (r.code == 1) {
            if (sustain > 0) {   // does the difference persist? `sustain` consecutive differing frames make it sustained
                int run = 1; r.persistence = "unresolved";
                while (run < sustain) {
                    rec_free(&a); rec_free(&b);
                    if (dsy_next(&fa, &a) != 1 || dsy_next(&fb, &b) != 1) break;
                    int any = 0;
                    for (unsigned i = 0; i < a.n && !any; i++) {
                        const Blk *x = &a.b[i], *y = find(&b, x->name); uint32_t first;
                        any = y && x->len == y->len && selected_domain(x->name, domain_count, domains) && block_diffs(options, x, y, &first);
                    }
                    if (!any) { r.persistence = "transient"; r.healed_frame = a.frame; break; }
                    run++;
                }
                if (run >= sustain) r.persistence = "sustained";
                else if (r.healed_frame) find_sustained(pa, pb, domain_count, domains, options, sustain, &r);
            }
            break;
        }
        last = a.frame;
        r.matched++;
        rec_free(&a);
        rec_free(&b);
    }
done:
    rec_free(&a);
    rec_free(&b);
    dsy_close(&fa); dsy_close(&fb);
    return r;
}

int dp_dsy_inspect(int count, char **paths, FILE *out, int json,
                   int domain_count, char **domains, int sampled, const char *platform) {
    return dp_dsy_inspect_ex(count, paths, out, json, domain_count, domains, sampled, NULL, 0, 0, platform);
}
int dp_dsy_inspect_ex(int count, char **paths, FILE *out, int json, int domain_count, char **domains, int sampled,
                      const DpDsyIgnore *ignore, unsigned nignore, int sustain, const char *platform) {
    DpDsyOptions options = {0}; options.ignore = ignore; options.nignore = nignore;
    int code = 0;
    if (json) fputs("[\n", out);
    for (int i = 1; i < count; i++) {
        DsyResult r = inspect_pair(paths[0], paths[i], domain_count, domains, sampled, &options, sustain, platform);
        if (r.code > code) code = r.code;
        if (json) {
            fprintf(out, "%s  {\"reference\":0,\"candidate\":%d,\"status\":\"%s\","
                    "\"matched\":%u,\"frame_a\":%u,\"frame_b\":%u,\"domain\":\"%s\",\"offset\":%u,\"value_a\":%u,\"value_b\":%u",
                    i > 1 ? ",\n" : "", i, r.status, r.matched, r.frame_a, r.frame_b, r.domain, r.offset, r.value_a, r.value_b);
            if (r.code == 1) {
                fprintf(out, ",\"diff_bytes\":%u,\"domains\":[", r.diff_bytes);
                for (int k = 0; k < r.ndomains; k++) fprintf(out, "%s\"%s\"", k ? "," : "", r.domains[k]);
                fputc(']', out);
                if (r.persistence) { fprintf(out, ",\"persistence\":\"%s\"", r.persistence); if (r.healed_frame) fprintf(out, ",\"healed_frame\":%u", r.healed_frame); }
                if (r.sus_frame) fprintf(out, ",\"sustained_frame\":%u,\"sustained_domain\":\"%s\",\"sustained_offset\":%u,\"sustained_value_a\":%u,\"sustained_value_b\":%u", r.sus_frame, r.sus_domain, r.sus_offset, r.sus_a, r.sus_b);
                if (*r.note) fprintf(out, ",\"note\":\"%s\"", r.note);
            }
            fputc('}', out);
        } else {
            fprintf(out, "%s / %s: %s after %u matching frame(s) (A=%u B=%u)",
                    paths[0], paths[i], r.status, r.matched, r.frame_a, r.frame_b);
            if (*r.domain) fprintf(out, " block %s", r.domain);
            if (r.code == 1) {
                fprintf(out, " +%04x A=%02x B=%02x, %u byte(s) in", r.offset, r.value_a, r.value_b, r.diff_bytes);
                for (int k = 0; k < r.ndomains; k++) fprintf(out, " %s", r.domains[k]);
                if (r.persistence) fprintf(out, " [%s%s]", r.persistence, r.healed_frame ? ", matches again later" : "");
                if (r.sus_frame) fprintf(out, "; first sustained difference: frame %u %s +%04x A=%02x B=%02x", r.sus_frame, r.sus_domain, r.sus_offset, r.sus_a, r.sus_b);
                if (*r.note) fprintf(out, "\n  %s", r.note);
            }
            fputc('\n', out);
        }
    }
    if (json) fputs("\n]\n", out);
    return code;
}

// Rolling hash over every byte alignment. Confirm matches against the full payload.
static uint32_t sector_hash(const uint8_t *p) {
    uint32_t h = 0;
    for (unsigned i = 0; i < 2048; i++) h = h * 16777619u + p[i];
    return h;
}

int dp_dsy_sectors(const char *capture, const char *path, uint32_t first, uint32_t last, const char *domain, FILE *out) {
    enum { buckets = 65536, raw = 2352 };
    FILE *track = fopen(path, "rb");
    if (!track) { perror(path); return 2; }
    long size = fseek(track, 0, SEEK_END) ? -1 : ftell(track);
    rewind(track);
    if (size <= 0 || size % raw || size > 1024L * 1024 * 1024) {
        fprintf(stderr, "expected a raw MODE1 or MODE2/2352 track up to 1 GiB\n");
        fclose(track); return 2;
    }
    unsigned count = size / raw;
    typedef struct { uint32_t hash, next; uint8_t xa, file, channel, data[2048]; } Sector;
    Sector *s = calloc(count + 1, sizeof *s);
    unsigned *head = calloc(buckets, sizeof *head);
    int rc = 2;
    if (!s || !head) goto done;
    for (unsigned i = 1; i <= count; i++) {
        uint8_t buf[raw];
        if (fread(buf, 1, raw, track) != raw || (buf[15] != 1 && buf[15] != 2)) {
            fprintf(stderr, "invalid raw sector at index %u\n", i - 1); goto done;
        }
        if (buf[15] == 2) {
            if ((buf[18] & 32) || memcmp(buf + 16, buf + 20, 4)) continue;
            s[i].xa = 1;
            s[i].file = buf[16];
            s[i].channel = buf[17];
        }
        memcpy(s[i].data, buf + (s[i].xa ? 24 : 16), 2048);
        if (!memcmp(s[i].data, s[0].data, 2048)) continue;
        s[i].hash = sector_hash(s[i].data);
        unsigned b = s[i].hash % buckets;
        s[i].next = head[b]; head[b] = i;
    }
    DsyReader reader;
    if (!dsy_open(&reader, capture, 0)) goto done;
    reader.want = &domain; reader.nwant = 1;
    uint32_t power = 1;
    for (unsigned i = 0; i < 2048; i++) power *= 16777619u;
    Rec prev = {0}, cur = {0};
    while (dsy_next(&reader, &cur) == 1) {
        const Blk *m = dsy_find(&cur, domain), *old = dsy_find(&prev, domain);
        if (cur.frame >= first && cur.frame <= last) {
            if (!m || m->len < 2048) { fprintf(stderr, "missing or short %s\n", domain); break; }
            uint32_t h = sector_hash(m->d);
            for (uint32_t j = 0; j <= m->len - 2048; j++) {
                const uint8_t *p = m->d + j;
                if (j) h = h * 16777619u + p[2047] - power * p[-1];
                for (unsigned k = head[h % buckets]; k; k = s[k].next) {
                    if (s[k].hash != h || memcmp(p, s[k].data, 2048)) continue;
                    if (old && old->len == m->len && !memcmp(old->d + j, p, 2048)) break;
                    if (s[k].xa)
                        fprintf(out, "f%u %s+%05x BIN=%u XA file=%u channel=%u\n",
                                cur.frame, domain, j, k - 1, s[k].file, s[k].channel);
                    else fprintf(out, "f%u %s+%05x LBA=%u FAD=%u\n", cur.frame, domain, j, k - 1, k + 149);
                }
            }
        }
        if (cur.frame >= last) { if (cur.frame == last) rc = 0; break; }
        rec_free(&prev); prev = cur; cur = (Rec){0};
    }
    if (rc) fprintf(stderr, "cannot complete sector scan through frame %u\n", last);
    rec_free(&prev); rec_free(&cur); dsy_close(&reader);
done:
    free(head); free(s); fclose(track);
    return rc;
}

