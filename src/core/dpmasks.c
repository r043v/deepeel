#include "dpmasks.h"
#include "../explore/tas.h"
#include "dputil.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int button_bit(const char *n) {
    static const struct { const char *name; int bit; } B[] = {
        { "up", 0 }, { "down", 1 }, { "left", 2 }, { "right", 3 }, { "b", 4 }, { "a", 5 }, { "select", 6 }, { "start", 7 },
        { "y1", 0 }, { "y3", 1 }, { "x1", 2 }, { "x3", 3 },   /* WonderSwan pad: Y1 up, Y3 down, X1 left, X3 right */
        { "ii", 4 }, { "i", 5 }, { "run", 7 }, { "b2", 4 }, { "b1", 5 }, { "c", 6 }, { "option", 6 } };
    for (size_t i = 0; i < sizeof B / sizeof *B; i++) if (!strcasecmp(n, B[i].name)) return B[i].bit;
    return -1;
}

static uint8_t *push(uint8_t *v, size_t *n, size_t *cap, uint8_t m) {
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 4096; v = realloc(v, *cap); if (!v) return NULL; }
    v[(*n)++] = m; return v;
}

static uint8_t *from_fm2(const char *text, int port, size_t *n) {
    uint8_t *v = NULL; size_t cap = 0; *n = 0;
    for (const char *l = text; *l;) {
        const char *e = strchr(l, '\n'); size_t len = e ? (size_t)(e - l) : strlen(l);
        if (*l == '|') {
            const char *p = memchr(l + 1, '|', len - 1);   // |commands|pad1|pad2|...
            for (int k = 0; p && k < port; k++) { const char *q = memchr(p + 1, '|', len - (size_t)(p + 1 - l)); p = q; }
            if (p && (size_t)(p + 1 - l) + 8 <= len) {
                static const int bit[8] = { 3, 2, 1, 0, 7, 6, 4, 5 };   // R L D U T(Start) S(Select) B A
                uint8_t m = 0;
                for (int i = 0; i < 8; i++) if (p[1 + i] != '.' && p[1 + i] != ' ') m |= (uint8_t)(1 << bit[i]);
                if (!(v = push(v, n, &cap, m))) return NULL;
            }
        }
        if (!e) break;
        l = e + 1;
    }
    return v;
}

static uint8_t *from_bk2(const char *path, int port, size_t *n) {
    size_t tl; uint8_t *log = du_zip_member(path, "Input Log.txt", &tl);
    if (!log) return NULL;
    char *text = (char *)log; *n = 0;
    // LogKey: button names in log order; '#' starts a group, '|' separates buttons
    char *key = strstr(text, "LogKey:");
    if (!key) { snprintf(du_err, sizeof du_err, "%s: no LogKey in Input Log.txt", path); free(log); return NULL; }
    char *kend = strchr(key, '\n'); if (kend) *kend = 0;
    int col[512], nb = 0, ncol = 0, anyp1 = 0; char names[512][32];
    for (char *t = key + 7; *t;) {
        char *s = t; while (*t && *t != '#' && *t != '|' && *t != ',') t++;
        char sv = *t; *t = 0;
        while (isspace((unsigned char)*s)) s++;
        char *q = s + strlen(s); while (q > s && isspace((unsigned char)q[-1])) *--q = 0;
        if (*s && ncol < 512) { snprintf(names[ncol], sizeof names[0], "%s", s); if (!strncmp(s, "P1 ", 3)) anyp1 = 1; ncol++; }
        if (!sv) break;
        t++;
    }
    int bits[512];
    for (int i = 0; i < ncol; i++) {
        const char *nm = names[i]; int ok = 1;
        if (anyp1) { char pre[8]; snprintf(pre, sizeof pre, "P%d ", port + 1); if (strncmp(nm, pre, 3)) ok = 0; else nm += 3; }
        else if (port) ok = 0;   // a single unprefixed pad (NES-style logs name the second one P2 too, so this is the one-pad case)
        int b = ok ? button_bit(nm) : -1;
        if (b >= 0) { col[nb] = i; bits[nb] = b; nb++; }
    }
    uint8_t *v = NULL; size_t cap = 0;
    if (kend) *kend = '\n';
    for (char *l = kend ? kend + 1 : text + strlen(text); *l;) {
        char *e = strchr(l, '\n'); size_t len = e ? (size_t)(e - l) : strlen(l);
        if (*l == '|') {
            char flat[1024]; size_t f = 0;
            size_t gs = 0;   // start of the current group in flat: an axis field ("    0," : width-padded integer + comma) is one column
            for (size_t i = 0; i < len && f < sizeof flat - 1; i++) {
                if (l[i] == '|') { gs = f; continue; }
                if (l[i] == '\r') continue;
                if (l[i] == ',') { f = gs; flat[f++] = '.'; gs = f; continue; }
                flat[f++] = l[i];
            }
            uint8_t m = 0;
            for (int k = 0; k < nb; k++) if ((size_t)col[k] < f && flat[col[k]] != '.' && flat[col[k]] != ' ') m |= (uint8_t)(1 << bits[k]);
            if (!(v = push(v, n, &cap, m))) break;
        }
        if (!e) break;
        l = e + 1;
    }
    free(log);
    return v;
}

