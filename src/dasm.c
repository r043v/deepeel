// dasm.c: `deepeel dasm ROM`, the full listing of a ROM in the machine's own ISA
// (sm83, z80, 6502, 68000, v30mz...), classified byte by byte from a .cov.
//
// Nothing here is compiled or run: it is the reading copy of what the
// exploration proved.  Every byte of the ROM appears exactly once:
//   - instruction  : the proven code, with its label, hit count and provenance
//   - db           : data the game read, or bytes nothing reached ("non atteint")
//   - ds           : long padding runs
// Comments for the human reviewer: automatic ones (provenance, hardware
// register names, cross references, "[à relire]" marks) and a notes file
// (`--notes`) whose comments and label names are merged by address, so the
// annotations survive a regeneration.  `--review` writes the list of the
// places a human should look at, in the notes syntax (a ready-made template).
#include "core/dpmachine.h"
#include "platform/platform.h"
#include "platform/nes/explore.h"
#include "platform/pce/pce.h"
#include "platform/sega/sega.h"
#include "platform/md/md_registry.h"
#include "platform/ws/ws_platform.h"
#include "cpu/m68k/m68k.h"
#include "cpu/v30mz/v30mz.h"
#include "report/report.h"
#include "core/snapshot_png.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

enum { K_ISA16, K_M68K, K_V30 };    // how the textual form is obtained

typedef struct {
    const char *id;
    const DpIsa *(*isa)(void);
    const DpPlatform *(*plat)(void);
    int kind;
    unsigned window;      // CPU base of the switchable 16 KiB window (0: none)
    int linear;           // the ROM is one linear space
    uint32_t base;        // linear: CPU address of ROM byte 0 (size-relative for ws, see load)
    const char *ext;      // file extensions, comma separated
} Sys;

static const DpPlatform *plat_sms(void) { return dp_platform_sega(dp_sega_system("sms")); }
static const DpPlatform *plat_gg(void)  { return dp_platform_sega(dp_sega_system("gg")); }
static const DpPlatform *plat_sg(void)  { return dp_platform_sega(dp_sega_system("sg")); }

static const Sys systems[] = {
    { "gb",  dp_isa_sm83,  dp_platform_gb,  K_ISA16, 0x4000, 0, 0, "gb" },
    { "gbc", dp_isa_sm83,  dp_platform_gb,  K_ISA16, 0x4000, 0, 0, "gbc" },
    { "nes", dp_isa_m6502, dp_nes_platform, K_ISA16, 0x8000, 0, 0, "nes" },
    { "pce", dp_isa_huc6280, dp_pce_platform, K_ISA16, 0x4000, 0, 0, "pce" },
    { "sms", dp_isa_z80,   plat_sms,        K_ISA16, 0x8000, 0, 0, "sms" },
    { "gg",  dp_isa_z80,   plat_gg,         K_ISA16, 0x8000, 0, 0, "gg" },
    { "sg",  dp_isa_z80,   plat_sg,         K_ISA16, 0x8000, 0, 0, "sg" },
    { "md",  dp_isa_68000, dp_md_platform,  K_M68K,  0,      1, 0, "md,gen,smd,bin" },
    { "ws",  dp_isa_v30mz, dp_ws_platform,  K_V30,   0,      1, 0, "ws,wsc" },
};
#define NSYS (sizeof systems / sizeof *systems)

static const Sys *sys_by_id(const char *id) {
    for (size_t i = 0; i < NSYS; i++) if (!strcmp(systems[i].id, id)) return &systems[i];
    return NULL;
}
static const Sys *sys_by_path(const char *path) {
    const char *dot = strrchr(path, '.');
    if (!dot) return NULL;
    for (size_t i = 0; i < NSYS; i++) {
        const char *p = systems[i].ext;
        size_t n = strlen(dot + 1);
        while (*p) {
            const char *e = strchr(p, ',');
            size_t l = e ? (size_t)(e - p) : strlen(p);
            if (l == n && !strncasecmp(p, dot + 1, l)) return &systems[i];
            p += l + (e ? 1 : 0);
        }
    }
    return NULL;
}

