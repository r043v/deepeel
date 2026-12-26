/* tasdb: local TASVideos database built from the TASVideos API (https://tasvideos.org/api/index.html).
 *   deepeel tasdb sync  [--systems A,B] [--dir D]         systems, games (with ROM hashes), publications, submissions
 *   deepeel tasdb emu   ROM FRAMES                         emulator of the movie with that frame count (mandatory for TAS tooling)
 *   deepeel tasdb find  ROM [--fetch] [--dir D]            match the ROM by MD5/SHA-1, list (and download) its movies
 *   deepeel tasdb fetch GAME_ID [--dir D]                  download every movie of a game (publications AND submissions)
 * The database lives in a `tasdb/` directory next to the executable (override with --dir or DEEPEEL_TASDB):
 *   systems.tsv           id, code, name
 *   games/<SYS>.tsv       game id, version id, md5, sha1, region, version, ROM file name, game name
 *   pubs/<SYS>.tsv        publication id, game id, version id, frames, rerecords, emulator, created, movie file, title
 *   subs/<SYS>.tsv        submission id, publication id, game id, version id, status, frames, rerecords, emulator,
 *                         created, extension, ROM name, title
 *   movies/<game>/<id>M|S/  downloaded movie files
 * TSV fields never contain tab or newline (replaced by spaces).  Everything downloaded is untrusted data. */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "md5.h"
#include "sha1.h"
#include "neogeo_rom.h"
#include "saturn_image.h"
#include <strings.h>

unsigned char *dp_tas_http(const char *url, size_t *len);
int dp_tas_unzip(const unsigned char *z, size_t n, const char *dir);

/* ---- minimal JSON DOM ---- */
typedef struct J { char t; char *s; double n; struct J *kids; char **keys; int nk, cap; } J;   /* t: o a s n b 0 */
static void jfree(J *j) { if (!j) return; for (int i = 0; i < j->nk; i++) { jfree(&j->kids[i]); free(j->keys ? j->keys[i] : 0); } free(j->kids); free(j->keys); free(j->s); }
static void jpush(J *p, char *key, J v) {
    if (p->nk == p->cap) { p->cap = p->cap ? p->cap * 2 : 8; p->kids = realloc(p->kids, (size_t)p->cap * sizeof *p->kids); p->keys = realloc(p->keys, (size_t)p->cap * sizeof *p->keys); }
    p->kids[p->nk] = v; p->keys[p->nk++] = key;
}
static void jws(const char **p) { while (**p == ' ' || **p == '\t' || **p == '\n' || **p == '\r') (*p)++; }
static char *jstr(const char **p) {   /* at opening quote; handles \uXXXX (BMP -> UTF-8) */
    size_t cap = 32, n = 0; char *o = malloc(cap); (*p)++;
    while (**p && **p != '"') {
        unsigned c = (unsigned char)*(*p)++;
        if (c == '\\') { c = (unsigned char)*(*p)++;
            switch (c) { case 'n': c = '\n'; break; case 't': c = '\t'; break; case 'r': c = '\r'; break; case 'b': c = '\b'; break; case 'f': c = '\f'; break;
                case 'u': { char h[5] = {0}; memcpy(h, *p, 4); *p += 4; c = (unsigned)strtoul(h, 0, 16); break; } default: break; } }
        if (n + 4 >= cap) o = realloc(o, cap *= 2);
        if (c < 0x80) o[n++] = (char)c;
        else if (c < 0x800) { o[n++] = (char)(0xC0 | c >> 6); o[n++] = (char)(0x80 | (c & 63)); }
        else { o[n++] = (char)(0xE0 | c >> 12); o[n++] = (char)(0x80 | ((c >> 6) & 63)); o[n++] = (char)(0x80 | (c & 63)); }
    }
    if (**p == '"') (*p)++;
    o[n] = 0; return o;
}
static int jval(const char **p, J *out, int depth) {
    memset(out, 0, sizeof *out); jws(p);
    if (depth > 64) return 0;
    if (**p == '{' || **p == '[') {
        char close = **p == '{' ? '}' : ']'; out->t = **p == '{' ? 'o' : 'a'; (*p)++; jws(p);
        if (**p == close) { (*p)++; return 1; }
        for (;;) { char *k = 0; jws(p);
            if (out->t == 'o') { if (**p != '"') return 0; k = jstr(p); jws(p); if (*(*p)++ != ':') { free(k); return 0; } }
            J v; if (!jval(p, &v, depth + 1)) { free(k); return 0; }
            jpush(out, k, v); jws(p);
            if (**p == ',') { (*p)++; continue; }
            if (**p == close) { (*p)++; return 1; }
            return 0; }
    }
    if (**p == '"') { out->t = 's'; out->s = jstr(p); return 1; }
    if (!strncmp(*p, "true", 4)) { out->t = 'b'; out->n = 1; *p += 4; return 1; }
    if (!strncmp(*p, "false", 5)) { out->t = 'b'; *p += 5; return 1; }
    if (!strncmp(*p, "null", 4)) { out->t = '0'; *p += 4; return 1; }
    char *e; out->n = strtod(*p, &e); if (e == *p) return 0; out->t = 'n'; *p = e; return 1;
}
static J *jget(const J *o, const char *k) { if (o->t == 'o') for (int i = 0; i < o->nk; i++) if (!strcmp(o->keys[i], k)) return &o->kids[i]; return 0; }
static const char *jtext(const J *o, const char *k) { J *v = jget(o, k); return v && v->t == 's' ? v->s : ""; }
static long jint(const J *o, const char *k) { J *v = jget(o, k); return v && (v->t == 'n') ? (long)v->n : 0; }

