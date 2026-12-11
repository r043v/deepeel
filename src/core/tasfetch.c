/* tasvideos_fetch: download every TASVideos movie (publications + submissions) of a game, in C.
 *   deepeel tasfetch GAME_ID|NNNG|URL OUT_DIR [--list] [--max N]
 * Pages come through `curl -sL` (retried: the site answers 503 under load); zip archives are unpacked with
 * zlib (stored/deflate).  Each movie goes in its own fresh sub-directory of OUT_DIR; an existing one is skipped.
 * Prints the --tas arguments for deepeel.  Downloads are untrusted data: only base names of known movie
 * extensions are written, never an archive path.  Linked into deepeel (zlib). */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "shquote.h"
#include <zlib.h>

static const char *EXT[] = {".vbm", ".bk2", ".bkm", ".gbm", ".fm2", ".gmv", ".fm3", ".mc2", ".mmv", ".r08", ".lsmv", ".smv", 0};

static unsigned char *fetch(const char *url, size_t *len) {
    char cmd[1400], qu[1100]; snprintf(cmd, sizeof cmd, "curl -sSL --fail -A deepeel-tasfetch/3 --max-time 120 %s", dp_shquote(url, qu, sizeof qu));
    for (int t = 0; t < 6; t++) {
        FILE *p = dp_popen(cmd, "r"); if (!p) return 0;
        size_t cap = 1 << 16, n = 0, r; unsigned char *b = malloc(cap);
        while ((r = fread(b + n, 1, cap - n, p)) > 0) { n += r; if (n == cap) b = realloc(b, cap *= 2); }
        if (pclose(p) == 0 && n) { *len = n; return b; }
        free(b); sleep(2u * (t + 1));
    }
    return 0;
}

static int is_movie(const char *n) {
    size_t l = strlen(n);
    for (const char **e = EXT; *e; e++) { size_t k = strlen(*e); if (l >= k && !strcasecmp(n + l - k, *e)) return 1; }
    return 0;
}
static unsigned le16(const unsigned char *p) { return p[0] | p[1] << 8; }
static uint32_t le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* Unpack the movies of a zip held in memory into dir; optionally appends their paths to stdout as --tas arguments. */
static int unzip_movies(const unsigned char *z, size_t n, const char *dir, int emit) {
    if (n < 22) return 0;
    size_t e = n - 22; while (e > 0 && le32(z + e) != 0x06054b50u) e--;
    if (le32(z + e) != 0x06054b50u) return 0;
    unsigned count = le16(z + e + 10); size_t c = le32(z + e + 16); int got = 0;
    for (unsigned i = 0; i < count && c + 46 <= n && le32(z + c) == 0x02014b50u; i++) {
        unsigned method = le16(z + c + 10), nl = le16(z + c + 28), xl = le16(z + c + 30), cl = le16(z + c + 32);
        uint32_t csz = le32(z + c + 20), usz = le32(z + c + 24); size_t lh = le32(z + c + 42);
        char name[512]; if (nl >= sizeof name) nl = sizeof name - 1; memcpy(name, z + c + 46, nl); name[nl] = 0;
        c += 46 + nl + xl + cl;
        const char *base = strrchr(name, '/'); base = base ? base + 1 : name;
        if (!*base || !is_movie(base) || strstr(base, "..") || lh + 30 > n) continue;
        size_t data = lh + 30 + le16(z + lh + 26) + le16(z + lh + 28);
        if (data + csz > n || usz > (256u << 20)) continue;
        unsigned char *o = malloc(usz ? usz : 1); int ok = 0;
        if (method == 0 && csz == usz) { memcpy(o, z + data, usz); ok = 1; }
        else if (method == 8) { z_stream s = {0}; if (inflateInit2(&s, -15) == Z_OK) {
            s.next_in = (Bytef *)(z + data); s.avail_in = csz; s.next_out = o; s.avail_out = usz;
            ok = inflate(&s, Z_FINISH) == Z_STREAM_END; inflateEnd(&s); } }
        if (ok) { char fp[1024]; snprintf(fp, sizeof fp, "%s/%s", dir, base); FILE *f = fopen(fp, "wb");
            if (f) { fwrite(o, 1, usz, f); fclose(f); if (emit) printf("--tas %s ", fp); got++; } }
        free(o);
    }
    return got;
}


