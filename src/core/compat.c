// compat.c: `deepeel compat table` renders output/compat/results.jsonl (+ docs/compat_manual.json for the platforms
// without an automatic oracle) as the per-platform emulator tables of docs/COMPATIBILITE-MATRICE.fr.md
// (green / orange / red).  C port of the former tools/compat_table.py; its output was byte-identical.
#include "compat.h"
#include "desync/json.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GREEN "\xf0\x9f\x9f\xa2"
#define ORANGE "\xf0\x9f\x9f\xa0"
#define RED "\xf0\x9f\x94\xb4"

typedef struct { const char *sys, *emu, *id, *result; JVal *root; } Row;
typedef struct { const char *emu, *color; Row **rows; size_t nrows; char *detail; } Item;

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    size_t n = 0, cap = 1 << 16; char *p = malloc(cap + 1);
    for (size_t r; (r = fread(p + n, 1, cap - n, f)) > 0;) { n += r; if (n == cap) p = realloc(p, (cap *= 2) + 1); }
    fclose(f); p[n] = 0;
    return p;
}

// "diverged (frame N" with N <= 2 and "sustained" on GB/GBC: the shape of a start-state mismatch of the harness
static int inconclusive(const Row *r)
{
    if (strcmp(r->sys, "GB") && strcmp(r->sys, "GBC")) return 0;
    if (strncmp(r->result, "diverged (frame ", 16) || !isdigit((unsigned char)r->result[16])) return 0;
    return atol(r->result + 16) <= 2 && strstr(r->result, "sustained");
}

static const char *verdict(Row **rs, size_t n)
{
    size_t inc = 0;
    for (size_t i = 0; i < n; i++) inc += inconclusive(rs[i]);
    if (n && inc == n) return ORANGE;
    int ok = 0, bad = 0, sustained = 0;
    for (size_t i = 0; i < n; i++) {
        if (inc < n && inconclusive(rs[i])) continue;
        if (!strncmp(rs[i]->result, "match", 5)) ok++;
        if (!strncmp(rs[i]->result, "diverged", 8)) { bad++; if (strstr(rs[i]->result, "sustained")) sustained++; }
    }
    if (ok && !bad) return GREEN;
    if (bad && !ok) return sustained ? RED : ORANGE;
    return ORANGE;
}

// Byte length of the code points [from, to) of s (Python slices count code points, not bytes).
static const char *cp_skip(const char *s, size_t n) { while (n-- && *s) { s++; while ((*s & 0xc0) == 0x80) s++; } return s; }

static void cell(JBuf *o, const Row *r)
{
    const char *t = r->result;
    if (!strncmp(t, "match", 5)) {   // "match (xxx)" -> "id : S (xxx)"
        size_t n = strlen(t);
        jb_printf(o, "%s : S (%.*s)", r->id, (int)(n > 8 ? n - 8 : 0), t + 7);
    } else if (inconclusive(r)) {
        jb_printf(o, "%s : non concluant (\xc3\xa9" "cart d\xc3\xa8s la trame 1, \xc3\xa9tat de d\xc3\xa9part du harnais \xc3\xa0 confirmer)", r->id);
    } else if (strstr(t, ", screen ")) {
        const char *e = strstr(t, "screen ") + 7; size_t n = strlen(e);
        while (n && e[n - 1] == ')') n--;
        jb_printf(o, "%s : \xc3\xa9" "cran %.*s", r->id, (int)n, e);
    } else {
        const char *f = strstr(t, "frame "), *b = strstr(t, " byte(s) differ, ");
        if (f && b && isdigit((unsigned char)f[6]) && b > f + 6) {
            const char *d = b; while (d > f + 6 && isdigit((unsigned char)d[-1])) d--;
            const char *w = b + 17; size_t wl = 0; while (isalnum((unsigned char)w[wl]) || w[wl] == '_') wl++;
            if (d < b && wl) {
                jb_printf(o, "%s : diverge trame %ld (%.*s o., %.*s)", r->id, atol(f + 6), (int)(b - d), d, (int)wl, w);
                return;
            }
        }
        jb_printf(o, "%s : %.*s", r->id, (int)(cp_skip(t, 70) - t), t);
    }
}

