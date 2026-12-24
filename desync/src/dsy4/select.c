#include "dsy4/select.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const LV[] = { "trace", "debug", "info", "notice", "warn", "error" };
int dp_sel_level(const char *t, int d) {
    if (!t || !*t) return d;
    for (int i = 0; i < 6; i++) if (!strcmp(t, LV[i])) return i;
    if (t[0] >= '0' && t[0] <= '5' && !t[1]) return t[0] - '0';
    return d;
}
const char *dp_sel_level_name(int l) { return l >= 0 && l < 6 ? LV[l] : "info"; }

static int has_class(const char *classes, const char *c, size_t n) {
    if (!classes) return 0;
    for (const char *p = classes; *p;) {
        const char *e = strchr(p, ','); size_t l = e ? (size_t)(e - p) : strlen(p);
        if (l == n && !strncmp(p, c, n)) return 1;
        if (!e) break;
        p = e + 1;
    }
    return 0;
}
// one term (no leading '-'), [p, p+l): does it select the item on this frame?
static int term_match(const char *p, size_t l, const char *name, const char *classes, int level, uint64_t frame) {
    const char *at = memchr(p, '@', l); size_t tl = at ? (size_t)(at - p) : l;
    int hit;
    if (!tl) return 0;
    if (p[0] == '*' && tl == 1) hit = 1;
    else if (p[0] == '.') hit = has_class(classes, p + 1, tl - 1);
    else if (p[0] == '#') { char b[16]; snprintf(b, sizeof b, "%.*s", (int)(tl - 1 < 15 ? tl - 1 : 15), p + 1); hit = level >= dp_sel_level(b, 99); }
    else hit = strlen(name) == tl && !strncmp(p, name, tl);
    if (!hit) return 0;
    if (!at) return 1;
    const char *r = at + 1, *rend = p + l, *dash = memchr(r, '-', (size_t)(rend - r));
    unsigned long long lo = 0, hi = UINT64_MAX;
    if (dash) { if (dash > r) lo = strtoull(r, NULL, 10); if (dash + 1 < rend) hi = strtoull(dash + 1, NULL, 10); }
    else if (r < rend) lo = hi = strtoull(r, NULL, 10);
    return frame >= lo && frame <= hi;
}
int dp_sel_match(const char *rules, const char *name, const char *classes, int level, uint64_t frame) {
    if (!rules || !*rules) return 1;
    int inc = 0, any_inc = 0;
    for (const char *p = rules; *p;) {
        const char *e = strchr(p, ','); size_t l = e ? (size_t)(e - p) : strlen(p);
        if (l && p[0] == '-') { if (term_match(p + 1, l - 1, name, classes, level, frame)) return 0; }
        else if (l) { any_inc = 1; if (term_match(p, l, name, classes, level, frame)) inc = 1; }
        if (!e) break;
        p = e + 1;
    }
    return any_inc ? inc : 1;
}

#define MAXTAG 256
static struct { char name[32]; char classes[64]; int level; } g_tag[MAXTAG]; static unsigned g_ntag;
void dp_sel_tag(const char *name, const char *classes, int level) {
    unsigned i = 0; while (i < g_ntag && strcmp(g_tag[i].name, name)) i++;
    if (i == g_ntag) { if (g_ntag == MAXTAG) return; g_ntag++; }
    snprintf(g_tag[i].name, sizeof g_tag[i].name, "%s", name); snprintf(g_tag[i].classes, sizeof g_tag[i].classes, "%s", classes ? classes : "");
    g_tag[i].level = level;
}
int dp_sel_lookup(const char *name, const char **classes, int *level) {
    for (unsigned i = 0; i < g_ntag; i++) if (!strcmp(g_tag[i].name, name)) { if (classes) *classes = g_tag[i].classes; if (level) *level = g_tag[i].level; return 1; }
    if (classes) *classes = NULL; if (level) *level = DP_LV_INFO;
    return 0;
}
int dp_sel_domain(const char *rules, const char *name, uint64_t frame) {
    const char *c; int lv; dp_sel_lookup(name, &c, &lv);
    return dp_sel_match(rules, name, c, lv, frame);
}
int dp_sel_tags_load(const char *path) {
    FILE *f = fopen(path, "r"); char line[256]; int n = 0;
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        char name[32], cl[64], lv[16];
        if (strncmp(line, "#tag\t", 5)) continue;
        cl[0] = 0;
        if (sscanf(line + 5, "%31[^\t]\t%63[^\t]\t%15[^\n]", name, cl, lv) >= 2) { if (sscanf(line + 5, "%31[^\t]\t%63[^\t]\t%15[^\n]", name, cl, lv) < 3) snprintf(lv, sizeof lv, "info"); dp_sel_tag(name, cl, dp_sel_level(lv, DP_LV_INFO)); n++; }
    }
    fclose(f); return n;
}
unsigned dp_sel_names(const char *rules, const char **out, unsigned max) {
    unsigned n = 0;
    for (unsigned i = 0; i < g_ntag && n < max; i++) if (dp_sel_match(rules, g_tag[i].name, g_tag[i].classes, g_tag[i].level, 0)) out[n++] = g_tag[i].name;
    return n;
}
