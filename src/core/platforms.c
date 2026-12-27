#include "platforms.h"
#include <stdio.h>
#include <string.h>

// The consoles, each declared in its file under src/profiles.  The order matters to dp_platform_by_ext.
#define CONSOLES(X) \
    X(gb) X(gbc) X(snes) X(nes) X(pce) X(md) X(ngp) X(neogeo) X(saturn) X(dos) X(ws) X(gp32) X(gba) X(sms) X(gg) X(sg) X(msx) X(vectrex) X(meta) X(pokitto)
#define DECLARE(id) extern const DpPlatInfo dp_info_##id;
CONSOLES(DECLARE)
#define ENTRY(id) &dp_info_##id,
static const DpPlatInfo *const PLATFORMS[] = { CONSOLES(ENTRY) };

size_t dp_platform_count(void) { return sizeof PLATFORMS / sizeof *PLATFORMS; }
const DpPlatInfo *dp_platform_at(size_t i) { return i < dp_platform_count() ? PLATFORMS[i] : NULL; }
const DpPlatInfo *dp_platform_find(const char *id) {
    for (size_t i = 0; id && i < dp_platform_count(); i++) if (!strcmp(PLATFORMS[i]->id, id)) return PLATFORMS[i];
    return NULL;
}
const DpPlatInfo *dp_platform_by_ext(const char *path) {
    const char *e = strrchr(path, '.'); char key[16];
    if (!e || strlen(e) > 8) return NULL;
    snprintf(key, sizeof key, " %s ", e);
    for (char *p = key; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    for (size_t i = 0; i < dp_platform_count(); i++) if (PLATFORMS[i]->infer_exts && strstr(PLATFORMS[i]->infer_exts, key)) return PLATFORMS[i];
    return NULL;
}