/* ---- directories ---- */
static char root[PATH_MAX];
static void mk(const char *sub) { char p[PATH_MAX + 64]; snprintf(p, sizeof p, "%s%s%s", root, *sub ? "/" : "", sub); mkdir(p, 0755); }
static void set_root(const char *dir) {
    if (dir) { snprintf(root, sizeof root, "%s", dir); }
    else if (getenv("DEEPEEL_TASDB")) snprintf(root, sizeof root, "%s", getenv("DEEPEEL_TASDB"));
    else { char exe[PATH_MAX]; ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
        if (n > 0) { exe[n] = 0; char *s = strrchr(exe, '/'); if (s) *s = 0; snprintf(root, sizeof root, "%s/tasdb", exe); } else snprintf(root, sizeof root, "tasdb"); }
    mk(""); mk("games"); mk("pubs"); mk("subs"); mk("movies");
}
static void clean(const char *s, FILE *f) { for (; *s; s++) fputc(*s == '\t' || *s == '\n' || *s == '\r' ? ' ' : *s, f); }
static void field(FILE *f, const char *s) { clean(s, f); fputc('\t', f); }

/* One API page. Returns the parsed array (caller jfree) or 0. */
static int api_page(const char *path, const char *query, int page, J *out, char **buf) {
    char url[1024]; size_t n;
    snprintf(url, sizeof url, "https://tasvideos.org/api/v1/%s?%sPageSize=100&CurrentPage=%d", path, query, page);
    unsigned char *b = dp_tas_http(url, &n); if (!b) return 0;
    b = realloc(b, n + 1); b[n] = 0; const char *p = (char *)b;
    if (!jval(&p, out, 0) || out->t != 'a') { free(b); return 0; }
    *buf = (char *)b; return 1;
}

static int sync_system(const char *code) {
    char path[PATH_MAX + 64], q[160]; FILE *f; int total;
    snprintf(q, sizeof q, "Systems=%s&", code);
    /* games + versions (ROM hashes) */
    snprintf(path, sizeof path, "%s/games/%s.tsv.part", root, code); f = fopen(path, "w"); if (!f) return 0; total = 0;
    for (int page = 1;; page++) {
        J a; char *b; if (!api_page("games", q, page, &a, &b)) { fclose(f); fprintf(stderr, "  %s games page %d failed\n", code, page); return 0; }
        for (int i = 0; i < a.nk; i++) { J *g = &a.kids[i]; long gid = jint(g, "id"); J *vs = jget(g, "versions"); if (gid < 0 || !vs) continue;
            for (int k = 0; k < vs->nk; k++) { J *v = &vs->kids[k];
                fprintf(f, "%ld\t%ld\t", gid, jint(v, "id")); field(f, jtext(v, "md5")); field(f, jtext(v, "sha1")); field(f, jtext(v, "region"));
                field(f, jtext(v, "version")); field(f, jtext(v, "name")); clean(jtext(g, "displayName"), f); fputc('\n', f); } }
        total += a.nk; int last = a.nk < 100; jfree(&a); free(b); if (last) break;
    }
    fclose(f); char fin[PATH_MAX + 64]; snprintf(fin, sizeof fin, "%s/games/%s.tsv", root, code); rename(path, fin);
    fprintf(stderr, "  %s: %d game(s)\n", code, total);
    /* publications */
    snprintf(path, sizeof path, "%s/pubs/%s.tsv.part", root, code); f = fopen(path, "w"); if (!f) return 0; total = 0;
    snprintf(q, sizeof q, "Systems=%s&ShowObsoleted=true&", code);
    for (int page = 1;; page++) {
        J a; char *b; if (!api_page("publications", q, page, &a, &b)) { fclose(f); fprintf(stderr, "  %s publications page %d failed\n", code, page); return 0; }
        for (int i = 0; i < a.nk; i++) { J *p = &a.kids[i];
            fprintf(f, "%ld\t%ld\t%ld\t%ld\t%ld\t", jint(p, "id"), jint(p, "gameId"), jint(p, "gameVersionId"), jint(p, "frames"), jint(p, "rerecordCount"));
            field(f, jtext(p, "emulatorVersion")); field(f, jtext(p, "createTimestamp")); field(f, jtext(p, "movieFileName")); clean(jtext(p, "title"), f); fputc('\n', f); }
        total += a.nk; int last = a.nk < 100; jfree(&a); free(b); if (last) break;
    }
    fclose(f); snprintf(fin, sizeof fin, "%s/pubs/%s.tsv", root, code); rename(path, fin);
    fprintf(stderr, "  %s: %d publication(s)\n", code, total);
    /* submissions (every status) */
    snprintf(path, sizeof path, "%s/subs/%s.tsv.part", root, code); f = fopen(path, "w"); if (!f) return 0; total = 0;
    snprintf(q, sizeof q, "Systems=%s&", code);
    for (int page = 1;; page++) {
        J a; char *b; if (!api_page("submissions", q, page, &a, &b)) { fclose(f); fprintf(stderr, "  %s submissions page %d failed\n", code, page); return 0; }
        for (int i = 0; i < a.nk; i++) { J *s = &a.kids[i];
            fprintf(f, "%ld\t%ld\t%ld\t%ld\t", jint(s, "id"), jint(s, "publicationId"), jint(s, "gameId"), jint(s, "gameVersionId"));
            field(f, jtext(s, "status")); fprintf(f, "%ld\t%ld\t", jint(s, "frames"), jint(s, "rerecordCount"));
            field(f, jtext(s, "emulatorVersion")); field(f, jtext(s, "createTimestamp")); field(f, jtext(s, "movieExtension"));
            field(f, jtext(s, "romName")); clean(jtext(s, "title"), f); fputc('\n', f); }
        total += a.nk; int last = a.nk < 100; jfree(&a); free(b); if (last) break;
    }
    fclose(f); snprintf(fin, sizeof fin, "%s/subs/%s.tsv", root, code); rename(path, fin);
    fprintf(stderr, "  %s: %d submission(s)\n", code, total);
    return 1;
}