// --- notes -------------------------------------------------------------------
typedef struct { uint64_t key; uint32_t seq; int label; char *text; } Note;
static Note *notes; static size_t nnotes;
static int note_cmp(const void *a, const void *b) {
    const Note *x = a, *y = b;
    if (x->key != y->key) return x->key < y->key ? -1 : 1;
    return x->seq < y->seq ? -1 : x->seq > y->seq;
}
static uint64_t key_of(unsigned bank, uint32_t addr) { return (uint64_t)bank << 32 | addr; }
// notes file: `BB:AAAA ; comment` (comment above the line) or `BB:AAAA = name` (label name)
static int load_notes(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "deepeel dasm: cannot read %s\n", path); return 0; }
    char line[1024]; size_t cap = 0;
    while (fgets(line, sizeof line, f)) {
        unsigned b, a; int n = 0;
        if (line[0] == '#' || sscanf(line, "%x:%x %n", &b, &a, &n) < 2 || !n) continue;
        char *p = line + n; p[strcspn(p, "\r\n")] = 0;
        int label = 0;
        if (*p == '=') { label = 1; p++; } else if (*p == ';') p++;
        else continue;
        while (*p == ' ') p++;
        if (!*p) continue;
        if (nnotes == cap) { cap = cap ? cap * 2 : 64; notes = realloc(notes, cap * sizeof *notes); }
        notes[nnotes] = (Note){ key_of(b, a), (uint32_t)nnotes, label, strdup(p) };
        nnotes++;
    }
    fclose(f);
    qsort(notes, nnotes, sizeof *notes, note_cmp);
    return 1;
}
static size_t notes_first(uint64_t key) {
    size_t lo = 0, hi = nnotes;
    while (lo < hi) { size_t m = (lo + hi) / 2; if (notes[m].key < key) lo = m + 1; else hi = m; }
    return lo;
}

// --- the listing -------------------------------------------------------------
typedef struct {
    const Sys *sys;
    const DpIsa *isa;
    const DpPlatform *plat;
    uint8_t *rom; size_t size;
    uint8_t *flags;       // cov flags (1 exec, 4 spec, 8 data, 16 suspect, 32 start)
    uint32_t *hits;
    uint32_t *cpu;        // CPU address of each ROM byte
    unsigned window;
    int has_start;
    uint8_t *len;         // instruction length at a start, 0 elsewhere
    uint8_t *lab;         // 1 loc, 2 sub, 3 vector
    uint16_t *xrefs; uint32_t *xfirst;
    FILE *out, *review;
    const char *split;    // directory of the per-bank files, or NULL
} Ctx;

static unsigned bank_of(const Ctx *c, size_t i) { return c->sys->linear ? (unsigned)(i >> 16) : (unsigned)(i >> 14); }
#define CODE(f) ((f) & (1 | 4 | 16))

// bytes of the instruction at i, zero padded, readable past the end
static void window(const Ctx *c, size_t i, uint8_t *buf, size_t n) {
    memset(buf, 0, n);
    size_t k = c->size - i < n ? c->size - i : n;
    memcpy(buf, c->rom + i, k);
}

static int decode_text(const Ctx *c, size_t i, char *out, size_t outsz) {
    uint8_t w[16]; window(c, i, w, sizeof w);
    uint32_t pc = c->cpu[i];
    out[0] = 0;
    if (c->sys->kind == K_M68K) {
        DpM68kInsn in;
        unsigned l = dp_m68k_decode(c->rom + i, c->size - i, pc, &in);
        if (l) snprintf(out, outsz, "%s", in.text);
        return (int)l;
    }
    if (c->sys->kind == K_V30)
        return dp_v30mz_disasm(c->rom + i, (unsigned)(c->size - i), pc, out, (unsigned)outsz);
    // 16-bit ISAs read `rom[addr]` at their CPU address: lay the bytes out in a 64 KiB scratch
    static uint8_t scratch[0x10000];
    memset(scratch, 0xFF, sizeof scratch);
    uint16_t a = (uint16_t)pc;
    size_t k = sizeof w; if (k > 0x10000u - a) k = 0x10000u - a;
    memcpy(scratch + a, w, k);
    return c->isa->disasm(scratch, sizeof scratch, a, out, outsz);
}

typedef struct { uint32_t src, addr; uint8_t call; } Tgt;

static void mark_label(Ctx *c, size_t t, size_t src, int call) {
    uint8_t kind = call ? 2 : 1;
    if (c->lab[t] < kind) c->lab[t] = kind;
    if (!c->xrefs[t]++) c->xfirst[t] = (uint32_t)src;
}