static void norm(const char *in, char *out, size_t cap) {   /* lower-case alphanumerics, single spaces */
    size_t k = 0; int sp = 0;
    for (; *in && k + 2 < cap; in++) {
        if (isalnum((unsigned char)*in)) { if (sp && k) out[k++] = ' '; sp = 0; out[k++] = (char)tolower((unsigned char)*in); }
        else sp = 1;
    }
    out[k] = 0;
}
static const char *system_of(const char *rom) {
    static const struct { const char *e, *s; } T[] = { {".gb","GB"}, {".gbc","GBC"}, {".nes","NES"}, {".sms","SMS"}, {".gg","GG"},
        {".pce","PC Engine"}, {".md","Genesis"}, {".gen","Genesis"}, {".smd","Genesis"}, {".sfc","SNES"}, {".smc","SNES"}, {0,0} };
    const char *dot = strrchr(rom, '.'); if (!dot) return "";
    for (int i = 0; T[i].e; i++) if (!strcasecmp(dot, T[i].e)) return T[i].s;
    return "";
}
static void urlenc(const char *in, char *out, size_t cap) {
    size_t k = 0; for (; *in && k + 4 < cap; in++) {
        if (isalnum((unsigned char)*in)) out[k++] = *in; else k += (size_t)sprintf(out + k, "%%%02X", (unsigned char)*in); }
    out[k] = 0;
}
/* Game ids whose TASVideos name equals the ROM's title (file name without extension and "(...)" tags). */
static const char *g_system, *g_game;   /* --system / --game overrides of the ROM-derived lookup */
static int games_of_rom(const char *rom, long *ids, int max) {
    const char *b = strrchr(rom, '/'); b = b ? b + 1 : rom;
    char raw[256], title[256], q[800], url[1024]; size_t k = 0;
    for (int depth = 0; *b && k + 1 < sizeof raw; b++) { if (*b == '(') depth++; else if (*b == ')') { if (depth) depth--; } else if (!depth) raw[k++] = *b; }
    raw[k] = 0; char *dot = strrchr(raw, '.'); if (dot) *dot = 0;
    if (g_game) snprintf(raw, sizeof raw, "%s", g_game);
    norm(raw, title, sizeof title);
    urlenc(raw, q, sizeof q); char sys[128]; urlenc(g_system ? g_system : system_of(rom), sys, sizeof sys);
    snprintf(url, sizeof url, "https://tasvideos.org/Games/List?SearchTerms=%s&System=%s", q, sys);
    size_t n; unsigned char *h = fetch(url, &n); if (!h) return 0;
    h = realloc(h, n + 1); h[n] = 0; int c = 0;
    for (const char *p = (char *)h; (p = strstr(p, "href=\"/")); p += 7) {
        char *end; long v = strtol(p + 7, &end, 10);
        if (end == p + 7 || *end != 'G' || end[1] != '"') continue;
        const char *gt = strchr(end, '>'), *lt = gt ? strchr(gt, '<') : 0; if (!lt) continue;
        char name[256], nn[256]; size_t l = (size_t)(lt - gt - 1); if (l >= sizeof name) l = sizeof name - 1;
        memcpy(name, gt + 1, l); name[l] = 0; norm(name, nn, sizeof nn);
        int dup = 0; for (int i = 0; i < c; i++) dup |= ids[i] == v;
        if (!strcmp(nn, title) && !dup && c < max) ids[c++] = v;
    }
    free(h); fprintf(stderr, "ROM title '%s': %d game id(s) from the Games list\n", title, c);
    return c;
}

/* Collect distinct numbers N of every href="/NNN<suffix>" in html. */
static int ids_of(const char *html, char suffix, long *ids, int max) {
    int k = 0;
    for (const char *p = html; (p = strstr(p, "href=\"/")); p += 7) {
        char *end; long v = strtol(p + 7, &end, 10);
        if (end == p + 7 || *end != suffix || end[1] != '"') continue;
        int dup = 0; for (int i = 0; i < k; i++) dup |= ids[i] == v;
        if (!dup && k < max) ids[k++] = v;
    }
    return k;
}

static int ids_merge(const char *html, char suffix, long *ids, int have, int max) {
    long tmp[4096]; int k = ids_of(html, suffix, tmp, 4096);
    for (int i = 0; i < k; i++) { int dup = 0; for (int j = 0; j < have; j++) dup |= ids[j] == tmp[i]; if (!dup && have < max) ids[have++] = tmp[i]; }
    return have;
}

/* `deepeel tasfetch --search TERMS [--system S]`: list the Games-list entries matching TERMS (id, name, URL). */
static int search_games(const char *terms, const char *system) {
    char q[800], sys[128], url[1024]; urlenc(terms, q, sizeof q); urlenc(system ? system : "", sys, sizeof sys);
    snprintf(url, sizeof url, "https://tasvideos.org/Games/List?SearchTerms=%s&System=%s", q, sys);
    size_t n; unsigned char *h = fetch(url, &n); if (!h) { fprintf(stderr, "game search failed\n"); return 1; }
    h = realloc(h, n + 1); h[n] = 0;
    long seen[512]; int c = 0;
    for (const char *p = (char *)h; (p = strstr(p, "href=\"/")); p += 7) {
        char *end; long v = strtol(p + 7, &end, 10);
        if (end == p + 7 || *end != 'G' || end[1] != '"') continue;
        const char *gt = strchr(end, '>'), *lt = gt ? strchr(gt, '<') : 0; if (!lt) continue;
        gt++; while (gt < lt && isspace((unsigned char)*gt)) gt++;
        const char *e = lt; while (e > gt && isspace((unsigned char)e[-1])) e--;
        if (e == gt) continue;
        int dup = 0; for (int i = 0; i < c; i++) dup |= seen[i] == v;
        if (dup || c >= 512) continue;
        seen[c++] = v; printf("%ldG  %.*s   https://tasvideos.org/%ldG\n", v, (int)(e - gt), gt, v);
    }
    free(h); return 0;
}