static int cmd_sync(const char *only) {
    char url[128], path[PATH_MAX + 64]; size_t n;
    snprintf(url, sizeof url, "https://tasvideos.org/api/v1/systems");
    unsigned char *b = dp_tas_http(url, &n); if (!b) { fprintf(stderr, "systems: request failed\n"); return 1; }
    b = realloc(b, n + 1); b[n] = 0; const char *p = (char *)b; J a;
    if (!jval(&p, &a, 0) || a.t != 'a') { fprintf(stderr, "systems: bad JSON\n"); free(b); return 1; }
    snprintf(path, sizeof path, "%s/systems.tsv", root); FILE *f = fopen(path, "w");
    for (int i = 0; i < a.nk; i++) { fprintf(f, "%ld\t", jint(&a.kids[i], "id")); field(f, jtext(&a.kids[i], "code")); clean(jtext(&a.kids[i], "displayName"), f); fputc('\n', f); }
    fclose(f); int fails = 0;
    for (int i = 0; i < a.nk; i++) { const char *code = jtext(&a.kids[i], "code");
        if (only) { int hit = 0; for (const char *s = only; *s; ) { size_t l = strcspn(s, ","); if (l == strlen(code) && !strncasecmp(s, code, l)) hit = 1; s += l + (s[l] ? 1 : 0); } if (!hit) continue; }
        fprintf(stderr, "%s\n", code); if (!sync_system(code)) fails++; }
    jfree(&a); free(b); fprintf(stderr, "database: %s%s\n", root, fails ? " (some systems failed, rerun)" : ""); return fails != 0;
}

/* Calls cb for each line of <sub>/SYS.tsv whose tab field `col` equals val (case-insensitive). */
typedef void (*line_cb)(const char *sys, const char *line, void *u);
static int scan(const char *sub, int col, const char *val, line_cb cb, void *u) {
    char d[PATH_MAX + 64]; snprintf(d, sizeof d, "%s/%s", root, sub); int hits = 0;
    DIR *dir = opendir(d); if (!dir) return 0; struct dirent *e;
    while ((e = readdir(dir))) { size_t l = strlen(e->d_name); if (l < 5 || strcmp(e->d_name + l - 4, ".tsv")) continue;
        char fp[PATH_MAX + 300]; snprintf(fp, sizeof fp, "%s/%s", d, e->d_name); FILE *f = fopen(fp, "r"); if (!f) continue;
        char sys[64]; snprintf(sys, sizeof sys, "%.*s", (int)(l - 4 < 63 ? l - 4 : 63), e->d_name); char line[8192];
        while (fgets(line, sizeof line, f)) { const char *s = line;
            for (int c = 0; c < col && s; c++) { s = strchr(s, '\t'); if (s) s++; }
            if (!s) continue;
            size_t fl = strcspn(s, "\t\n");
            if (strlen(val) == fl && !strncasecmp(s, val, fl)) { cb(sys, line, u); hits++; } }
        fclose(f); }
    closedir(dir); return hits;
}
/* Calls cb for every line of <sub>/SYS.tsv (system filter applied by the callback). */
static int scan_all(const char *sub, line_cb cb, void *u) {
    char d[PATH_MAX + 64]; snprintf(d, sizeof d, "%s/%s", root, sub); int hits = 0;
    DIR *dir = opendir(d); if (!dir) return 0; struct dirent *e;
    while ((e = readdir(dir))) { size_t l = strlen(e->d_name); if (l < 5 || strcmp(e->d_name + l - 4, ".tsv")) continue;
        char fp[PATH_MAX + 300]; snprintf(fp, sizeof fp, "%s/%s", d, e->d_name); FILE *f = fopen(fp, "r"); if (!f) continue;
        char sys[64]; snprintf(sys, sizeof sys, "%.*s", (int)(l - 4 < 63 ? l - 4 : 63), e->d_name); char line[8192];
        while (fgets(line, sizeof line, f)) { cb(sys, line, u); hits++; }
        fclose(f); }
    closedir(dir); return hits;
}
static const char *col_of(const char *line, int col, char *out, size_t cap) {
    const char *s = line; for (int c = 0; c < col && s; c++) { s = strchr(s, '\t'); if (s) s++; }
    if (!s) { out[0] = 0; return out; } size_t l = strcspn(s, "\t\n"); if (l >= cap) l = cap - 1; memcpy(out, s, l); out[l] = 0; return out;
}