// Targets are resolved once every instruction start is known: a direct transfer into the switchable window
// lands in the bank of the caller when that bank has an instruction there, else in every bank whose
// coverage holds an instruction at that address (code reached from the fixed bank cannot name its bank).
static void resolve_target(Ctx *c, const Tgt *g) {
    uint32_t t = g->addr;
    if (c->sys->linear) {
        if (t >= c->cpu[0] && t - c->cpu[0] < c->size) mark_label(c, t - c->cpu[0], g->src, g->call);
        return;
    }
    if (!c->window || t < c->window) { if (t < c->size) mark_label(c, t, g->src, g->call); return; }
    if (t - c->window >= 0x4000) return;
    size_t nb = (c->size + 0x3FFF) / 0x4000, sb = g->src >> 14, off = t - c->window;
    if (sb && sb * 0x4000 + off < c->size && c->len[sb * 0x4000 + off]) { mark_label(c, sb * 0x4000 + off, g->src, g->call); return; }
    for (size_t b = 1; b < nb; b++)
        if (b * 0x4000 + off < c->size && c->len[b * 0x4000 + off]) mark_label(c, b * 0x4000 + off, g->src, g->call);
}

static void pass_structure(Ctx *c) {
    size_t cursor = 0, nt = 0, capt = 0;
    Tgt *tg = NULL;
    for (size_t i = 0; i < c->size; i++) {
        uint8_t f = c->flags[i];
        int start = c->has_start ? (f & 32) != 0 : (CODE(f) && i >= cursor);
        if (!start) continue;
        uint8_t w[16]; window(c, i, w, sizeof w);
        DpFlowInfo fi; memset(&fi, 0, sizeof fi); fi.target = -1;
        c->isa->flow(w, c->cpu[i], &fi);
        int len = fi.length;
        if (len <= 0 || len > 15 || i + (size_t)len > c->size) continue;
        c->len[i] = (uint8_t)len;
        cursor = i + (size_t)len;
        if (fi.target >= 0 && fi.kind != DP_FLOW_INDIRECT && fi.kind != DP_FLOW_RET) {
            if (nt == capt) { capt = capt ? capt * 2 : 4096; tg = realloc(tg, capt * sizeof *tg); }
            tg[nt++] = (Tgt){ (uint32_t)i, (uint32_t)fi.target, fi.call };
        }
    }
    for (size_t k = 0; k < nt; k++) resolve_target(c, &tg[k]);
    free(tg);
    // vectors named by the platform registry (direct handler addresses)
    for (int e = 0; c->plat && e < c->plat->entry_count; e++) {
        const DpEntry *en = &c->plat->entries[e];
        if (en->cell) continue;
        if (en->addr < c->size && (!c->window || en->addr < c->window) && c->len[en->addr]) c->lab[en->addr] = 3;
    }
}

static const DpIoReg *reg_at(const Ctx *c, uint32_t a) {
    if (!c->plat) return NULL;
    for (int r = 0; r < c->plat->io_reg_count; r++)
        if (a >= c->plat->io_regs[r].lo && a <= c->plat->io_regs[r].hi) return &c->plat->io_regs[r];
    return NULL;
}
static const char *entry_name(const Ctx *c, uint32_t addr) {
    for (int e = 0; c->plat && e < c->plat->entry_count; e++)
        if (!c->plat->entries[e].cell && c->plat->entries[e].addr == addr) return c->plat->entries[e].name;
    return NULL;
}

static void label_name(const Ctx *c, size_t i, char *out, size_t n) {
    size_t k = notes_first(key_of(bank_of(c, i), c->cpu[i]));
    for (; k < nnotes && notes[k].key == key_of(bank_of(c, i), c->cpu[i]); k++)
        if (notes[k].label) { snprintf(out, n, "%s", notes[k].text); return; }
    const char *v = c->lab[i] == 3 ? entry_name(c, c->cpu[i]) : NULL;
    if (v) snprintf(out, n, "vector_%s", v);
    else snprintf(out, n, "%s_%02x_%04x", c->lab[i] == 2 ? "sub" : "loc", bank_of(c, i), c->cpu[i]);
}

static void review(Ctx *c, size_t i, const char *why) {
    if (c->review) fprintf(c->review, "%02x:%04x ; [à relire] %s\n", bank_of(c, i), c->cpu[i], why);
}

