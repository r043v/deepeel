// deepeel desync explain SESSION: explain the first divergence of a `desync run` session from what it recorded
// (report.json, the --auto-trace bus traces trace-fN/*.timing.tsv, the always-on hardware history saved with the
// m0boy states).  Generic: any platform that writes the timing TSV (frame line unit cpu_clock ... pc op a ...) and
// the history TSV (seq frame line clock unit addr op_or_val a x y sp p dbr dp emu aux) is explained the same way;
// only the domain/offset -> bus address mapping (address_map) is per platform, or --addr.
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include "dpjson.h"

typedef struct { char *buf; size_t len; } Text;

static int slurp(const char *path, Text *t) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    t->buf = malloc((size_t)n + 1);
    if (!t->buf || fread(t->buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(t->buf); return 0; }
    t->buf[n] = 0; t->len = (size_t)n; fclose(f);
    return 1;
}

// Domain offset -> CPU bus addresses, per platform.  A row maps `domain` offsets [0, size) to base+offset, and the first
// `mirror_size` bytes also answer at mirror_base+offset (SNES: WRAM $7E0000-$7FFFFF, its first 8 KiB also at $0000-$1FFF).
// A new platform adds rows here (or passes --addr).
static const struct { const char *platform, *domain; uint32_t base, mirror_base, mirror_size; } ADDRESS_MAP[] = {
    { "snes", "wram", 0x7E0000u, 0, 0x2000 },
    { "nes",  "wram", 0x0000u, 0x0800u, 0x800 },
    { "pce",  "wram", 0x2000u, 0, 0 },
    { "gb",   "wram", 0xC000u, 0, 0 }, { "gbc", "wram", 0xC000u, 0, 0 },
    { "sms",  "wram", 0xC000u, 0, 0 }, { "gg",  "wram", 0xC000u, 0, 0 }, { "sg", "wram", 0xC000u, 0, 0 }, { "msx", "wram", 0xC000u, 0, 0 },
    { "md",   "wram", 0xFF0000u, 0, 0 },
};
static int address_map(const char *platform, const char *domain, uint32_t off, uint32_t *a, int cap) {
    int n = 0;
    for (size_t i = 0; i < sizeof ADDRESS_MAP / sizeof *ADDRESS_MAP; i++) {
        if (strcmp(ADDRESS_MAP[i].platform, platform) || strcmp(ADDRESS_MAP[i].domain, domain)) continue;
        if (n < cap) a[n++] = ADDRESS_MAP[i].base + off;
        if (off < ADDRESS_MAP[i].mirror_size && n < cap && ADDRESS_MAP[i].mirror_base != ADDRESS_MAP[i].base) a[n++] = (ADDRESS_MAP[i].mirror_base ? ADDRESS_MAP[i].mirror_base : 0) + off;
        break;
    }
    return n;
}

typedef struct { char *line; char *f[24]; int n; } Row;
static int split(Row *r, char *line) {
    r->line = line; r->n = 0;
    for (char *p = line; r->n < 24; ) {
        r->f[r->n++] = p;
        char *t = strchr(p, '\t');
        if (!t) { char *e = p + strlen(p); if (e > p && e[-1] == '\n') e[-1] = 0; break; }
        *t = 0; p = t + 1;
    }
    return r->n;
}

typedef struct { long frame, line, clock; unsigned value; } Write;
typedef struct { Write *w; size_t n, cap; } Writes;

// timing TSV columns: 0 frame 1 line 2 unit 3 cpu_clock 4 credit 5 pc 6 op 7 a
static int load_writes(const char *path, const uint32_t *addr, int naddr, long frame, Writes *out) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    static char buf[1 << 14];
    fgets(buf, sizeof buf, f);
    while (fgets(buf, sizeof buf, f)) {
        Row r;
        if (split(&r, buf) < 8 || strcmp(r.f[2], "write") || atol(r.f[0]) > frame) continue;
        uint32_t pc = (uint32_t)strtoul(r.f[5], NULL, 16) & 0xFFFFFF;
        int hit = 0;
        for (int i = 0; i < naddr; i++) hit |= pc == addr[i];
        if (!hit) continue;
        if (out->n == out->cap) {
            out->cap = out->cap ? out->cap * 2 : 256;
            out->w = realloc(out->w, out->cap * sizeof *out->w);
        }
        out->w[out->n++] = (Write){ atol(r.f[0]), atol(r.f[1]), atol(r.f[3]), (unsigned)strtoul(r.f[7], NULL, 16) };
    }
    fclose(f);
    return 1;
}