typedef struct { long gids[64]; int n; char *md5, *sha1; } Match;
static void on_game(const char *sys, const char *line, void *u) {
    Match *m = u; char gid[32], sha[64], md[64], name[256], ver[64]; (void)sys;
    col_of(line, 0, gid, sizeof gid); col_of(line, 3, sha, sizeof sha); col_of(line, 2, md, sizeof md);
    col_of(line, 6, name, sizeof name); col_of(line, 5, ver, sizeof ver);
    if (strcasecmp(sha, m->sha1) && strcasecmp(md, m->md5)) return;
    long g = atol(gid); for (int i = 0; i < m->n; i++) if (m->gids[i] == g) return;
    if (m->n < 64) m->gids[m->n++] = g;
    fprintf(stderr, "ROM matches game %ld (%s, version %s) [%s]\n", g, name, ver, sys);
}

static int download(long id, char suffix, long gid) {
    char dir[PATH_MAX + 128], url[200]; size_t n;
    snprintf(dir, sizeof dir, "%s/movies/%ld", root, gid); mkdir(dir, 0755);
    snprintf(dir, sizeof dir, "%s/movies/%ld/%ld%c", root, gid, id, suffix);
    if (mkdir(dir, 0755) && errno == EEXIST) {
        DIR *d = opendir(dir);
        if (!d) return 0;
        struct dirent *e;
        int found = 0;
        while ((e = readdir(d))) if (e->d_name[0] != '.') { found = 1; break; }
        closedir(d);
        if (found) return 1;
    }
    snprintf(url, sizeof url, "https://tasvideos.org/%ld%c?handler=Download", id, suffix);
    unsigned char *z = dp_tas_http(url, &n); if (!z) { fprintf(stderr, "  %ld%c: download failed\n", id, suffix); rmdir(dir); return 0; }
    int got = dp_tas_unzip(z, n, dir); free(z);
    if (!got) { fprintf(stderr, "  %ld%c: no movie in the archive\n", id, suffix); rmdir(dir); return 0; }
    return 1;
}
typedef struct { long gid; int fetch, np, ns; } Lst;
static void on_pub(const char *sys, const char *line, void *u) {
    Lst *l = u; char id[32], fr[32], rr[32], emu[64], date[40], file[128], title[256]; (void)sys;
    col_of(line, 0, id, sizeof id); col_of(line, 3, fr, sizeof fr); col_of(line, 4, rr, sizeof rr); col_of(line, 5, emu, sizeof emu);
    col_of(line, 6, date, sizeof date); col_of(line, 7, file, sizeof file); col_of(line, 8, title, sizeof title);
    char vid[32]; col_of(line, 2, vid, sizeof vid);
    printf("  %sM  [v%s]  %.10s  %-10s %s frames, %s rerecords  %s\n", id, vid, date, emu, fr, rr, title); l->np++;
    if (l->fetch) download(atol(id), 'M', l->gid);
}
static void on_sub(const char *sys, const char *line, void *u) {
    Lst *l = u; char id[32], st[40], fr[32], emu[64], date[40], ext[16], rom[200], title[256]; (void)sys;
    col_of(line, 0, id, sizeof id); col_of(line, 4, st, sizeof st); col_of(line, 5, fr, sizeof fr); col_of(line, 7, emu, sizeof emu);
    col_of(line, 8, date, sizeof date); col_of(line, 9, ext, sizeof ext); col_of(line, 10, rom, sizeof rom); col_of(line, 11, title, sizeof title);
    char vid[32]; col_of(line, 3, vid, sizeof vid);
    printf("  %sS  [v%s]  %.10s  %-10s %-10s %s frames  ROM \"%s\"  %s\n", id, vid, date, emu, st, fr, rom, title); l->ns++;
    if (l->fetch) download(atol(id), 'S', l->gid);
}
static void on_version(const char *sys, const char *line, void *u) {
    char vid[32], reg[16], ver[32], name[200]; (void)sys; (void)u;
    col_of(line, 1, vid, sizeof vid); col_of(line, 4, reg, sizeof reg); col_of(line, 5, ver, sizeof ver); col_of(line, 6, name, sizeof name);
    char sha[64]; col_of(line, 3, sha, sizeof sha);
    printf("  version %s: %s, region %s, %s, sha1 %s\n", vid, name, reg, ver, sha);
}
static int list_game(long gid, int fetch) {
    char g[32]; snprintf(g, sizeof g, "%ld", gid); Lst l = { gid, fetch, 0, 0 };
    printf("game %ld versions:\n", gid); scan("games", 0, g, on_version, 0);
    printf(" publications:\n"); scan("pubs", 1, g, on_pub, &l);
    printf(" submissions:\n"); scan("subs", 2, g, on_sub, &l);
    fprintf(stderr, "game %ld: %d publication(s), %d submission(s)%s\n", gid, l.np, l.ns, fetch ? " (movies in the database)" : "");
    return l.np + l.ns > 0;
}

/* `tasdb emu ROM FRAMES`: the single, mandatory source of the emulator a movie was made and verified on.  The game is
 * matched by ROM hash, then the publication/submission with the same frame count; stdout carries machine-readable
 * lines `emulator=BizHawk 2.3.2 kind=publication id=4015` (exit 0), nothing otherwise (exit 1: no match, 3: no database). */
