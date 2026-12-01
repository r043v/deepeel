#define _GNU_SOURCE
#include "desync.h"
#include "dpmachine.h"
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

typedef struct { char name[24]; uint32_t len; uint8_t *d; } Blk;
typedef struct { uint32_t frame; unsigned n; Blk *b; } Rec;

int dp_dsy_open_capture(DpDsyWriter *w, const char *path, int aligned) {
    w->aligned = aligned;
    w->f = fopen(path, "wb");
    if (!w->f) return 0;
    if (fwrite(aligned ? "DSY2" : "DSY1", 1, 4, w->f) == 4) return 1;
    dp_dsy_close(w);
    return 0;
}
int dp_dsy_open(DpDsyWriter *w, const char *path) {
    return dp_dsy_open_capture(w, path, 0);
}

static int write_le(FILE *f, uint32_t value, unsigned size) {
    for (unsigned i = 0; i < size; i++, value >>= 8)
        if (fputc(value & 255, f) == EOF) return 0;
    return 1;
}
int dp_dsy_frame(DpDsyWriter *w, uint32_t frame, unsigned n, const char *const *names, const uint8_t *const *data, const uint32_t *len) {
    if (!w->f || n > UINT16_MAX || !write_le(w->f, frame, 4) || !write_le(w->f, n, 2)) return 0;
    for (unsigned i = 0; i < n; i++) {
        size_t nl = strlen(names[i]);
        if (!nl || nl > UINT8_MAX || fputc((int)nl, w->f) == EOF ||
            fwrite(names[i], 1, nl, w->f) != nl || !write_le(w->f, len[i], 4) ||
            (len[i] && fwrite(data[i], 1, len[i], w->f) != len[i])) return 0;
    }
    return 1;
}
void dp_dsy_close(DpDsyWriter *w) { if (w->f) fclose(w->f); w->f = NULL; }

int dp_dsy_capture(DpDsyWriter *w, DpMachine *m, uint32_t frame) {
    if (m->dump_dsy) return m->dump_dsy(m, w, frame);
    uint32_t len = m->work_ram_len;
    if (!len || !m->fetch) return dp_dsy_frame(w, frame, 0, NULL, NULL, NULL);
    const uint8_t *view = NULL;
    if (m->ram_view && m->ram_addr && m->ram_view_len >= len &&
        m->ram_addr(m, 0) == m->work_ram_base &&
        m->ram_addr(m, len - 1) == m->work_ram_base + len - 1)
        view = m->ram_view(m);
    uint8_t *copy = NULL;
    if (!view) {
        copy = malloc(len);
        if (!copy) return 0;
        for (uint32_t i = 0; i < len; i++) copy[i] = m->fetch(m, m->work_ram_base + i);
        view = copy;
    }
    const char *name = "wram";
    int ok = dp_dsy_frame(w, frame, 1, &name, &view, &len);
    free(copy);
    return ok;
}

static void rec_free(Rec *r) { for (unsigned i = 0; i < r->n; i++) free(r->b[i].d); free(r->b); memset(r, 0, sizeof *r); }

static int read_le(FILE *f, uint32_t *value, unsigned size) {
    *value = 0;
    for (unsigned i = 0; i < size; i++) {
        int byte = fgetc(f);
        if (byte == EOF) return 0;
        *value |= (uint32_t)byte << (8 * i);
    }
    return 1;
}