static uint8_t *from_gmv(const uint8_t *d, size_t len, int port, size_t *n) {
    uint8_t *v = NULL; size_t cap = 0; *n = 0;
    for (size_t i = 64; i + 3 <= len; i += 3) {
        int g = ~d[i + (port ? 1 : 0)] & 0xff;   // U D L R B C A Start -> U D L R B A C(Select slot) Start
        uint8_t m = (uint8_t)((g & 0x9f) | ((g & 0x40) ? 0x20 : 0) | ((g & 0x20) ? 0x40 : 0));
        if (!(v = push(v, n, &cap, m))) return NULL;
    }
    return v;
}

static uint8_t *from_vbm(const char *path, int port, size_t *n) {
    if (port) {
        snprintf(du_err, sizeof du_err, "%s: no controller %d", path, port + 1);
        return NULL;
    }
    DpTas tas;
    if (!dp_tas_load(path, &tas, du_err, sizeof du_err)) return NULL;
    for (uint32_t f = 0; f < tas.frames; f++)
        tas.masks[f] = dp_tas_reference_pad(tas.masks[f]);
    *n = tas.frames;
    return tas.masks;
}

uint8_t *dp_movie_masks(const char *path, size_t *n) { return dp_movie_masks_port(path, 0, n); }

uint8_t *dp_movie_masks_port(const char *path, int port, size_t *n) {
    *n = 0; du_err[0] = 0;
    uint8_t *v;
    if (port < 0 || port > 7 || (port > 1 && du_has_suffix(path, ".gmv"))) { snprintf(du_err, sizeof du_err, "%s: no controller %d", path, port + 1); return NULL; }
    if (du_has_suffix(path, ".vbm") || du_has_suffix(path, ".vmv")) return from_vbm(path, port, n);
    if (du_has_suffix(path, ".bk2")) v = from_bk2(path, port, n);
    else {
        size_t len; uint8_t *d = du_read_file(path, &len);
        if (!d) return NULL;
        if (du_has_suffix(path, ".gmv")) v = from_gmv(d, len, port, n); else v = from_fm2((char *)d, port, n);
        free(d);
    }
    if (v && port) {   // a pad that never presses anything is not a pad of the movie
        size_t i = 0; while (i < *n && !v[i]) i++;
        if (i == *n) { snprintf(du_err, sizeof du_err, "%s: controller %d is idle", path, port + 1); free(v); return NULL; }
    }
    if (!v || !*n) { if (!du_err[0]) snprintf(du_err, sizeof du_err, "%s: no input frames", path); free(v); return NULL; }
    return v;
}