typedef struct { long frames; int n; const char *id; const char *arcade_version; char emus[8][64]; int nemu; char zip[64]; int exact; long rom_game; /* the one game the ROM's hash names, 0: none */ int wrong; } EmuQ;   /* id: NNNN[M|S] (the movie directory name in the database) matches without the frame count */
static void emu_seen(EmuQ *q, const char *emu) {
    for (int i = 0; i < q->nemu; i++) if (!strcmp(q->emus[i], emu)) return;
    if (q->nemu < 8) snprintf(q->emus[q->nemu++], 64, "%s", emu);
}
static void on_game_zip(const char *sys, const char *line, void *u) {   /* the reference set name of the game (drives MAME/BizHawk game lookup) */
    char *zip = u; (void)sys;
    col_of(line, 6, zip, 64);
}
static void emu_zip(EmuQ *q, const char *sys, const char *gid) {
    if (strcmp(sys, "Arcade") || q->zip[0]) return;
    scan("games", 0, gid, on_game_zip, q->zip);
}
static void on_emu_pub(const char *sys, const char *line, void *u) {
    EmuQ *q = u; char id[32], fr[32], emu[64], gid[32]; (void)sys;
    col_of(line, 0, id, sizeof id); col_of(line, 1, gid, sizeof gid); col_of(line, 3, fr, sizeof fr); col_of(line, 5, emu, sizeof emu);
    if (q->arcade_version) {
        char version[32];
        col_of(line, 2, version, sizeof version);
        if (strcmp(sys, "Arcade") || strcmp(version, q->arcade_version) || atol(fr) != q->frames) return;
    }
    int byid = q->id && !strcmp(q->id + strlen(q->id) - 1, "M") && !strncmp(q->id, id, strlen(q->id) - 1) && strlen(id) == strlen(q->id) - 1;
    if (byid && q->rom_game && atol(gid) != q->rom_game) {
        fprintf(stderr, "tasdb: %s is a movie of game %s, the ROM is game %ld\n", q->id, gid, q->rom_game);
        q->wrong = 1;
        return;
    }
    if (byid) q->exact = 1;
    if (atol(fr) == q->frames || byid) {
        emu_zip(q, sys, gid);
        printf("emulator=%s kind=publication id=%s%s%s\n", emu, id, q->zip[0] ? " zip=" : "", q->zip[0] ? q->zip : "");
        emu_seen(q, emu); q->n++;
    }
}
static void on_emu_sub(const char *sys, const char *line, void *u) {
    EmuQ *q = u; char id[32], fr[32], emu[64], gid[32]; (void)sys;
    col_of(line, 0, id, sizeof id); col_of(line, 2, gid, sizeof gid); col_of(line, 5, fr, sizeof fr); col_of(line, 7, emu, sizeof emu);
    if (q->arcade_version) {
        char version[32];
        col_of(line, 3, version, sizeof version);
        if (strcmp(sys, "Arcade") || strcmp(version, q->arcade_version) || atol(fr) != q->frames) return;
    }
    int byid = q->id && !strcmp(q->id + strlen(q->id) - 1, "S") && !strncmp(q->id, id, strlen(q->id) - 1) && strlen(id) == strlen(q->id) - 1;
    if (byid && q->rom_game && atol(gid) != q->rom_game) {
        fprintf(stderr, "tasdb: %s is a movie of game %s, the ROM is game %ld\n", q->id, gid, q->rom_game);
        q->wrong = 1;
        return;
    }
    if (byid) q->exact = 1;
    if (atol(fr) == q->frames || byid) {
        emu_zip(q, sys, gid);
        printf("emulator=%s kind=submission id=%s%s%s\n", emu, id, q->zip[0] ? " zip=" : "", q->zip[0] ? q->zip : "");
        emu_seen(q, emu); q->n++;
    }
}
/* Arcade frame-count fallback: chips make the ROM an MVS cart but the ZIP
 * container differs from the reference set; the API stays the sole source
 * (frames, and the movie id when known) and ambiguity is refused. */
static void on_emu_frames_pub(const char *sys, const char *line, void *u) {
    EmuQ *q = u; char fr[32];
    col_of(line, 3, fr, sizeof fr);
    if (strcmp(sys, "Arcade") || atol(fr) != q->frames) return;
    on_emu_pub(sys, line, u);
}
static void on_emu_frames_sub(const char *sys, const char *line, void *u) {
    EmuQ *q = u; char fr[32];
    col_of(line, 5, fr, sizeof fr);
    if (strcmp(sys, "Arcade") || atol(fr) != q->frames) return;
    on_emu_sub(sys, line, u);
}
/* The games holding the ROM, by SHA1 then MD5 of the file; md / sh receive the identity that matched.  TASVideos
 * hashes NES dumps with an iNES 1.0 header: a file whose header differs (NES 2.0 fields, trailing bytes) is tried
 * again with bytes 8-15 cleared. */