static void emit_notes(Ctx *c, size_t i) {
    uint64_t key = key_of(bank_of(c, i), c->cpu[i]);
    for (size_t k = notes_first(key); k < nnotes && notes[k].key == key; k++)
        if (!notes[k].label) fprintf(c->out, ";; %s\n", notes[k].text);
}

static void emit_instruction(Ctx *c, size_t i, uint64_t *n_insn, uint64_t *n_review) {
    uint8_t f = c->flags[i];
    char text[160];
    int dl = decode_text(c, i, text, sizeof text);
    int len = c->len[i];
    char tag[200]; tag[0] = 0;
    const char *why = NULL;
    if (f & 16) why = "code suspect (marche probable, non prouvée)";
    else if ((f & 4) && !(f & 1)) why = "atteint par le flot statique seulement, jamais exécuté";
    else if (dl && dl != len) why = "longueur du désassembleur et du flot divergentes";
    if (c->lab[i]) {
        char nm[96]; label_name(c, i, nm, sizeof nm);
        fprintf(c->out, "\n");
        emit_notes(c, i);
        fprintf(c->out, "%s:", nm);
        if (c->xrefs[i]) fprintf(c->out, "    ; %u appel%s/saut%s, le premier depuis %02x:%04x",
                                 (unsigned)c->xrefs[i], c->xrefs[i] > 1 ? "s" : "", c->xrefs[i] > 1 ? "s" : "",
                                 bank_of(c, c->xfirst[i]), c->cpu[c->xfirst[i]]);
        fprintf(c->out, "\n");
    } else emit_notes(c, i);
    // proven provenance and the hardware register touched
    if (f & 1) snprintf(tag, sizeof tag, "exécuté ×%u%s", c->hits[i], (f & 4) ? " (chemin forcé)" : "");
    else if (f & 16) snprintf(tag, sizeof tag, "suspect");
    else snprintf(tag, sizeof tag, "statique");
    DpMemOp mo; memset(&mo, 0, sizeof mo);
    uint8_t w[16]; window(c, i, w, sizeof w);
    if (c->isa->mem_operand && c->isa->mem_operand(w, &mo) && (mo.mode == DP_AM_ABS || mo.mode == DP_AM_HIGH_IMM)) {
        const DpIoReg *r = reg_at(c, mo.addr);
        if (r) {
            size_t l = strlen(tag);
            snprintf(tag + l, sizeof tag - l, " ; registre %s (%s)%s", r->name, r->category,
                     mo.access == DP_MA_WRITE ? " écrit" : mo.access == DP_MA_READ ? " lu" : "");
        }
    }
    if (why) { size_t l = strlen(tag); snprintf(tag + l, sizeof tag - l, " ; [à relire] %s", why); review(c, i, why); (*n_review)++; }
    char hex[48]; hex[0] = 0;
    for (int b = 0; b < len; b++) snprintf(hex + b * 3, sizeof hex - (size_t)b * 3, "%02x ", c->rom[i + (size_t)b]);
    fprintf(c->out, "    %02x:%04x  %-18s %-28s ; %s\n", bank_of(c, i), c->cpu[i], hex, dl ? text : "(?)", tag);
    (*n_insn)++;
}

