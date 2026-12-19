// `deepeel desync info FILE` and `deepeel desync hashdiff A B`: the DSY4 tools that read block headers only (dsy_next_hdr).
//   info      what a capture holds and what it costs: format, header meta, frames, keyframes, per domain stored/logical bytes, unchanged ratio;
//             --verify decodes every record and checks each block against its stored hash.
//   hashdiff  where two captures differ, by hash alone: for each common domain the frame ranges over which the whole-block hashes differ.
//             Reads the headers of both files (not their payloads): minutes of captures cost seconds; then `desync A B --from F` zooms in.
#include "desync.h"
#include "dsy_reader.h"
#include <stdlib.h>
#include <string.h>

typedef struct { char name[DSY_NAME_MAX]; uint64_t stored, logical; uint32_t recs, same, changed; } Dom;

static int open4(DsyReader *r, const char *path) {
    if (!dsy_open(r, path, 0)) return 0;
    if (!r->v4) { fprintf(stderr, "%s: DSY%c: the header tools need a DSY4 capture (DEEPEEL_DSY_FORMAT=4, or `deepeel desync pack IN OUT` with it set)\n", path, r->magic); dsy_close(r); return 0; }
    return 1;
}
int dp_desync_info(int argc, char **argv) {
    const char *path = NULL; int verify = 0;
    for (int i = 0; i < argc; i++) { if (!strcmp(argv[i], "--verify")) verify = 1; else if (!path) path = argv[i]; }
    if (!path) { fprintf(stderr, "usage: deepeel desync info FILE.dsy [--verify]\n"); return 2; }
    DsyReader r;
    if (!open4(&r, path)) return 2;
    printf("%s: DSY4, %s, snapshot every %u records, footer index %s\n", path, r.aligned ? "aligned" : "free-running", r.interval, r.idx ? "present" : "absent (rebuilt by scan)");
    if (r.metalen) { printf("header meta (%u bytes):\n", r.metalen); for (char *l = strtok(r.meta, "\n"); l; l = strtok(NULL, "\n")) if (*l != '#') printf("  %s\n", l); }
    Dom *dom = calloc(256, sizeof *dom); unsigned nd = 0, frames = 0, keys = 0; uint64_t total = 0; uint32_t f0 = 0, f1 = 0, maxb = 0;
    DsyHdr h;
    while (dsy_next_hdr(&r, &h) == 1) {
        if (!frames) f0 = h.frame;
        f1 = h.frame; frames++; keys += h.key; total += h.stored;
        for (unsigned i = 0; i < h.n; i++) {
            unsigned k = 0; while (k < nd && strcmp(dom[k].name, h.b[i].name)) k++;
            if (k == nd) { if (nd == 256) continue; snprintf(dom[nd].name, DSY_NAME_MAX, "%s", h.b[i].name); nd++; }
            dom[k].stored += h.b[i].stored; dom[k].logical += h.b[i].len; dom[k].recs++;
            if (h.b[i].kind == 2) dom[k].same++; else if (h.b[i].kind == 1) dom[k].changed++;
        }
        if (h.n > maxb) maxb = h.n;
    }
    printf("%u records (frames %u..%u), %u keyframes, %llu bytes in records, %u domains max per record\n", frames, f0, f1, keys, (unsigned long long)total, maxb);
    printf("%-12s %12s %6s %14s %7s %9s %9s\n", "domain", "stored", "share", "logical", "ratio", "unchanged", "paged");
    for (unsigned k = 0; k < nd; k++)
        printf("%-12s %12llu %5.1f%% %14llu %6.0fx %8.1f%% %8.1f%%\n", dom[k].name, (unsigned long long)dom[k].stored, total ? 100.0 * (double)dom[k].stored / (double)total : 0.0,
               (unsigned long long)dom[k].logical, dom[k].stored ? (double)dom[k].logical / (double)dom[k].stored : 0.0,
               dom[k].recs ? 100.0 * dom[k].same / dom[k].recs : 0.0, dom[k].recs ? 100.0 * dom[k].changed / dom[k].recs : 0.0);
    free(dom); dsy_close(&r);
    if (!verify) return 0;
    if (!open4(&r, path)) return 2;
    r.verify = 1;
    DsyRec rec; unsigned n = 0; int rc;
    while ((rc = dsy_next(&r, &rec)) == 1) { n++; dsy_rec_free(&rec); }
    dsy_close(&r);
    printf("verify: %u records %s\n", n, rc == 0 ? "decoded, every block matches its hash" : "FAILED (see above)");
    return rc == 0 ? 0 : 1;
}