static Match match_rom(uint8_t *d, size_t sz, char md[33], char sh[41]) {
    for (int pass = 0;; pass++) {
        uint8_t m[16], s[20]; dp_md5(d, sz, m); dp_sha1(d, sz, s);
        for (int i = 0; i < 16; i++) sprintf(md + 2 * i, "%02x", m[i]);
        for (int i = 0; i < 20; i++) sprintf(sh + 2 * i, "%02x", s[i]);
        Match mt = { {0}, 0, md, sh }; scan("games", 3, sh, on_game, &mt);
        if (!mt.n) scan("games", 2, md, on_game, &mt);
        if (mt.n || pass || sz < 16 || memcmp(d, "NES\x1a", 4)) return mt;
        if ((d[7] & 0x0C) == 0x08) d[7] &= 0xF3;
        memset(d + 8, 0, 8);
    }
}

/* Arcade publications may use a chip-set identity. A verified set can also
 * match the API's driver/version pair, independent of the ZIP container. */
static void on_tophuntr_version(const char *sys, const char *line, void *u)
{
    EmuQ *q = u;
    char game[32], version[32], board[32];
    col_of(line, 0, game, sizeof game);
    col_of(line, 1, version, sizeof version);
    col_of(line, 5, board, sizeof board);
    if (strcmp(sys, "Arcade") || strcmp(board, "NGM-046")) return;
    q->arcade_version = version;
    scan("pubs", 1, game, on_emu_pub, q);
    scan("subs", 2, game, on_emu_sub, q);
    q->arcade_version = NULL;
}

/* A few old TASVideos game versions carry no ROM hash in the API (Star Ocean is one).  When the hash matches
 * nothing, fall back to the ROM title against such hashless version names only, and only when it names one
 * game: a guessed identity is still never accepted over an ambiguity. */
typedef struct { char a[128], b[128]; Match *mt; } TitleMatch;
static void title_norm(const char *s, char *o, size_t cap) {
    size_t k = 0; int space = 0;
    for (; *s && k + 1 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (isalnum(c)) { o[k++] = (char)tolower(c); space = 0; }
        else if (!space && k) { o[k++] = ' '; space = 1; }
    }
    while (k && o[k - 1] == ' ') k--;
    o[k] = 0;
}
static void on_game_title(const char *sys, const char *line, void *u) {
    TitleMatch *tm = u; char md[64], sh[64], ver[128], disp[128], gid[32]; (void)sys;
    col_of(line, 0, gid, sizeof gid); col_of(line, 2, md, sizeof md); col_of(line, 3, sh, sizeof sh);
    if (md[0] || sh[0]) return;   // hashed versions are matched by hash only
    col_of(line, 6, ver, sizeof ver); col_of(line, 7, disp, sizeof disp);
    char vn[128], dn[128]; title_norm(ver, vn, sizeof vn); title_norm(disp, dn, sizeof dn);
    if (!((tm->a[0] && (!strcmp(vn, tm->a) || !strcmp(dn, tm->a))) ||
          (tm->b[0] && (!strcmp(vn, tm->b) || !strcmp(dn, tm->b))))) return;
    long g = atol(gid); for (int i = 0; i < tm->mt->n; i++) if (tm->mt->gids[i] == g) return;
    if (tm->mt->n < 64) tm->mt->gids[tm->mt->n++] = g;
}

static void match_rom_title(const char *rom, const uint8_t *d, size_t sz, Match *mt) {
    TitleMatch tm = {{0}, {0}, mt};
    const char *base = strrchr(rom, '/'); base = base ? base + 1 : rom;
    char stem[256]; snprintf(stem, sizeof stem, "%s", base);
    char *dot = strrchr(stem, '.'); if (dot) *dot = 0;
    char *br = strpbrk(stem, "(["); if (br) *br = 0;
    title_norm(stem, tm.a, sizeof tm.a);
    const char *ext = strrchr(rom, '.');
    if (ext && (!strcasecmp(ext, ".sfc") || !strcasecmp(ext, ".smc") || !strcasecmp(ext, ".swc")) && sz > 0x7fd4) {
        char internal[22]; memcpy(internal, d + 0x7fc0, 21); internal[21] = 0;
        title_norm(internal, tm.b, sizeof tm.b);
    }
    if (tm.a[0] || tm.b[0]) scan_all("games", on_game_title, &tm);
    if (mt->n == 1) fprintf(stderr, "ROM title matches unhashed game %ld\n", mt->gids[0]);
    else if (mt->n > 1) { fprintf(stderr, "ROM title matches %d unhashed games, refusing to guess\n", mt->n); mt->n = 0; }
}
static int scan_emu_file(const char *path, EmuQ *q) {
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 0; }
    long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
    rewind(f);
    uint8_t *data = size >= 0 ? malloc((size_t)size + 1) : NULL;
    int ok = data && fread(data, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    if (!ok) { free(data); return 0; }
    char md[33], sh[41];
    Match mt = match_rom(data, (size_t)size, md, sh);
    q->rom_game = mt.n == 1 ? mt.gids[0] : 0;
    if (!mt.n) match_rom_title(path, data, (size_t)size, &mt);
    free(data);
    /* A published movie and its submission share the same frame count: with no explicit id, prefer the
     * publication (the API's finalised metadata) and only fall back to submissions when none matches. */
    int sub_only = q->id && *q->id && q->id[strlen(q->id) - 1] == 'S';
    if (!sub_only) for (int i = 0; i < mt.n; ++i) {
        char g[32];
        snprintf(g, sizeof g, "%ld", mt.gids[i]);
        scan("pubs", 1, g, on_emu_pub, q);
    }
    if (!q->n || sub_only) for (int i = 0; i < mt.n; ++i) {
        char g[32];
        snprintf(g, sizeof g, "%ld", mt.gids[i]);
        scan("subs", 2, g, on_emu_sub, q);
    }
    return 1;
}

