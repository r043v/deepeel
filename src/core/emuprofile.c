#define _GNU_SOURCE
#include "emuprofile.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Profiles are plain text, one block per recorder: `platform=`, `emu=` (substring of the TASVideos emulator name, case-insensitive: forks match too), optional
// `note=`, then `KEY=VALUE` environment knobs (suffix ` replay` = ignored for an aligned capture). Blocks are separated
// by a blank line, '#' starts a comment. The built-in text below is the default; `*.compat` files in $DEEPEEL_COMPAT_DIR
// (default ./profiles/compat) are loaded on top, so a compatibility patch needs no rebuild.
static const char BUILTIN[] =
    "platform=md\nemu=BizHawk 2.9.1\n"
    "note=Genesis Plus GX: last overscan line first, VDP FIFO and ZRAM write latency\n"
    "DP_MD_GPGX_BUS=1 replay\n\n"
    "platform=md\nemu=Gens\n"
    "note=Gens-rr profile: 488-cycle lines, Starscream timings, Gens DMA and input latch; the film input is seen one frame later\n"
    "DP_MD_GENS=1\nDP_TAS_PAD_SHIFT=1 replay\n\n"
    "platform=gg\nemu=BizHawk 2\n"
    "note=frame boundary 70 lines before line 0 (GG_FRAME_PHASE, m0boy gamegear runtime)\n"
    "GG_FRAME_PHASE=15960\n\n"
    "platform=ws\nemu=BizHawk\n"
    "note=frame boundary one whole frame later than the runtime's own (DP_WS_EDGE_LINES=159)\n"
    "DP_WS_EDGE_LINES=159\n\n"
    "platform=ws\nemu=BizHawk 1.\n"
    "note=Cygne before 2.5, measured with the 1.11.6 core on 3199M: VBlank timer at line 0, boundary at the vblank line\n"
    "DP_WS_LEGACY_CYGNE=1\nDP_WS_EDGE_LINES=0\n\n"
    "platform=ws\nemu=BizHawk 2.0\n"
    "note=Cygne before 2.5, measured with the 1.11.6 core on 3199M: VBlank timer at line 0, boundary at the vblank line\n"
    "DP_WS_LEGACY_CYGNE=1\nDP_WS_EDGE_LINES=0\n\n"
    "platform=ws\nemu=BizHawk 2.1\n"
    "note=Cygne before 2.5, measured with the 1.11.6 core on 3199M: VBlank timer at line 0, boundary at the vblank line\n"
    "DP_WS_LEGACY_CYGNE=1\nDP_WS_EDGE_LINES=0\n\n"
    "platform=ws\nemu=BizHawk 2.2\n"
    "note=Cygne before 2.5, measured with the 1.11.6 core on 3199M: VBlank timer at line 0, boundary at the vblank line\n"
    "DP_WS_LEGACY_CYGNE=1\nDP_WS_EDGE_LINES=0\n\n"
    "platform=ws\nemu=BizHawk 2.3\n"
    "note=Cygne before 2.5, measured with the 1.11.6 core on 3199M: VBlank timer at line 0, boundary at the vblank line\n"
    "DP_WS_LEGACY_CYGNE=1\nDP_WS_EDGE_LINES=0\n\n"
    "platform=ws\nemu=BizHawk 2.4\n"
    "note=Cygne before 2.5, measured with the 1.11.6 core on 3199M: VBlank timer at line 0, boundary at the vblank line\n"
    "DP_WS_LEGACY_CYGNE=1\nDP_WS_EDGE_LINES=0\n\n"
    "platform=ws\nemu=BizHawk 2.10\n"
    "note=not a 2.1 release (\"2.1\" is a substring of it): the current Cygne profile\n"
    "DP_WS_EDGE_LINES=159\n\n"
    "platform=ws\nemu=BizHawk 2.11\n"
    "note=not a 2.1 release (\"2.1\" is a substring of it): the current Cygne profile\n"
    "DP_WS_EDGE_LINES=159\n\n"
    "platform=gba\nemu=VBA\n"
    "note=VBA stores an EEPROM block at once; the chip takes about 6.5 ms\n"
    "GBA_EEPROM_CYCLES=0\n\n"
    "platform=gba\nemu=BizHawk 2\n"
    "note=BizHawk (mGBA) credits the cartridge prefetch in advance and takes 115000 cycles for an EEPROM block; its movies play the start-up of the BIOS (--bios)\n"
    "GBA_EEPROM_CYCLES=115000\nGBA_MGBA_PREFETCH=1\n\n"
    "platform=saturn\nemu=BizHawk 2.2.1\n"
    "note=Saturnus 2.2.1 recordings are one frame ahead of m0boy (BIOS hand-off/game state); delay the film one frame from the BIOS hand-off so a Start on the Sonic Team screen lands on the right frame\n"
    "DP_TAS_PAD_SHIFT=1 replay\n"
    "DP_TAS_PAD_SHIFT_FROM=auto replay\n";