static void show_write(const Write *w) { printf("frame %ld line %ld clock %5ld value %02x", w->frame, w->line, w->clock, w->value); }

// history TSV: 0 seq 1 frame 2 line 3 clock 4 unit 5 addr 6 op_or_val 7 a 8 x 9 y 10 sp 11 p 12 dbr 13 dp 14 emu 15 aux
static int show_history(const char *path, long frame, long line, long clock, int count) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char **ring = calloc((size_t)count, sizeof *ring);
    size_t head = 0;
    static char buf[1 << 14];
    fgets(buf, sizeof buf, f);
    while (fgets(buf, sizeof buf, f)) {
        Row r; char keep[512]; snprintf(keep, sizeof keep, "%s", buf);
        if (split(&r, buf) < 15) continue;
        long fr = atol(r.f[1]), li = atol(r.f[2]), ck = atol(r.f[3]);
        if (fr > frame || (fr == frame && (li > line || (li == line && ck > clock)))) break;
        free(ring[head % (size_t)count]);
        ring[head++ % (size_t)count] = strdup(keep);
    }
    fclose(f);
    printf("  frame line clock unit  addr   op/val   a    x    y    sp   p  dbr dp   e\n");
    size_t first = head > (size_t)count ? head - (size_t)count : 0;
    for (size_t i = first; i < head; i++) {
        char *s = ring[i % (size_t)count]; Row r; split(&r, s);
        if (!strcmp(r.f[4], "cpu"))
            printf("  %5s %4s %5s %-5s %6s %4s  %4s %4s %4s %4s %2s %2s %4s %s\n", r.f[1], r.f[2], r.f[3], r.f[4], r.f[5], r.f[6],
                   r.f[7], r.f[8], r.f[9], r.f[10], r.f[11], r.f[12], r.f[13], r.f[14]);
        else
            printf("  %5s %4s %5s %-5s %6s %4s  %s\n", r.f[1], r.f[2], r.f[3], r.f[4], r.f[5], r.f[6], r.n > 15 ? r.f[15] : "");
    }
    for (int i = 0; i < count; i++) free(ring[i]);
    free(ring);
    return 1;
}

static int first_history(const char *dir, char *out, size_t cap) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e; int ok = 0;
    while (!ok && (e = readdir(d))) if (strstr(e->d_name, ".history.tsv")) { snprintf(out, cap, "%s/%s", dir, e->d_name); ok = 1; }
    closedir(d);
    return ok;
}