// Only try alternate tracks for an explicit TASVideos ID. Audio can be shared by several games.
static void cue_emu(const char *cue, EmuQ *q) {
    FILE *f = fopen(cue, "r");
    if (!f) return;
    const char *slash = strrchr(cue, '/');
    int prefix = slash ? (int)(slash + 1 - cue) : 0;
    char line[4096], path[4096];
    long offsets[99];
    unsigned count = 0;
    while (count < 99) {
        long pos = ftell(f);
        if (!fgets(line, sizeof line, f)) break;
        if (!strncmp(line + strspn(line, " \t"), "FILE \"", 6)) offsets[count++] = pos;
    }
    while (count > 1 && !q->n) {
        if (fseek(f, offsets[--count], SEEK_SET) || !fgets(line, sizeof line, f)) break;
        char *name = strchr(line, '"');
        if (!name) break;
        char *end = strrchr(++name, '"');
        if (!end) break;
        *end = 0;
        if (snprintf(path, sizeof path, "%.*s%s", *name == '/' ? 0 : prefix, cue, name) >= (int)sizeof path) break;
        if (!scan_emu_file(path, q)) break;
    }
    fclose(f);
}

static int cmd_emu(const char *rom, long frames, const char *mid, const char *cue) {
    char sysf[PATH_MAX + 64]; snprintf(sysf, sizeof sysf, "%s/systems.tsv", root);
    if (access(sysf, R_OK)) { fprintf(stderr, "tasdb: no database in %s (run `deepeel tasdb sync` first)\n", root); return 3; }
    EmuQ q = { .frames = frames, .id = mid };
    if (!scan_emu_file(rom, &q)) return 2;
    /* Some TASVideos game versions have no ROM hash in the API (older
     * publications and submissions still name their emulator). An explicit
     * id is an exact claim on that entry when no hash identifies the game. */
    if (!q.n && mid && *mid) {
        size_t l = strlen(mid);
        if (l >= 2 && l <= 9 && (mid[l - 1] == 'M' || mid[l - 1] == 'S')) {
            char idcol[32]; snprintf(idcol, sizeof idcol, "%.*s", (int)(l - 1), mid);
            if (mid[l - 1] == 'M') scan("pubs", 0, idcol, on_emu_pub, &q);
            else scan("subs", 0, idcol, on_emu_sub, &q);
        }
    }
    if (q.wrong) return 1;
    if (!q.n && cue && mid && *mid) {
        q.frames = -1;  // Require the exact publication/submission on alternate tracks.
        cue_emu(cue, &q);
        q.frames = frames;
    }
    if (!q.n && ng_tophuntr_verify(rom))
        scan("games", 6, "tophuntr.zip (NGM-046)", on_tophuntr_version, &q);
    if (!q.n && ng_cart_verify(rom)) {   /* generic MVS chip set, container differs */
        scan_all("pubs", on_emu_frames_pub, &q);
        scan_all("subs", on_emu_frames_sub, &q);
    }
    /* the movie id the caller names is an exact claim on one entry: it lifts
     * a same-frame-count ambiguity between a publication and its submission */
    if (q.nemu > 1 && !q.exact) { fprintf(stderr, "tasdb: %d emulators claim %ld frames, refusing to guess\n", q.nemu, frames); return 1; }
    if (!q.n) fprintf(stderr, "tasdb: no publication/submission of this ROM has %ld frames\n", frames);
    return q.n ? 0 : 1;
}

int dp_tasdb_emu(const char *rom, long frames, const char *id, const char *cue) {   /* what `deepeel tasdb emu` checks, for the tools */
    set_root(0);
    return cmd_emu(rom, frames, id, cue);
}

static void match_tophuntr_version(const char *sys, const char *line, void *u)
{
    Match *match = u;
    char board[32];
    col_of(line, 5, board, sizeof board);
    if (strcmp(sys, "Arcade") || strcmp(board, "NGM-046")) return;
    col_of(line, 3, match->sha1, 41);
    on_game(sys, line, match);
}

static int cmd_find(const char *rom, int fetch) {
    setvbuf(stdout, NULL, _IOLBF, 0);   // callers merge both streams: whole lines only
    FILE *f = fopen(rom, "rb"); if (!f) { perror(rom); return 2; }
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)sz + 1); if (fread(d, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(d); return 2; } fclose(f);
    char md[33], sh[41]; Match mt = match_rom(d, (size_t)sz, md, sh);
    if (!mt.n && ng_tophuntr_verify(rom))
        scan("games", 6, "tophuntr.zip (NGM-046)", match_tophuntr_version, &mt);
    fprintf(stderr, "ROM md5 %s sha1 %s\n", md, sh);   // the identity the database knows the ROM under (read by the campaign)
    if (!mt.n) {
        match_rom_title(rom, d, (size_t)sz, &mt);
        if (!mt.n && sz % 1024 == 512) {   /* .smd: 512-byte header, interleaved; not the TASVideos hash */
            fprintf(stderr, "no match (a 512-byte header suggests an SMD dump: use a plain .bin/.md)\n"); }
    }
    free(d);
    if (!mt.n) { fprintf(stderr, "no TASVideos game has this ROM hash (run `deepeel tasdb sync` first?)\n"); return 1; }
    for (int i = 0; i < mt.n; i++) list_game(mt.gids[i], fetch);
    return 0;
}