static int by_sys(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }
static int by_emu(const void *a, const void *b) { return strcmp(((const Item *)a)->emu, ((const Item *)b)->emu); }   // stable below

int dp_compat_table(const char *root)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/output/compat/results.jsonl", root);
    char *text = slurp(path);
    if (!text) { fprintf(stderr, "compat table: cannot read %s\n", path); return 1; }
    Row *rows = NULL; size_t nrows = 0, rcap = 0;
    for (char *line = text, *nl; *line; line = nl ? nl + 1 : line + strlen(line)) {
        nl = strchr(line, '\n'); if (nl) *nl = 0;
        if (*line) {
            JVal *v = dpj_parse(line);
            if (v) {
                if (nrows == rcap) rows = realloc(rows, (rcap = rcap ? rcap * 2 : 256) * sizeof *rows);
                rows[nrows++] = (Row){ dpj_str(dpj_get(v, "sys"), ""), dpj_str(dpj_get(v, "emu"), ""), dpj_str(dpj_get(v, "id"), ""),
                                        dpj_str(dpj_get(v, "result"), ""), v };
            }
        }
        if (!nl) break;
    }
    snprintf(path, sizeof path, "%s/docs/compat_manual.json", root);
    char *mtext = slurp(path);
    JVal *manual = mtext ? dpj_parse(mtext) : NULL;
    const size_t nmanual = manual ? manual->n : 0;

    const char **systems = malloc((nrows + nmanual + 1) * sizeof *systems); size_t nsys = 0;
    for (size_t i = 0; i < nrows + nmanual; i++) {
        const char *s = i < nrows ? rows[i].sys : dpj_str(dpj_get(dpj_at(manual, i - nrows), "sys"), "");
        size_t k = 0; while (k < nsys && strcmp(systems[k], s)) k++;
        if (k == nsys) systems[nsys++] = s;
    }
    qsort(systems, nsys, sizeof *systems, by_sys);

    JBuf o = { 0 };
    static const char *const header[] = {
    "# Matrice de compatibilité : émulateurs d'enregistrement, par plateforme",
    "",
    "Généré par `deepeel compat table` d'après `tools/compat_matrix.py` (rejeu des films TASVideos locaux contre l'émulateur source). Observations de l'outil (RAM à zéro, profils `profiles/compat`), **pas** des mesures de matériel.",
    "",
    "- 🟢 **S** : synchro confirmée contre l'émulateur réel (deux films concordants, ou le seul film disponible).",
    "- 🟠 : partielle (divergence tardive ou transitoire, résultats mêlés) ou **non établie** (pas d'oracle sur ce poste, ROM absente, film trop court).",
    "- 🔴 : désynchro franche (divergence soutenue ou dès les premières trames).",
    "",
    "**Critère d'écran** (`src/core/screencmp.h`, `desync run`) : quand les deux cœurs fournissent leur écran (cœurs BizHawk), le verdict vient de la comparaison trame par trame, pas de la RAM : une trame est « écartée » si au moins 5 % de ses pixels diffèrent de plus de 16 par canal (`--screen-pct`, `--screen-tol`). Moins de 3 trames écartées d'affilée et écran final égal : 🟢 (un octet de RAM qui diffère ne suffit pas) ; série de 3 à 29 qui se résorbe : 🟠 ; 30 d'affilée ou écran encore écarté à la fin : 🔴. Seuils estimés par l'outil, à ajuster sur mesures.",
    "",
    "Un émulateur s'arrête après 2 synchros confirmées (au plus 3 essais). Les résultats « erreur » (autre version de ROM, format de film) ne comptent pas comme essai.",
    "",
        NULL };
    for (size_t i = 0; header[i]; i++) { jb_puts(&o, header[i]); jb_puts(&o, "\n"); }
    int first_line = 1; (void)first_line;
    for (size_t si = 0; si < nsys; si++) {
        const char *sys = systems[si];
        jb_printf(&o, "## %s\n\n| | \xc3\x89mulateur (r\xc3\xa9vision) | Films rejou\xc3\xa9s | D\xc3\xa9tail |\n|---|---|---|---|\n", sys);
        Item *items = NULL; size_t nitems = 0;
        // emulators of this system in first-seen order (the Python dict order)
        const char **emus = malloc((nrows + 1) * sizeof *emus); size_t nemus = 0;
        for (size_t i = 0; i < nrows; i++) {
            if (strcmp(rows[i].sys, sys)) continue;
            size_t k = 0; while (k < nemus && strcmp(emus[k], rows[i].emu)) k++;
            if (k == nemus) emus[nemus++] = rows[i].emu;
        }
        items = calloc(nemus + nmanual + 1, sizeof *items);
        for (size_t k = 0; k < nemus; k++) {
            Row **rs = malloc((nrows + 1) * sizeof *rs), **real = malloc((nrows + 1) * sizeof *real); size_t n = 0, nr = 0;
            for (size_t i = 0; i < nrows; i++) if (!strcmp(rows[i].sys, sys) && !strcmp(rows[i].emu, emus[k])) {
                rs[n++] = &rows[i];
                if (strncmp(rows[i].result, "error", 5)) real[nr++] = &rows[i];
            }
            JBuf d = { 0 };
            Item *it = &items[nitems++];
            it->emu = emus[k];
            if (nr) {
                it->color = verdict(real, nr); it->rows = real; it->nrows = nr;
                for (size_t i = 0; i < nr; i++) { if (i) jb_puts(&d, "; "); cell(&d, real[i]); }
            } else {
                it->color = ORANGE; it->rows = rs; it->nrows = n;
                const char *from = cp_skip(rs[0]->result, 7), *to = cp_skip(rs[0]->result, 90);
                jb_printf(&d, "non testable : %.*s", (int)(to - from), from);
            }
            it->detail = d.p ? d.p : strdup("");
        }
        for (size_t m = 0; m < nmanual; m++) {
            const JVal *e = dpj_at(manual, m);
            if (strcmp(dpj_str(dpj_get(e, "sys"), ""), sys)) continue;
            const char *c = dpj_str(dpj_get(e, "c"), "O");
            Item *it = &items[nitems++];
            it->emu = dpj_str(dpj_get(e, "emu"), "");
            it->color = *c == 'G' ? GREEN : *c == 'R' ? RED : ORANGE;
            it->detail = strdup(dpj_str(dpj_get(e, "note"), ""));
        }
        // stable sort by emulator name (insertion sort keeps the Python sorted() stability)
        for (size_t i = 1; i < nitems; i++) {
            Item x = items[i]; size_t j = i;
            while (j > 0 && by_emu(&items[j - 1], &x) > 0) { items[j] = items[j - 1]; j--; }
            items[j] = x;
        }
        for (size_t i = 0; i < nitems; i++) {
            jb_printf(&o, "| %s | %s | ", items[i].color, items[i].emu);
            if (!items[i].nrows) jb_puts(&o, "\xe2\x80\x94");
            for (size_t r = 0; r < items[i].nrows; r++) { if (r) jb_puts(&o, ", "); jb_puts(&o, items[i].rows[r]->id); }
            jb_printf(&o, " | %s |\n", items[i].detail);
        }
        jb_puts(&o, "\n");
    }
    snprintf(path, sizeof path, "%s/docs/COMPATIBILITE-MATRICE.fr.md", root);
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "compat table: cannot write %s\n", path); return 1; }
    size_t len = o.n; while (len && o.p[len - 1] == '\n') len--;   // "\n".join(out) ends with exactly one newline
    fwrite(o.p, 1, len, f); fputc('\n', f); fclose(f);
    return 0;
}