// a run of bytes that are not instructions
static size_t emit_data(Ctx *c, size_t i, uint64_t *n_data, uint64_t *n_unreached) {
    uint8_t f0 = c->flags[i];
    int is_data = (f0 & 8) != 0;
    size_t j = i;
    // class run: same data/unreached class, no instruction start, no label, no note
    while (j < c->size) {
        uint8_t f = c->flags[j];
        if (c->len[j] || (j > i && c->lab[j])) break;
        if (j > i && ((f & 8) != 0) != is_data) break;
        if (j > i && notes_first(key_of(bank_of(c, j), c->cpu[j])) < nnotes &&
            notes[notes_first(key_of(bank_of(c, j), c->cpu[j]))].key == key_of(bank_of(c, j), c->cpu[j])) break;
        if (j > i && ((!c->sys->linear && (c->cpu[j] & 0x3FFF) == 0) || (c->split && c->sys->linear && (j & 0xFFFF) == 0))) break;   // a bank (or split unit) boundary
        j++;
    }
    if (j == i) j = i + 1;
    emit_notes(c, i);
    if (c->sys->id[0] == 'g' && c->sys->id[1] == 'b' && i >= 0x100 && i < 0x150)
        fprintf(c->out, "; en-tête de la cartouche (logo, titre, type de mapper, tailles, sommes de contrôle)\n");
    fprintf(c->out, "; %02x:%04x  %zu octet%s %s\n", bank_of(c, i), c->cpu[i], j - i, j - i > 1 ? "s" : "",
            is_data ? "de données lues par le jeu" : "non atteints (ni exécutés ni lus)");
    for (size_t p = i; p < j;) {
        size_t run = 1;
        while (p + run < j && c->rom[p + run] == c->rom[p]) run++;
        if (run >= 32) {
            fprintf(c->out, "    %02x:%04x  ds %zu, $%02x\n", bank_of(c, p), c->cpu[p], run, c->rom[p]);
            p += run;
            continue;
        }
        size_t n = 16;
        if (n > j - p) n = j - p;
        // stop a line before a long constant run
        for (size_t q = 1; q < n; q++) {
            size_t r = 1;
            while (p + q + r < j && c->rom[p + q + r] == c->rom[p + q] && r < 32) r++;
            if (r >= 32) { n = q; break; }
        }
        fprintf(c->out, "    %02x:%04x  db ", bank_of(c, p), c->cpu[p]);
        for (size_t q = 0; q < n; q++) fprintf(c->out, "%s$%02x", q ? "," : "", c->rom[p + q]);
        fprintf(c->out, "\n");
        p += n;
    }
    if (is_data) *n_data += j - i; else *n_unreached += j - i;
    return j;
}


// --- where the coverage comes from -----------------------------------------------
static int is_png(const char *p) { size_t l = strlen(p); return l > 4 && !strcasecmp(p + l - 4, ".png"); }
static int exists(const char *p) { struct stat st; return !stat(p, &st) && S_ISREG(st.st_mode); }

// the newest `*SUFFIX` of dir that is a finished result (not a partial, a context or a version)
static int newest_in(const char *dir, const char *suffix, char *out, size_t n) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    time_t best = 0; int found = 0;
    for (struct dirent *e = readdir(d); e; e = readdir(d)) {
        size_t l = strlen(e->d_name), sl = strlen(suffix);
        if (l <= sl || strcmp(e->d_name + l - sl, suffix) || strstr(e->d_name, ".partial.") || strstr(e->d_name, ".ctx.")) continue;
        char p[1400]; snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(p, &st) || !S_ISREG(st.st_mode)) continue;
        if (!found || st.st_mtime > best) { best = st.st_mtime; snprintf(out, n, "%s", p); found = 1; }
    }
    closedir(d);
    return found;
}

// a finished campaign of this ROM: `<stem>.cov`, `<stem>.deepeel/*.cov`, then the map PNGs (their class vector)
static int find_coverage(const char *rom, char *out, size_t n) {
    char stem[1100], dir[1200];
    const char *dot = strrchr(rom, '.'), *sl = strrchr(rom, '/');
    snprintf(stem, sizeof stem, "%.*s", (int)(dot && (!sl || dot > sl) ? dot - rom : (ptrdiff_t)strlen(rom)), rom);
    snprintf(out, n, "%s.cov", stem);
    if (exists(out)) return 1;
    const char *base = strrchr(stem, '/'); base = base ? base + 1 : stem;
    snprintf(dir, sizeof dir, "%s.deepeel", stem);
    if (newest_in(dir, ".cov", out, n)) return 1;
    snprintf(dir, sizeof dir, "%s.deepeel", base);       // the campaign writes next to the working directory
    if (newest_in(dir, ".cov", out, n)) return 1;
    snprintf(out, n, "%s.map.png", stem);
    if (exists(out)) return 1;
    if (newest_in(dir, ".map.png", out, n)) return 1;
    return 0;
}

// no coverage yet: the whole normal campaign (live coverage window, build included); the listing comes on top
static int run_live_campaign(const char *rom) {
    char exe[1024];
    ssize_t l = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (l <= 0) return 0;
    exe[l] = 0;
    fprintf(stderr, "deepeel dasm: no coverage for %s, launching the campaign (live coverage); close it or let it finish\n", rom);
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) return 0;
    if (!pid) {
        execl(exe, exe, rom, "--live-coverage", (char *)NULL);
        _exit(127);
    }
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