typedef struct { char name[DSY_NAME_MAX]; int differing; uint32_t since, last; unsigned events; } Span;
int dp_desync_hashdiff(int argc, char **argv) {
    const char *pa = NULL, *pb = NULL; const char *only[16]; int nonly = 0; unsigned maxlines = 60;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--domain") && i + 1 < argc) { for (char *t = strtok(argv[++i], ","); t && nonly < 16; t = strtok(NULL, ",")) only[nonly++] = t; }   // NAME or NAME,NAME
        else if (!strcmp(argv[i], "--lines") && i + 1 < argc) maxlines = (unsigned)atoi(argv[++i]);
        else if (!pa) pa = argv[i]; else if (!pb) pb = argv[i];
    }
    if (!pa || !pb) { fprintf(stderr, "usage: deepeel desync hashdiff A.dsy B.dsy [--domain NAME]... [--lines N]   (both DSY4)\n"); return 2; }
    DsyReader ra, rb;
    if (!open4(&ra, pa)) return 2;
    if (!open4(&rb, pb)) { dsy_close(&ra); return 2; }
    Span sp[128]; unsigned ns = 0, lines = 0, common = 0, ndiff = 0; uint32_t first = 0, last_eq = 0; int have_first = 0;
    DsyHdr a, b; int ea = dsy_next_hdr(&ra, &a), eb = dsy_next_hdr(&rb, &b);
#define SAY(...) do { if (lines++ < maxlines) printf(__VA_ARGS__); } while (0)
    while (ea == 1 && eb == 1) {
        if (a.frame < b.frame) { ea = dsy_next_hdr(&ra, &a); continue; }
        if (b.frame < a.frame) { eb = dsy_next_hdr(&rb, &b); continue; }
        common++; int any = 0;
        for (unsigned i = 0; i < a.n; i++) {
            unsigned j = 0; while (j < b.n && strcmp(b.b[j].name, a.b[i].name)) j++;
            if (j == b.n || a.b[i].len != b.b[j].len) continue;
            if (nonly) { int ok = 0; for (int k = 0; k < nonly; k++) ok |= !strcmp(only[k], a.b[i].name); if (!ok) continue; }
            unsigned k = 0; while (k < ns && strcmp(sp[k].name, a.b[i].name)) k++;
            if (k == ns) { if (ns == 128) continue; memset(&sp[ns], 0, sizeof sp[ns]); snprintf(sp[ns].name, DSY_NAME_MAX, "%s", a.b[i].name); ns++; }
            const int d = a.b[i].hash != b.b[j].hash;
            any |= d;
            if (d && !sp[k].differing) { sp[k].differing = 1; sp[k].since = a.frame; sp[k].events++; }
            if (d) sp[k].last = a.frame;
            if (!d && sp[k].differing) { sp[k].differing = 0; SAY("  %-10s differs frames %u..%u (%u records)\n", sp[k].name, sp[k].since, sp[k].last, 0u); }
        }
        if (any) { ndiff++; if (!have_first) { have_first = 1; first = a.frame; } } else last_eq = a.frame;
        ea = dsy_next_hdr(&ra, &a); eb = dsy_next_hdr(&rb, &b);
    }
    for (unsigned k = 0; k < ns; k++) if (sp[k].differing) SAY("  %-10s differs from frame %u to the end of the common range (last seen %u)\n", sp[k].name, sp[k].since, sp[k].last);
    if (lines > maxlines) printf("  ... %u more lines (--lines N)\n", lines - maxlines);
    printf("hashdiff: %u common frames, %u with a differing block%s", common, ndiff, have_first ? "" : " -- identical by hash\n");
    if (have_first) printf("; first at frame %u (last fully equal frame %u)\n", first, last_eq);
    dsy_close(&ra); dsy_close(&rb);
    return have_first ? 1 : 0;
}