int dp_desync_explain(int argc, char **argv) {
    const char *session = NULL, *states = NULL, *addr_arg = NULL;
    long nwrites = 32, context = 48;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--state-dir") && i + 1 < argc) states = argv[++i];
        else if (!strcmp(argv[i], "--addr") && i + 1 < argc) addr_arg = argv[++i];
        else if (!strcmp(argv[i], "--writes") && i + 1 < argc) { const char *v = argv[++i]; nwrites = strcmp(v, "all") ? atol(v) : 1L << 40; }
        else if (!strcmp(argv[i], "--context") && i + 1 < argc) context = atol(argv[++i]);
        else if (argv[i][0] != '-') session = argv[i];
        else { fprintf(stderr, "desync explain: unknown option %s\n", argv[i]); return 2; }
    }
    if (!session) { fprintf(stderr, "usage: deepeel desync explain SESSION [--state-dir DIR] [--writes N|all] [--context N] [--addr HEX,HEX]\n"); return 2; }
    char path[1024], states_dir[1024];
    snprintf(states_dir, sizeof states_dir, "%s", states ? states : "");
    if (!states) snprintf(states_dir, sizeof states_dir, "%s/states", session);
    Text rep = {0}, man = {0};
    snprintf(path, sizeof path, "%s/report.json", session);
    if (!slurp(path, &rep)) { fprintf(stderr, "desync explain: cannot read %s\n", path); return 2; }
    JVal *report = dpj_parse(rep.buf);
    if (!report) { fprintf(stderr, "desync explain: %s is not valid JSON\n", path); return 2; }
    const JVal *div = NULL;
    for (size_t i = 0; i < report->n; i++) if (!strcmp(dpj_str(dpj_get(&report->kids[i], "status"), ""), "diverged")) { div = &report->kids[i]; break; }
    if (!div) { printf("no divergence in this session\n"); return 0; }
    long frame = (long)dpj_num(dpj_get(div, "frame_a"), 0), offset = (long)dpj_num(dpj_get(div, "offset"), 0);
    long va = (long)dpj_num(dpj_get(div, "value_a"), 0), vb = (long)dpj_num(dpj_get(div, "value_b"), 0);
    char domain[32]; snprintf(domain, sizeof domain, "%s", dpj_str(dpj_get(div, "domain"), ""));
    char platform[16] = "";
    snprintf(path, sizeof path, "%s/manifest.json", session);
    if (slurp(path, &man)) { JVal *m = dpj_parse(man.buf); if (m) { snprintf(platform, sizeof platform, "%s", dpj_str(dpj_get(m, "platform"), "")); dpj_free(m); } }
    printf("first divergence: frame %ld, %s +0x%lx: %#lx (reference) / %#lx (m0boy)\n", frame, domain, offset, va, vb);
    uint32_t addr[8]; int naddr = 0;
    if (addr_arg) {
        for (const char *p = addr_arg; *p && naddr < 8; ) { addr[naddr++] = (uint32_t)strtoul(p, (char **)&p, 16); if (*p == ',') p++; }
    } else naddr = address_map(platform, domain, (uint32_t)offset, addr, 8);
    if (!naddr) { fprintf(stderr, "desync explain: no bus address mapping for %s/%s: pass --addr\n", platform, domain); return 2; }
    printf("bus addresses:"); for (int i = 0; i < naddr; i++) printf(" %06x", addr[i]); printf("\n");
    char ref_path[1100], cand_path[1100];
    snprintf(ref_path, sizeof ref_path, "%s/trace-f%ld/source.timing.tsv", session, frame);
    snprintf(cand_path, sizeof cand_path, "%s/trace-f%ld/m0boy.timing.tsv", session, frame);
    Writes ref = {0}, cand = {0};
    if (!load_writes(ref_path, addr, naddr, frame, &ref) || !load_writes(cand_path, addr, naddr, frame, &cand)) {
        fprintf(stderr, "desync explain: no timing traces in %s/trace-f%ld: run desync with --auto-trace first\n", session, frame);
        return 2;
    }
    Writes *sides[2] = { &ref, &cand }; const char *names[2] = { "source", "m0boy" };
    for (int s = 0; s < 2; s++) {
        size_t shown = sides[s]->n < (size_t)nwrites ? sides[s]->n : (size_t)nwrites;
        printf("\n%s: last %zu of %zu writes up to frame %ld\n", names[s], shown, sides[s]->n, frame);
        for (size_t i = sides[s]->n - shown; i < sides[s]->n; i++) { printf("  "); show_write(&sides[s]->w[i]); printf("\n"); }
    }
    size_t both = ref.n < cand.n ? ref.n : cand.n, i;
    for (i = 0; i < both; i++) {
        const Write *a = &ref.w[i], *b = &cand.w[i];
        long dt = a->clock > b->clock ? a->clock - b->clock : b->clock - a->clock;
        if (a->frame != b->frame || a->line != b->line || a->value != b->value || dt > 8) {
            printf("\nwrite #%zu differs: reference [", i); show_write(a); printf("] / m0boy ["); show_write(b); printf("]\n");
            char hist[1100], dir[1100];
            snprintf(dir, sizeof dir, "%s/m0boy", states_dir);
            snprintf(hist, sizeof hist, "%s/f%ld.history.tsv", dir, frame);
            FILE *t = fopen(hist, "r");
            if (t) fclose(t); else if (!first_history(dir, hist, sizeof hist)) hist[0] = 0;
            if (hist[0]) { printf("\nm0boy hardware history before that write (%s):\n", hist); show_history(hist, b->frame, b->line, b->clock, (int)context); }
            else printf("\nno hardware history in %s\n", dir);
            break;
        }
    }
    if (i == both) printf("\nthe two sides wrote this byte identically up to the traced frame: the cause lies in an earlier frame or in the initial state; widen the trace window or compare the stored states\n");
    printf("\nreplay from the stored states: desync run ... --resume-from N --state-dir %s\n", states_dir);
    free(ref.w); free(cand.w); free(rep.buf); free(man.buf);
    return 0;
}