/* One shared ROM<->TAS sync point: a movie spec is a file path or a TASVideos
 * id NNNN[M|S]. An id is matched in the local database (sync first), downloaded
 * under movies/<game>/<id><M|S>/ and the movie file returned — the layout the
 * emulator resolution (`dp_tasshot_emu`) keys on. 0 on success. */
static void on_movie_gid(const char *sys, const char *line, void *u) {
    (void)sys;
    long *gid = u;
    if (!*gid) { char g[32]; col_of(line, 1, g, sizeof g); *gid = atol(g); }
}
static void on_movie_gid_sub(const char *sys, const char *line, void *u) {
    (void)sys;
    long *gid = u;
    if (!*gid) { char g[32]; col_of(line, 2, g, sizeof g); *gid = atol(g); }
}
int dp_tasdb_movie(const char *spec, char *out, size_t cap, long *game,
                   char *err, size_t errsz) {
    out[0] = 0;
    if (err && errsz) err[0] = 0;
    if (!spec) return 1;
    if (strchr(spec, '/') || !strcmp(strlen(spec) > 4 ? spec + strlen(spec) - 4 : spec, ".bk2")) {
        snprintf(out, cap, "%s", spec);
        return 0;
    }
    size_t l = strlen(spec);
    int digits = l >= 2 && l <= 9 && strspn(spec, "0123456789") == l - 1;
    char kind = digits ? spec[l - 1] : 0;
    if (kind != 'M' && kind != 'S') { snprintf(err, errsz, "%s: neither a movie file nor an NNNN[M|S] id", spec); return 1; }
    set_root(NULL);
    char idcol[32]; snprintf(idcol, sizeof idcol, "%.*s", (int)(l - 1), spec);
    long gid = 0;
    scan("pubs", 0, idcol, on_movie_gid, &gid);
    if (!gid) scan("subs", 0, idcol, on_movie_gid_sub, &gid);
    if (!gid) { snprintf(err, errsz, "%s: no such publication/submission (run `deepeel tasdb sync` first?)", spec); return 1; }
    if (!download(atol(idcol), kind, gid)) { snprintf(err, errsz, "%s: download failed", spec); return 1; }
    char dir[PATH_MAX + 64]; snprintf(dir, sizeof dir, "%s/movies/%ld/%s", root, gid, spec);
    DIR *d = opendir(dir);
    if (!d) { snprintf(err, errsz, "%s: movie directory vanished", dir); return 1; }
    struct dirent *e; int found = 0;
    while ((e = readdir(d)))
        if (e->d_name[0] != '.') { snprintf(out, cap, "%s/%s", dir, e->d_name); found = 1; break; }
    closedir(d);
    if (!found) { snprintf(err, errsz, "%s: no movie file inside", dir); return 1; }
    if (game) *game = gid;
    return 0;
}

int dp_tasdb_command(int argc, char **argv) {
    const char *dir = 0, *systems = 0, *pos = 0, *pos2 = 0, *mid = 0; int fetch = 0;
    for (int i = 3; i < argc; i++) {
        if (!strcmp(argv[i], "--dir") && i + 1 < argc) dir = argv[++i];
        else if (!strcmp(argv[i], "--systems") && i + 1 < argc) systems = argv[++i];
        else if (!strcmp(argv[i], "--id") && i + 1 < argc) mid = argv[++i];
        else if (!strcmp(argv[i], "--fetch")) fetch = 1;
        else if (!pos) pos = argv[i];
        else if (!pos2) pos2 = argv[i];
    }
    if (argc < 3) { fprintf(stderr, "usage: deepeel tasdb sync [--systems A,B] | emu ROM FRAMES [--id NNNN[M|S]] | find ROM [--fetch] | fetch GAME_ID   [--dir D]\n"); return 2; }
    set_root(dir);
    if (pos && ((!strcmp(argv[2], "emu") && pos2) || !strcmp(argv[2], "find"))) {
        SaturnImage image = {0};
        const char *rom = pos;
        size_t length = strlen(pos);
        // A disc is identified by its data track, whatever holds it: a CUE, or a CHD (unpacked into the CD cache).
        if (length >= 4 && (!strcasecmp(pos + length - 4, ".cue") || !strcasecmp(pos + length - 4, ".chd"))) {
            char error[256];
            if (!saturn_image_open(&image, pos, 0, 0, error, sizeof error)) {
                fprintf(stderr, "tasdb: %s\n", error);
                return 2;
            }
            rom = image.data_path;
        }
        int status = !strcmp(argv[2], "emu") ? cmd_emu(rom, atol(pos2), mid, image.data_path ? pos : NULL) : cmd_find(rom, fetch);
        saturn_image_close(&image);
        return status;
    }
    if (!strcmp(argv[2], "sync")) return cmd_sync(systems);
    if (!strcmp(argv[2], "fetch") && pos) return list_game(atol(pos), 1) ? 0 : 1;
    fprintf(stderr, "usage: deepeel tasdb sync [--systems A,B] | emu ROM FRAMES [--id NNNN[M|S]] | find ROM [--fetch] | fetch GAME_ID   [--dir D]\n"); return 2;
}