// ---- compat audit: J13 audit of docs/COUVERTURE.fr.md section 2.1 (C port of the former tools/audit_matrix.py) ----
// Parses the synthesis matrix, checks it is well-formed (9 cells per row, known symbols only), tallies
// done/partial/missing per platform and lists the open cells.  The marks are the document's own claims.
static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return s;
}

static int starts(const char *s, const char *p) { return !strncmp(s, p, strlen(p)); }

int dp_compat_audit(const char *doc, const char *dest)
{
    static const char *const PLAT[] = { "GB", "SMS/GG", "MSX", "NES", "PCE", "MD", "NGP" };
    enum { NPLAT = 7 };
    char *text = slurp(doc);
    if (!text) { fprintf(stderr, "compat audit: cannot read %s\n", doc); return 1; }
    char *start = strstr(text, "### 2.1 Matrice de synth\xc3\xa8se"), *end = start ? strstr(start, "**Norme**") : NULL;
    if (!start || !end) { fprintf(stderr, "compat audit: section 2.1 not found in %s\n", doc); return 1; }
    *end = 0;
    int tally[NPLAT][4] = { { 0 } };   // done, partial, missing, na
    JBuf open_cells = { 0 }, problems = { 0 };
    int rows = 0, nopen = 0, nprob = 0;
    for (char *line = start, *nl; line; line = nl ? nl + 1 : NULL) {
        nl = strchr(line, '\n'); if (nl) *nl = 0;
        if (!starts(line, "| ") || starts(line, "| #") || starts(line, "|---")) continue;
        char *cells[16]; int nc = 0;
        char *body = trim(line);
        if (*body == '|') body++;
        size_t bl = strlen(body); if (bl && body[bl - 1] == '|') body[bl - 1] = 0;
        for (char *c = body; c && nc < 16;) { char *bar = strchr(c, '|'); if (bar) *bar = 0; cells[nc++] = trim(c); c = bar ? bar + 1 : NULL; }
        rows++;
        if (nc != 9) { jb_printf(&problems, "- %s: %d cells, expected 9\n", nc ? cells[0] : "?", nc); nprob++; continue; }
        for (int p = 0; p < NPLAT; p++) {
            const char *v = cells[2 + p];
            int k;
            const char *slash = strchr(v, '/'); size_t first = slash ? (size_t)(slash - v) : strlen(v);
            int has_cross_first = 0; for (size_t i = 0; i + 2 < first + 1 && i < first; i++) if (!strncmp(v + i, "\xe2\x9c\x97", 3)) has_cross_first = 1;
            if (starts(v, "\xe2\x9c\x85") || (strstr(v, "\xe2\x9c\x85") && !has_cross_first && !starts(v, "\xe2\x97\x90"))) k = 0;
            else if (starts(v, "\xe2\x97\x90")) k = 1;
            else if (starts(v, "\xe2\x9c\x97")) k = 2;
            else if (starts(v, "\xe2\x80\x94")) k = 3;
            else { jb_printf(&problems, "- %s %s: unknown mark '%s'\n", cells[0], PLAT[p], v); nprob++; continue; }
            tally[p][k]++;
            if (k == 1 || k == 2) { jb_printf(&open_cells, "| %s | %s | %s | %s |\n", cells[0], cells[1], PLAT[p], v); nopen++; }
        }
        if (!nl) break;
    }
    JBuf o = { 0 };
    jb_printf(&o, "# Audit de la matrice \xc2\xa7" "2.1\n\nG\xc3\xa9n\xc3\xa9r\xc3\xa9 par `deepeel compat audit` \xc3\xa0 partir de `docs/COUVERTURE.fr.md`. Les marques\n"
                  "sont les affirmations du document ; ce script en audite la forme et les totaux, il ne\nremesure pas l'outil.\n\n"
                  "%d lignes de technique, %d plateformes.\n\n| Plateforme | \xe2\x9c\x85 fait | \xe2\x97\x90 partiel | \xe2\x9c\x97 absent | \xe2\x80\x94 sans objet |\n|---|---|---|---|---|\n", rows, NPLAT);
    for (int p = 0; p < NPLAT; p++) jb_printf(&o, "| %s | %d | %d | %d | %d |\n", PLAT[p], tally[p][0], tally[p][1], tally[p][2], tally[p][3]);
    jb_printf(&o, "\nCellules ouvertes (\xe2\x97\x90 ou \xe2\x9c\x97) : %d.\n\n| # | Technique | Plateforme | \xc3\x89tat |\n|---|---|---|---|\n", nopen);
    if (open_cells.p) jb_puts(&o, open_cells.p);
    if (nprob) jb_printf(&o, "\nProbl\xc3\xa8mes de forme : %d.\n%s", nprob, problems.p); else jb_puts(&o, "\nProbl\xc3\xa8mes de forme : aucun.\n");
    if (dest) {
        FILE *f = fopen(dest, "wb");
        if (!f) { fprintf(stderr, "compat audit: cannot write %s\n", dest); return 1; }
        fwrite(o.p, 1, o.n, f); fclose(f);
    }
    printf("%d rows, %d open cells, %d problems\n", rows, nopen, nprob);
    return nprob ? 1 : 0;
}