typedef struct { DpEmuProfile p; char *text; } Slot;
static Slot *g_slot; static size_t g_n, g_cap; static int g_loaded;

static void add_block(char *text) {   // takes ownership of text (lines edited in place)
    DpEmuProfile pr = {0}; DpEmuKnob *kn = NULL; size_t nk = 0;
    for (char *l = text, *nx; l && *l; l = nx) {
        nx = strchr(l, '\n'); if (nx) *nx++ = 0;
        if (!*l || *l == '#') continue;
        char *eq = strchr(l, '='); if (!eq) continue; *eq = 0; char *v = eq + 1; int ro = 0;
        char *sp = strstr(v, " replay"); if (sp && !sp[7]) { *sp = 0; ro = 1; }
        if (!strcmp(l, "platform")) pr.platform = v; else if (!strcmp(l, "emu")) pr.emu_prefix = v; else if (!strcmp(l, "note")) pr.note = v;
        else { kn = realloc(kn, (nk + 1) * sizeof *kn); kn[nk++] = (DpEmuKnob){ l, v, ro }; }
    }
    if (!pr.platform || !pr.emu_prefix) { free(kn); free(text); return; }
    pr.knobs = kn; pr.n = nk;
    if (g_n == g_cap) { g_cap = g_cap ? g_cap * 2 : 8; g_slot = realloc(g_slot, g_cap * sizeof *g_slot); }
    g_slot[g_n++] = (Slot){ pr, text };
}
static void add_text(const char *s) {   // splits on blank lines
    const char *b = s;
    for (const char *p = s;; p++) {
        if (!*p || (p[0] == '\n' && p[1] == '\n')) {
            if (p > b) { char *t = malloc((size_t)(p - b) + 2); memcpy(t, b, (size_t)(p - b)); t[p - b] = '\n'; t[p - b + 1] = 0; add_block(t); }
            if (!*p) break;
            b = p + 2; p++;
        }
    }
}
static void load_all(void) {
    if (g_loaded) return;
    g_loaded = 1;
    add_text(BUILTIN);
    const char *dir = getenv("DEEPEEL_COMPAT_DIR"); if (!dir || !*dir) dir = "profiles/compat";
    DIR *d = opendir(dir); if (!d) return;
    for (struct dirent *e; (e = readdir(d));) {
        size_t n = strlen(e->d_name); if (n < 8 || strcmp(e->d_name + n - 7, ".compat")) continue;
        char path[1200]; snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        FILE *f = fopen(path, "rb"); if (!f) continue;
        fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
        char *buf = malloc((size_t)sz + 1); size_t r = fread(buf, 1, (size_t)sz, f); buf[r] = 0; fclose(f);
        add_text(buf); free(buf);
    }
    closedir(d);
}

size_t dp_emu_profile_count(void) { load_all(); return g_n; }
const DpEmuProfile *dp_emu_profile_at(size_t i) { return i < dp_emu_profile_count() ? &g_slot[i].p : NULL; }
const DpEmuProfile *dp_emu_profile_find(const char *platform, const char *emu) {   // later (file) blocks override earlier ones
    if (!platform || !emu) return NULL;
    for (size_t i = dp_emu_profile_count(); i-- > 0;)
        if (!strcmp(g_slot[i].p.platform, platform) && strcasestr(emu, g_slot[i].p.emu_prefix)) return &g_slot[i].p;
    return NULL;
}
int dp_emu_profile_apply(const char *platform, const char *emu, int aligned) {
    const DpEmuProfile *p = dp_emu_profile_find(platform, emu); int n = 0;
    if (!p) return 0;
    for (size_t i = 0; i < p->n; i++) { if (aligned && p->knobs[i].replay_only) continue; setenv(p->knobs[i].key, p->knobs[i].value, 0); n++; }
    return n;
}