// a map PNG: the class of every byte, as the coverage flags of the listing
static size_t load_png(Ctx *c, const char *path) {
    if (c->sys->linear) { fprintf(stderr, "deepeel dasm: a map PNG holds banked coverage only; give the .cov of this console\n"); return 0; }
    size_t len = 0;
    uint8_t *cv = (uint8_t *)dp_png_text(path, "dpCv", &len);
    if (!cv) { fprintf(stderr, "deepeel dasm: %s: PNG without a dpCv class vector\n", path); return 0; }
    DpBuf t; dp_buf_init(&t);
    int banks = (int)((c->size + 0x3FFF) / 0x4000);
    if (!dp_map_cv_to_text(cv, len, banks, &t)) { fprintf(stderr, "deepeel dasm: %s: dpCv does not match the ROM (%d banks)\n", path, banks); free(cv); return 0; }
    free(cv);
    size_t runs = 0;
    for (char *line = strtok((char *)t.p, "\n"); line; line = strtok(NULL, "\n")) {
        unsigned b, s, e; char cls[40];
        if (sscanf(line, "%u %x %x %39s", &b, &s, &e, cls) != 4) continue;
        uint8_t fl = !strcmp(cls, "code-natural") ? 1 : !strcmp(cls, "code-forced") ? 5 : !strcmp(cls, "code-static") ? 4 :
                     !strncmp(cls, "data-", 5) || !strcmp(cls, "table") ? 8 : 0;
        if (!fl) continue;
        unsigned win = b ? 0x4000u : 0u;
        for (unsigned a = s; a <= e; a++) {
            size_t i = (size_t)b * 0x4000 + (a - win);
            if (i < c->size) { c->flags[i] = fl; c->hits[i] = 1; runs++; }
        }
    }
    dp_buf_free(&t);
    return runs;
}

static void usage(void) {
    fprintf(stderr,
        "usage: deepeel dasm ROM [--cov FILE] [--console ID] [-o OUT.asm | --split DIR]   (default: --split <name>.dasm) [--notes FILE] [--review FILE]\n"
        "  full listing of the ROM in the machine's own ISA, classified by the coverage of an exploration\n"
        "  --cov     the .cov (or map .png) an exploration wrote; default: the ROM's .cov, then <stem>.deepeel/;\n            none found: the automatic campaign is launched with its live coverage window\n"
        "  --notes   human comments merged by address: `BB:AAAA ; comment` above a line, `BB:AAAA = name` renames a label\n"
        "  --split   one file per bank (DIR/bank_NN.asm) plus DIR/index.asm, instead of one listing\n  --review  writes the places a human should check, in the notes syntax\n"
        "  consoles: ");
    for (size_t i = 0; i < NSYS; i++) fprintf(stderr, "%s%s", i ? ", " : "", systems[i].id);
    fprintf(stderr, "\n");
}