// ---- compat compare: cross-platform comparative table (C port of the former tools/compare_platforms.py) ----
// Walks campaign directories, reads every summary.json and renders one markdown row per ROM grouped by platform
// plus a per-platform aggregate.  Every field is best-effort: a missing one prints as an em dash.  The numbers are
// observations of the tool (concrete machine, zeroed RAM), never hardware measurements.
#include <dirent.h>
#include <sys/stat.h>

typedef struct { int plat; char *rom; int has[6]; double v[6]; size_t order; } CmpRow;   // size known inferred steps paths forks exec -> 0..5 (+ see below)
enum { C_SIZE, C_KNOWN, C_INFERRED, C_STEPS, C_PATHS, C_FORKS };   // exec bytes live in the extra row fields below
typedef struct { CmpRow r; int has_exec; double exec; } CmpFull;

static const char *const CMP_PLATFORMS[] = { "gb", "nes", "md", "sg", "sms", "gg", "msx", "pce", NULL };

static int cmp_platform(const char *path, const JVal *summary)
{
    // first path component equal to a platform or starting with "<platform>-"
    char *copy = strdup(path), *save = NULL;
    for (char *part = strtok_r(copy, "/\\", &save); part; part = strtok_r(NULL, "/\\", &save))
        for (int p = 0; CMP_PLATFORMS[p]; p++) {
            size_t n = strlen(CMP_PLATFORMS[p]);
            if (!strcmp(part, CMP_PLATFORMS[p]) || (!strncmp(part, CMP_PLATFORMS[p], n) && part[n] == '-')) { free(copy); return p; }
        }
    free(copy); (void)summary;
    return 99;   // unknown platform: sorted last, absent from the aggregate (its name is not printed by the Python tool either way)
}

