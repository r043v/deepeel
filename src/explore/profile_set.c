// profile_set.c: the merged recompiler profile (see profile_set.h).
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "profile_set.h"

typedef struct { char text[60]; uint32_t key; } Line;   // key: length of the first two fields

struct DpProfileSet {
    Line *line; size_t n, cap;
    uint32_t *slot; size_t slots;   // open addressing: line + 1
};

DpProfileSet *dp_profile_new(void) { return calloc(1, sizeof(DpProfileSet)); }
void dp_profile_free(DpProfileSet *s) { if (s) { free(s->line); free(s->slot); free(s); } }

static size_t find(const DpProfileSet *s, const char *text, uint32_t key) {
    uint64_t h = 0xCBF29CE484222325ull;
    for (uint32_t i = 0; i < key; i++) h = (h ^ (uint8_t)text[i]) * 0x100000001B3ull;
    size_t at = (size_t)(h ^ h >> 32) & (s->slots - 1);
    for (; s->slot[at]; at = (at + 1) & (s->slots - 1)) {
        const Line *l = &s->line[s->slot[at] - 1];
        if (l->key == key && !memcmp(l->text, text, key)) break;
    }
    return at;
}

static int grow(DpProfileSet *s) {
    if (s->n == s->cap) {
        size_t cap = s->cap ? s->cap * 2 : 1024;
        Line *l = realloc(s->line, cap * sizeof *l);
        if (!l) return 0;
        s->line = l; s->cap = cap;
    }
    if (2 * (s->n + 1) > s->slots) {
        size_t slots = s->slots ? s->slots * 2 : 4096;
        uint32_t *t = calloc(slots, sizeof *t);
        if (!t) return 0;
        free(s->slot); s->slot = t; s->slots = slots;
        for (size_t i = 0; i < s->n; i++) t[find(s, s->line[i].text, s->line[i].key)] = (uint32_t)i + 1;
    }
    return 1;
}

static void add(DpProfileSet *s, const char *text) {
    size_t len = strcspn(text, "\r\n");
    uint32_t key = (uint32_t)strcspn(text, " \r\n");
    if (text[key] == ' ') key += 1 + (uint32_t)strcspn(text + key + 1, " \r\n");
    if (!len || len >= sizeof s->line->text || !grow(s)) return;
    const size_t at = find(s, text, key);
    Line *l;
    if (s->slot[at]) {
        l = &s->line[s->slot[at] - 1];
        if (strncmp(l->text + key, " forced", 7) || strncmp(text + key, " natural", 8)) return;
    } else {
        l = &s->line[s->n++];
        s->slot[at] = (uint32_t)s->n;
        l->key = key;
    }
    memcpy(l->text, text, len); l->text[len] = 0;
}

void dp_profile_merge(DpProfileSet *s, const char *path) {
    FILE *f = s ? fopen(path, "r") : NULL;
    if (!f) return;
    char line[128];
    if (fgets(line, sizeof line, f) && !strncmp(line, "deepeel-", 8))
        while (fgets(line, sizeof line, f)) if (strchr(line, '\n')) add(s, line);   // a line cut short is not an entry
    fclose(f);
}

void dp_profile_merge_dir(DpProfileSet *s, const char *dir, const char *ext) {
    DIR *d = opendir(dir);
    if (!d) return;
    for (struct dirent *de; (de = readdir(d));) {
        const char *dot = strrchr(de->d_name, '.');
        char path[1400];
        if (dot && !strcmp(dot + 1, ext) && snprintf(path, sizeof path, "%s/%s", dir, de->d_name) < (int)sizeof path) dp_profile_merge(s, path);
    }
    closedir(d);
}

static int by_text(const void *a, const void *b) { return strcmp((*(const Line *const *)a)->text, (*(const Line *const *)b)->text); }

int dp_profile_save(const DpProfileSet *s, const char *path, const char *platform, const char *ext) {
    char tmp[1400];
    if (!s || !s->n || snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp) return 0;
    const Line **order = malloc(s->n * sizeof *order);
    FILE *f = order ? fopen(tmp, "w") : NULL;
    int ok = 0;
    if (f) {
        for (size_t i = 0; i < s->n; i++) order[i] = &s->line[i];
        qsort(order, s->n, sizeof *order, by_text);
        fprintf(f, "deepeel-%s-%s-v1\n", platform, ext);
        for (size_t i = 0; i < s->n; i++) fprintf(f, "%s\n", order[i]->text);
        ok = !ferror(f);
        ok = !fclose(f) && ok && !rename(tmp, path);
        if (!ok) unlink(tmp);
    }
    free(order);
    return ok;
}