int dp_dasm_main(int argc, char **argv) {
    const char *rom_path = NULL, *cov_path = NULL, *console = NULL, *out_path = NULL, *notes_path = NULL, *review_path = NULL, *split_dir = NULL;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--cov") && i + 1 < argc) cov_path = argv[++i];
        else if (!strcmp(argv[i], "--console") && i + 1 < argc) console = argv[++i];
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) out_path = argv[++i];
        else if (!strcmp(argv[i], "--split") && i + 1 < argc) split_dir = argv[++i];
        else if (!strcmp(argv[i], "--notes") && i + 1 < argc) notes_path = argv[++i];
        else if (!strcmp(argv[i], "--review") && i + 1 < argc) review_path = argv[++i];
        else if (argv[i][0] != '-' && !rom_path) rom_path = argv[i];
        else { usage(); return 2; }
    }
    if (!rom_path) { usage(); return 2; }
    char splitbuf[1100];
    if (!out_path && !split_dir) {          // `deepeel dasm ROM` alone: one file per bank in <name>.dasm/
        const char *sl = strrchr(rom_path, '/'), *base = sl ? sl + 1 : rom_path, *dot = strrchr(base, '.');
        snprintf(splitbuf, sizeof splitbuf, "%.*s.dasm", (int)(dot ? dot - base : (ptrdiff_t)strlen(base)), base);
        split_dir = splitbuf;
    }
    const Sys *sys = console ? sys_by_id(console) : sys_by_path(rom_path);
    if (!sys) { fprintf(stderr, "deepeel dasm: console unknown (extension or --console)\n"); usage(); return 2; }

    FILE *rf = fopen(rom_path, "rb");
    if (!rf) { fprintf(stderr, "deepeel dasm: cannot read %s\n", rom_path); return 1; }
    fseek(rf, 0, SEEK_END); long fsz = ftell(rf); fseek(rf, 0, SEEK_SET);
    uint8_t *file = malloc((size_t)fsz + 1);
    if (!file || fread(file, 1, (size_t)fsz, rf) != (size_t)fsz) { fclose(rf); fprintf(stderr, "deepeel dasm: short read\n"); return 1; }
    fclose(rf);
    size_t skip = 0;                                         // container header the cov indices do not count
    if (!strcmp(sys->id, "nes") && fsz > 16 && !memcmp(file, "NES\x1a", 4)) skip = 16 + ((file[6] & 4) ? 512 : 0);
    if (!strcmp(sys->id, "pce") && fsz % 8192 == 512) skip = 512;
    size_t size = (size_t)fsz - skip;
    if (!strcmp(sys->id, "nes") && skip && fsz > (long)skip + 16 * 1024) {   // PRG only: the CHR is not code
        size_t prg = (size_t)file[4] * 16384;
        if (prg && prg <= size) size = prg;
    }

    char covbuf[1100];
    if (!cov_path) {
        if (!find_coverage(rom_path, covbuf, sizeof covbuf)) {
            if (!run_live_campaign(rom_path) || !find_coverage(rom_path, covbuf, sizeof covbuf)) {
                fprintf(stderr, "deepeel dasm: no coverage found for %s even after the campaign\n", rom_path);
                return 1;
            }
        }
        cov_path = covbuf;
    }
    Ctx c; memset(&c, 0, sizeof c);
    c.sys = sys; c.isa = sys->isa(); c.plat = sys->plat ? sys->plat() : NULL;
    c.rom = file + skip; c.size = size; c.window = sys->window;
    c.flags = calloc(size, 1); c.hits = calloc(size, sizeof *c.hits); c.cpu = calloc(size, sizeof *c.cpu);
    c.len = calloc(size, 1); c.lab = calloc(size, 1); c.xrefs = calloc(size, sizeof *c.xrefs); c.xfirst = calloc(size, sizeof *c.xfirst);
    if (!c.flags || !c.hits || !c.cpu || !c.len || !c.lab || !c.xrefs || !c.xfirst) { fprintf(stderr, "deepeel dasm: out of memory\n"); return 1; }

    uint64_t lines = 0;
    if (is_png(cov_path)) lines = load_png(&c, cov_path);
    else {
        FILE *cf = fopen(cov_path, "r");
        if (!cf) { fprintf(stderr, "deepeel dasm: cannot read %s\n", cov_path); return 1; }
        char line[256];
        while (fgets(line, sizeof line, cf)) {
            unsigned bank, off, fl, hits = 1;
            if (line[0] == '#' || sscanf(line, "%x %x %x %u", &bank, &off, &fl, &hits) < 3) continue;
            size_t i = sys->linear ? (size_t)off : ((size_t)bank << 14) | (off & 0x3FFFu);
            if (!sys->linear && (off >> 14) == bank) i = off;
            if (i >= size) continue;
            c.flags[i] |= (uint8_t)fl; c.hits[i] = hits; lines++;
            if (fl & 32) c.has_start = 1;
            if (!sys->linear && bank && (off >> 14) != bank) c.window = off & ~0x3FFFu;
        }
        fclose(cf);
    }
    if (!lines) { fprintf(stderr, "deepeel dasm: %s holds no coverage line\n", cov_path); return 1; }
    uint32_t base = sys->linear ? (!strcmp(sys->id, "ws") ? (uint32_t)(0x100000u - size) : 0) : 0;
    for (size_t i = 0; i < size; i++)
        c.cpu[i] = sys->linear ? base + (uint32_t)i
                 : !c.window ? (uint32_t)(i & 0xFFFF)
                 : i < 0x4000 ? (uint32_t)i : c.window + (uint32_t)(i & 0x3FFF);

    if (notes_path && !load_notes(notes_path)) return 1;
    c.out = out_path && !split_dir ? fopen(out_path, "w") : stdout;
    if (!c.out) { fprintf(stderr, "deepeel dasm: cannot write %s\n", out_path); return 1; }
    if (review_path && !(c.review = fopen(review_path, "w"))) { fprintf(stderr, "deepeel dasm: cannot write %s\n", review_path); return 1; }
    if (c.review) fprintf(c.review, "# deepeel dasm --review : lieux à relire, syntaxe du fichier --notes\n"
                                    "# `BB:AAAA ; texte` = commentaire au-dessus de la ligne, `BB:AAAA = nom` = nom d'étiquette\n");

    pass_structure(&c);

    c.split = split_dir;
    if (split_dir) {
        mkdir(split_dir, 0777);
        char ip[1300]; snprintf(ip, sizeof ip, "%s/index.asm", split_dir);
        c.out = fopen(ip, "w");
        if (!c.out) { fprintf(stderr, "deepeel dasm: cannot write %s\n", ip); return 1; }
    }
    fprintf(c.out,
        "; deepeel dasm — %s — %s (ISA %s), %zu octets\n"
        "; Listing de lecture : rien n'est assemblé ni exécuté. Chaque octet de la ROM apparaît une fois.\n"
        "; Classement d'après la couverture %s (%llu lignes) : instruction = code prouvé (exécuté, ou atteint par le flot statique),\n"
        ";   db = données lues par le jeu ou octets que rien n'a atteints, ds = remplissage.\n"
        "; Les nombres de passages sont des observations de l'outil (machine concrète, RAM à zéro), pas des mesures de matériel.\n"
        "; Les octets « non atteints » ne sont pas prouvés inutiles : l'exploration ne les a pas vus.\n"
        "; Les commentaires `;; ` viennent du fichier de notes ; `[à relire]` marque ce qu'un humain doit confirmer.\n"
        "; Adresses affichées : banque:adresse CPU ; les étiquettes ne sont posées que pour les cibles résolues dans la même banque ou la banque 0.\n",
        rom_path, sys->id, c.isa->name, size, cov_path, (unsigned long long)lines);


    uint64_t n_insn = 0, n_review = 0, n_data = 0, n_unreached = 0;
    size_t i = 0, unit = sys->linear ? 0x10000 : 0x4000;
    FILE *index = NULL;
    if (split_dir) { index = c.out; fprintf(index, ";\n; un fichier par %s :\n", sys->linear ? "tranche de 64 Kio" : "banque de 16 Kio"); }
    size_t cur_unit = (size_t)-1;
    while (i < size) {
        if (split_dir && i / unit != cur_unit) {
            if (cur_unit != (size_t)-1) fclose(c.out);
            cur_unit = i / unit;
            char bp[1300]; snprintf(bp, sizeof bp, "%s/bank_%02zx.asm", split_dir, cur_unit);
            c.out = fopen(bp, "w");
            if (!c.out) { fprintf(stderr, "deepeel dasm: cannot write %s\n", bp); return 1; }
            fprintf(c.out, "; deepeel dasm — %s — %s %02zx (octets %zx-%zx de la ROM)\n", rom_path, sys->linear ? "tranche" : "banque", cur_unit, cur_unit * unit, cur_unit * unit + unit - 1);
            fprintf(index, ";   bank_%02zx.asm\n", cur_unit);
        }
        if (c.len[i]) { emit_instruction(&c, i, &n_insn, &n_review); i += c.len[i]; continue; }
        // a label at a data address (a table the code points at): its own line
        if (c.lab[i]) { char nm[96]; label_name(&c, i, nm, sizeof nm); fprintf(c.out, "\n%s:\n", nm); }
        i = emit_data(&c, i, &n_data, &n_unreached);
    }
    if (split_dir) { fclose(c.out); c.out = index; }
    fprintf(c.out, "\n; fin : %llu instructions, %llu octets de données lues, %llu octets non atteints, %llu lieux à relire\n",
            (unsigned long long)n_insn, (unsigned long long)n_data, (unsigned long long)n_unreached, (unsigned long long)n_review);
    if (out_path || split_dir) fclose(c.out);
    if (c.review) fclose(c.review);
    fprintf(stderr, "deepeel dasm: %llu instructions, %llu data bytes, %llu unreached bytes, %llu to review%s%s\n",
            (unsigned long long)n_insn, (unsigned long long)n_data, (unsigned long long)n_unreached, (unsigned long long)n_review,
            out_path || split_dir ? " -> " : "", split_dir ? split_dir : out_path ? out_path : "");
    return 0;
}