static const JVal *num_of(const JVal *v) { return v && v->t == J_NUM ? v : NULL; }
static int truthy(const JVal *v) { return v && ((v->t == J_NUM && v->num != 0) || (v->t == J_STR && v->str && *v->str) || (v->t == J_BOOL && v->boolean)); }

static void fmt_int(JBuf *o, int has, double v)
{
    if (!has) { jb_puts(o, "\xe2\x80\x94"); return; }
    char digits[64]; snprintf(digits, sizeof digits, "%.0f", v < 0 ? -v : v);
    size_t n = strlen(digits);
    if (v < 0) jb_puts(o, "-");
    for (size_t i = 0; i < n; i++) { if (i && (n - i) % 3 == 0) jb_puts(o, " "); char c[2] = { digits[i], 0 }; jb_puts(o, c); }
}

static void fmt_pct(JBuf *o, int has, double v)
{
    if (!has) jb_puts(o, "\xe2\x80\x94"); else jb_printf(o, "%.1f %%", v);
}

static void walk_summaries(const char *dir, char ***paths, size_t *n, size_t *cap)
{
    DIR *d = opendir(dir);
    if (!d) return;
    char **names = NULL; size_t nn = 0, nc = 0;
    for (struct dirent *e; (e = readdir(d));) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (nn == nc) names = realloc(names, (nc = nc ? nc * 2 : 16) * sizeof *names);
        names[nn++] = strdup(e->d_name);
    }
    closedir(d);
    qsort(names, nn, sizeof *names, by_sys);
    for (size_t i = 0; i < nn; i++) {
        char full[2048]; snprintf(full, sizeof full, "%s/%s", dir, names[i]);
        struct stat st;
        if (stat(full, &st) == 0 && S_ISDIR(st.st_mode)) walk_summaries(full, paths, n, cap);
        else if (!strcmp(names[i], "summary.json")) {
            if (*n == *cap) *paths = realloc(*paths, (*cap = *cap ? *cap * 2 : 16) * sizeof **paths);
            (*paths)[(*n)++] = strdup(full);
        }
        free(names[i]);
    }
    free(names);
}