int dp_tasfetch_command(int argc, char **argv) {   /* argv: deepeel tasfetch GAME OUT [--list] [--max N] */
    const char *target = 0, *out = 0, *search = 0, *gidlist = 0; int list = 0, mx = 1 << 30;
    g_system = g_game = 0;
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--search") && i + 1 < argc) search = argv[++i];
        else if (!strcmp(argv[i], "--system") && i + 1 < argc) g_system = argv[++i];
        else if (!strcmp(argv[i], "--game") && i + 1 < argc) g_game = argv[++i];
        else if (!strcmp(argv[i], "--game-id") && i + 1 < argc) gidlist = argv[++i];
        else if (!strcmp(argv[i], "--list")) list = 1;
        else if (!strcmp(argv[i], "--max") && i + 1 < argc) mx = atoi(argv[++i]);
        else if (!target) target = argv[i]; else if (!out) out = argv[i];
    }
    if (search) return search_games(search, g_system);
    if (!target || !out) { fprintf(stderr, "usage: deepeel tasfetch GAME_ID|NNNG|URL|ROM OUT_DIR [--game-id N[,N]] [--game NAME] [--system S] [--list] [--max N]\n       deepeel tasfetch --search TERMS [--system S]\n"); return 2; }
    long gids[16]; int ng = 0;
    for (const char *g = gidlist; g && *g && ng < 16;) { char *e; long v = strtol(g, &e, 10); if (e == g) break; gids[ng++] = v; g = *e == ',' ? e + 1 : e; }
    if (ng) { /* explicit ids: no lookup */ }
    else if (access(target, R_OK) == 0) ng = games_of_rom(target, gids, 16);
    else { const char *d = target; while (*d && !isdigit((unsigned char)*d)) d++; long g = strtol(d, 0, 10); if (g > 0) gids[ng++] = g; }
    if (!ng) { fprintf(stderr, "no TASVideos game found for '%s'\n", target); return 2; }
    static long mids[4096], sids[4096]; char url[256]; size_t n; int nm = 0, ns = 0;
    for (int gi = 0; gi < ng; gi++) { long gid = gids[gi]; unsigned char *h;
    snprintf(url, sizeof url, "https://tasvideos.org/%ldG", gid);
    h = fetch(url, &n);
    if (h) { h = realloc(h, n + 1); h[n] = 0; nm = ids_merge((char *)h, 'M', mids, nm, 4096); free(h); }
    else fprintf(stderr, "game page %ldG failed\n", gid);
    snprintf(url, sizeof url, "https://tasvideos.org/Subs-List?GameId=%ld", gid);
    h = fetch(url, &n);
    if (h) { h = realloc(h, n + 1); h[n] = 0; ns = ids_merge((char *)h, 'S', sids, ns, 4096); free(h); }
    else fprintf(stderr, "Subs-List failed\n");
    fprintf(stderr, "%d publication(s), %d submission(s)\n", nm, ns);
    }
    if (list) { for (int i = 0; i < nm; i++) fprintf(stderr, "  %ldM\n", mids[i]); for (int i = 0; i < ns; i++) fprintf(stderr, "  %ldS\n", sids[i]); return 0; }
    mkdir(out, 0755);
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < (pass ? ns : nm) && mx > 0; i++, mx--) {
        long id = pass ? sids[i] : mids[i]; char dir[1024];
        snprintf(dir, sizeof dir, "%s/%ld%c", out, id, pass ? 'S' : 'M');
        if (mkdir(dir, 0755) && errno == EEXIST) { fprintf(stderr, "  %ld%c: already there, skipped\n", id, pass ? 'S' : 'M'); continue; }
        snprintf(url, sizeof url, "https://tasvideos.org/%ld%c?handler=Download", id, pass ? 'S' : 'M');
        unsigned char *z = fetch(url, &n);
        if (!z) { fprintf(stderr, "  %ld%c: download failed\n", id, pass ? 'S' : 'M'); continue; }
        if (!unzip_movies(z, n, dir, 1)) fprintf(stderr, "  %ld%c: no movie in archive\n", id, pass ? 'S' : 'M');
        free(z);
    }
    printf("\n");
    return 0;
}

/* Shared with tasdb.c: HTTP GET with retries, and movie extraction from a zip held in memory. */
unsigned char *dp_tas_http(const char *url, size_t *len) { return fetch(url, len); }
int dp_tas_unzip(const unsigned char *z, size_t n, const char *dir) { return unzip_movies(z, n, dir, 0); }