// 1 record, 0 clean EOF, -1 malformed or unreadable.
static int rec_read(FILE *f, Rec *r, int strict) {
    uint32_t nb;
    int first = fgetc(f);
    if (first == EOF) return ferror(f) ? -1 : 0;
    if (ungetc(first, f) == EOF || !read_le(f, &r->frame, 4) || !read_le(f, &nb, 2)) return -1;
    r->b = calloc(nb ? nb : 1, sizeof *r->b);
    if (!r->b) return -1;
    for (unsigned i = 0; i < nb; i++) {
        int nl = fgetc(f);
        Blk *b = &r->b[r->n];
        char name[256];
        if (nl <= 0 || fread(name, 1, nl, f) != (size_t)nl) goto malformed;
        name[nl] = 0;
        if (strict) {
            if ((size_t)nl >= sizeof b->name || strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.") != (size_t)nl)
                goto malformed;
            for (unsigned j = 0; j < i; j++)
                if (!strcmp(name, r->b[j].name)) goto malformed;
        }
        snprintf(b->name, sizeof b->name, "%.*s", (int)sizeof b->name - 1, name);
        if (!read_le(f, &b->len, 4) || b->len > (256u << 20)) goto malformed;
        b->d = malloc(b->len ? b->len : 1);
        r->n++;
        if (!b->d || fread(b->d, 1, b->len, f) != b->len) goto malformed;
    }
    return 1;
malformed:
    rec_free(r);
    return -1;
}
static const Blk *find(const Rec *r, const char *n) { for (unsigned i = 0; i < r->n; i++) if (!strcmp(r->b[i].name, n)) return &r->b[i]; return NULL; }
static int ignored(const DpDsyOptions *o, const char *blk, uint32_t i) {
    for (unsigned k = 0; k < o->nignore; k++) if (!strcmp(o->ignore[k].block, blk) && i >= o->ignore[k].lo && i <= o->ignore[k].hi) return 1;
    return 0;
}
static uint32_t block_diffs(const DpDsyOptions *o, const Blk *a, const Blk *b, uint32_t *first) {
    uint32_t n = 0, m = a->len < b->len ? a->len : b->len;
    for (uint32_t i = 0; i < m; i++) if (a->d[i] != b->d[i] && !ignored(o, a->name, i)) { if (!n) *first = i; n++; }
    return n + (a->len != b->len);
}
static int skip_to(FILE *f, int n, Rec *r) { for (int i = 0; i < n; i++) { if (rec_read(f, r, 0) != 1) return 0; rec_free(r); } return 1; }
static void ring_dump(const char *dir, char side, const Rec *r) {
    char p[1024];
    mkdir(dir, 0755);
    for (unsigned i = 0; i < r->n; i++) {
        snprintf(p, sizeof p, "%s/%c-f%06u-%s.bin", dir, side, r->frame, r->b[i].name);
        FILE *f = fopen(p, "wb");
        if (f) { fwrite(r->b[i].d, 1, r->b[i].len, f); fclose(f); }
    }
}

int dp_dsy_compare(const char *pa, const char *pb, const DpDsyOptions *o, FILE *out, uint32_t *compared) {
    FILE *fa = fopen(pa, "rb"), *fb = fopen(pb, "rb");
    char m[4];
    if (!fa || !fb || fread(m, 1, 4, fa) != 4 || memcmp(m, "DSY1", 4) || fread(m, 1, 4, fb) != 4 || memcmp(m, "DSY1", 4)) {
        if (fa) fclose(fa);
        if (fb) fclose(fb);
        fprintf(out, "desync: cannot open %s / %s as DSY1\n", pa, pb);
        return -1;
    }
    unsigned W = o->window ? o->window : 8, show = o->show ? o->show : 32;
    Rec tmp = {0};
    skip_to(fa, o->offset_a, &tmp); skip_to(fb, o->offset_b, &tmp);
    Rec *ra = calloc(W, sizeof *ra), *rb = calloc(W, sizeof *rb);
    uint32_t n = 0; int rc = 0;
    for (;; n++) {
        Rec *a = &ra[n % W], *b = &rb[n % W];
        rec_free(a); rec_free(b);
        if (rec_read(fa, a, 0) != 1 || rec_read(fb, b, 0) != 1) break;
        unsigned bad = 0;
        for (unsigned i = 0; i < a->n; i++) {
            const Blk *y = find(b, a->b[i].name);
            uint32_t first = 0;
            if (y && block_diffs(o, &a->b[i], y, &first)) bad++;
        }
        if (!bad) continue;
        rc = 1;
        fprintf(out, "DESYNC at compared frame %u (A frame %u, B frame %u)\n", n, a->frame, b->frame);
        for (unsigned i = 0; i < a->n; i++) {
            const Blk *y = find(b, a->b[i].name);
            if (!y) { fprintf(out, "  block %-10s only in A\n", a->b[i].name); continue; }
            uint32_t first = 0, d = block_diffs(o, &a->b[i], y, &first);
            if (!d) continue;
            fprintf(out, "  block %-10s %u byte(s) differ (len A %u, B %u), first at +%04x\n", a->b[i].name, d, a->b[i].len, y->len, first);
            unsigned shown = 0;
            for (uint32_t k = 0; k < a->b[i].len && k < y->len && shown < show; k++)
                if (a->b[i].d[k] != y->d[k] && !ignored(o, a->b[i].name, k)) { fprintf(out, "    +%04x  A=%02x  B=%02x\n", k, a->b[i].d[k], y->d[k]); shown++; }
        }
        for (unsigned i = 0; i < b->n; i++) if (!find(a, b->b[i].name)) fprintf(out, "  block %-10s only in B\n", b->b[i].name);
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
    if (!rc) fprintf(out, "identical over %u frame(s)\n", n);
    if (compared) *compared = n;
    for (unsigned i = 0; i < W; i++) { rec_free(&ra[i]); rec_free(&rb[i]); }
    free(ra); free(rb); fclose(fa); fclose(fb);
    return rc;
}

typedef struct {
    const char *status;
    char domain[24];
    uint32_t matched, frame_a, frame_b, offset;
    uint8_t value_a, value_b;
    int code;
} DsyResult;

static int aligned_header(FILE *f) {
    char header[4];
    return f && fread(header, 1, sizeof header, f) == sizeof header &&
           !memcmp(header, "DSY2", sizeof header);
}

static int selected_domain(const char *name, int count, char **domains) {
    if (!count) return 1;
    for (int i = 0; i < count; i++)
        if (!strcmp(name, domains[i])) return 1;
    return 0;
}

static DsyResult inspect_pair(const char *pa, const char *pb, int domain_count, char **domains, int sampled) {
    FILE *fa = fopen(pa, "rb"), *fb = fopen(pb, "rb");
    DsyResult r = {.status = "invalid_stream", .code = 2};
    Rec a = {0}, b = {0};
    uint32_t last = 0;
    const DpDsyOptions options = {0};
    if (!aligned_header(fa) || !aligned_header(fb)) goto done;

    for (;;) {
        int sa = rec_read(fa, &a, 1), sb = rec_read(fb, &b, 1);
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
            if (selected_domain(x->name, domain_count, domains) && memcmp(x->d, y->d, x->len)) {
                block_diffs(&options, x, y, &r.offset);
                r.value_a = x->d[r.offset];
                r.value_b = y->d[r.offset];
                r.status = "diverged";
                r.code = 1;
                strcpy(r.domain, x->name);
                break;
            }
        }
        if (r.code == 1) break;
        last = a.frame;
        r.matched++;
        rec_free(&a);
        rec_free(&b);
    }
done:
    rec_free(&a);
    rec_free(&b);
    if (fa) fclose(fa);
    if (fb) fclose(fb);
    return r;
}

int dp_dsy_inspect(int count, char **paths, FILE *out, int json,
                   int domain_count, char **domains, int sampled) {
    int code = 0;
    if (json) fputs("[\n", out);
    for (int i = 1; i < count; i++) {
        DsyResult r = inspect_pair(paths[0], paths[i], domain_count, domains, sampled);
        if (r.code > code) code = r.code;
        if (json) {
            fprintf(out, "%s  {\"reference\":0,\"candidate\":%d,\"status\":\"%s\","
                    "\"matched\":%u,\"frame_a\":%u,\"frame_b\":%u,\"domain\":\"%s\",\"offset\":%u,\"value_a\":%u,\"value_b\":%u}",
                    i > 1 ? ",\n" : "", i, r.status, r.matched, r.frame_a, r.frame_b, r.domain, r.offset, r.value_a, r.value_b);
        } else {
            fprintf(out, "%s / %s: %s after %u matching frame(s) (A=%u B=%u)",
                    paths[0], paths[i], r.status, r.matched, r.frame_a, r.frame_b);
            if (*r.domain) fprintf(out, " block %s", r.domain);
            if (r.code == 1) fprintf(out, " +%04x A=%02x B=%02x", r.offset, r.value_a, r.value_b);
            fputc('\n', out);
        }
    }
    if (json) fputs("\n]\n", out);
    return code;
}