static int cmp_rows(const void *a, const void *b)
{
    const CmpFull *x = a, *y = b;
    if (x->r.plat != y->r.plat) return x->r.plat < y->r.plat ? -1 : 1;
    int c = strcmp(x->r.rom, y->r.rom);
    if (c) return c;
    return x->r.order < y->r.order ? -1 : x->r.order > y->r.order;
}

int dp_compat_compare(int argc, char **argv)
{
    const char *out_path = NULL; const char *dirs[64]; int nd = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--out") && i + 1 < argc) out_path = argv[++i];
        else if (nd < 64) dirs[nd++] = argv[i];
    }
    if (!nd) { fprintf(stderr, "usage: deepeel compat compare DIR... [--out FILE]\n"); return 2; }
    CmpFull *rows = NULL; size_t nrows = 0, rcap = 0;
    for (int d = 0; d < nd; d++) {
        char **paths = NULL; size_t np = 0, pc = 0;
        walk_summaries(dirs[d], &paths, &np, &pc);
        for (size_t i = 0; i < np; i++) {
            char *text = slurp(paths[i]);
            JVal *sum = text ? dpj_parse(text) : NULL;
            if (!sum) { fprintf(stderr, "compare_platforms: %s: unreadable summary\n", paths[i]); continue; }
            if (nrows == rcap) rows = realloc(rows, (rcap = rcap ? rcap * 2 : 32) * sizeof *rows);
            CmpFull *r = &rows[nrows]; memset(r, 0, sizeof *r); r->r.order = nrows++;
            r->r.plat = cmp_platform(paths[i], sum);
            const JVal *rom = dpj_get(sum, "rom"), *map = dpj_get(sum, "map"), *c = dpj_get(sum, "counters");
            const JVal *title = dpj_get(rom, "title");
            if (truthy(title) && title->t == J_STR) r->r.rom = strdup(title->str);
            else {   // basename of the summary's directory
                char *dup = strdup(paths[i]); char *slash = strrchr(dup, '/'); if (slash) *slash = 0;
                char *base = strrchr(dup, '/'); r->r.rom = strdup(base ? base + 1 : dup); free(dup);
            }
            const JVal *known = dpj_get(sum, "known_pct");
            if (!known || known->t == J_NULL) known = dpj_get(map, "known_pct");
            if (num_of(known)) { r->r.has[C_KNOWN] = 1; r->r.v[C_KNOWN] = known->num; }
            const JVal *size = dpj_get(rom, "size");
            if (!truthy(size)) size = dpj_get(rom, "bytes");
            if (!truthy(size)) { size = dpj_get(sum, "prg_size"); if (!size) size = dpj_get(sum, "rom_size"); }
            if (num_of(size)) { r->r.has[C_SIZE] = 1; r->r.v[C_SIZE] = size->num; }
            const JVal *inf = dpj_get(map, "inferred_pct"); if (!inf) inf = dpj_get(sum, "inferred_pct");
            if (num_of(inf)) { r->r.has[C_INFERRED] = 1; r->r.v[C_INFERRED] = inf->num; }
            const JVal *steps = dpj_get(c, "steps"), *paths_v = dpj_get(c, "paths");
            if (num_of(steps)) { r->r.has[C_STEPS] = 1; r->r.v[C_STEPS] = steps->num; }
            if (num_of(paths_v)) { r->r.has[C_PATHS] = 1; r->r.v[C_PATHS] = paths_v->num; }
            const JVal *forks = dpj_get(c, "forks");
            if (!truthy(forks)) forks = dpj_get(c, "forks_branch");
            if (num_of(forks)) { r->r.has[C_FORKS] = 1; r->r.v[C_FORKS] = forks->num; }
            const JVal *ex = dpj_get(c, "exec_bytes");
            if (num_of(ex)) { r->has_exec = 1; r->exec = ex->num; }
        }
    }
    if (!nrows) { fprintf(stderr, "compare_platforms: no summary.json found\n"); return 1; }
    qsort(rows, nrows, sizeof *rows, cmp_rows);
    JBuf o = { 0 };
    jb_puts(&o, "# Tableau comparatif des plateformes\n\nObservations de l'outil (machine concr\xc3\xa8te, RAM \xc3\xa0 z\xc3\xa9ro) \xe2\x80\x94 pas des mesures de mat\xc3\xa9riel. "
                "Les budgets diff\xc3\xa8rent d'une campagne \xc3\xa0 l'autre : le tableau compare ce qui a \xc3\xa9t\xc3\xa9 ex\xc3\xa9" "cut\xc3\xa9, pas la difficult\xc3\xa9 intrins\xc3\xa8que des plateformes.\n\nSources : ");
    for (int i = 0; i < nd; i++) jb_printf(&o, "%s`%s/`", i ? ", " : "", dirs[i]);
    jb_puts(&o, ".  G\xc3\xa9n\xc3\xa9r\xc3\xa9 par `deepeel compat compare`.\n");
    int cur = -1;
    for (size_t i = 0; i < nrows; i++) {
        const CmpFull *r = &rows[i];
        if (r->r.plat != cur) {
            cur = r->r.plat;
            jb_printf(&o, "\n## %s\n\n| ROM | taille | connu | inf\xc3\xa9r\xc3\xa9 | pas | courses | fourches | octets ex\xc3\xa9" "cut\xc3\xa9s |\n|---|---|---|---|---|---|---|---|\n",
                      cur < 8 ? CMP_PLATFORMS[cur] : "?");
        }
        jb_printf(&o, "| %s | ", r->r.rom);
        fmt_int(&o, r->r.has[C_SIZE], r->r.v[C_SIZE]); jb_puts(&o, " | ");
        fmt_pct(&o, r->r.has[C_KNOWN], r->r.v[C_KNOWN]); jb_puts(&o, " | ");
        fmt_pct(&o, r->r.has[C_INFERRED], r->r.v[C_INFERRED]); jb_puts(&o, " | ");
        fmt_int(&o, r->r.has[C_STEPS], r->r.v[C_STEPS]); jb_puts(&o, " | ");
        fmt_int(&o, r->r.has[C_PATHS], r->r.v[C_PATHS]); jb_puts(&o, " | ");
        fmt_int(&o, r->r.has[C_FORKS], r->r.v[C_FORKS]); jb_puts(&o, " | ");
        fmt_int(&o, r->has_exec, r->exec); jb_puts(&o, " |\n");
    }
    jb_puts(&o, "\n## Agr\xc3\xa9gat par plateforme\n\n| plateforme | ROMs | connu moyen |\n|---|---|---|\n");
    for (int p = 0; CMP_PLATFORMS[p]; p++) {
        int n = 0; double sum = 0;
        for (size_t i = 0; i < nrows; i++) if (rows[i].r.plat == p && rows[i].r.has[C_KNOWN]) { n++; sum += rows[i].r.v[C_KNOWN]; }
        if (n) jb_printf(&o, "| %s | %d | %.1f %% |\n", CMP_PLATFORMS[p], n, sum / n);
    }
    FILE *f = out_path ? fopen(out_path, "wb") : stdout;
    if (!f) { fprintf(stderr, "compare_platforms: cannot write %s\n", out_path); return 1; }
    fwrite(o.p, 1, o.n, f);
    if (out_path) fclose(f); else fflush(f);
    return 0;
}

int dp_compat_command(int argc, char **argv)
{
    if (argc >= 3 && !strcmp(argv[2], "table")) return dp_compat_table(argc >= 4 ? argv[3] : ".");
    if (argc >= 4 && !strcmp(argv[2], "audit")) return dp_compat_audit(argv[3], argc >= 5 ? argv[4] : NULL);
    if (argc >= 3 && !strcmp(argv[2], "compare")) return dp_compat_compare(argc - 3, argv + 3);
    fprintf(stderr, "usage: deepeel compat table [ROOT] | compat audit COUVERTURE.fr.md [OUT.md] | compat compare DIR... [--out FILE]\n");
    return 2;
}
