#define _GNU_SOURCE
#include "tasopen.h"
#include "bk2.h"
#include "dputil.h"
#include "emuprofile.h"
#include "md5.h"
#include "platforms.h"
#include "sha1.h"
#include "tasdb.h"
#include "../explore/tasshot.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int dp_tas_resolve(const char *spec, char *path, size_t cap, char *err, size_t errsz) {
    if (!access(spec, F_OK)) { snprintf(path, cap, "%s", spec); return 1; }
    return dp_tasdb_movie(spec, path, cap, NULL, err, errsz) == 0;
}

// "Platform XXX" of a BizHawk header, "" when the line is absent
static void header_platform(const DpBk2 *b, char *out, size_t cap) {
    out[0] = 0;
    const char *h = (const char *)b->header, *end = h + b->header_n;
    for (const char *l = h; h && l < end;) {
        const char *nl = memchr(l, '\n', (size_t)(end - l));
        size_t n = (size_t)((nl ? nl : end) - l);
        if (n > 9 && !memcmp(l, "Platform ", 9)) {
            size_t m = n - 9;
            while (m && (l[9 + m - 1] == '\r' || l[9 + m - 1] == ' ')) m--;
            snprintf(out, cap, "%.*s", (int)m, l + 9);
            return;
        }
        l += n + 1;
    }
}

// the recorded digest matches the file, or the file past an iNES (16) or copier (512) header
static int digest_matches(const uint8_t *rom, size_t size, const uint8_t *want, int sha) {
    size_t skip[3] = { 0, size > 16 && !memcmp(rom, "NES\x1a", 4) ? 16 : 0, size > 512 && size % 1024 == 512 ? 512 : 0 };
    for (int i = 0; i < 3; i++) {
        if (i && !skip[i]) continue;
        uint8_t got[20];
        if (sha) dp_sha1(rom + skip[i], size - skip[i], got);
        else dp_md5(rom + skip[i], size - skip[i], got);
        if (!memcmp(got, want, sha ? 20 : 16)) return 1;
    }
    return 0;
}

int dp_tas_check(const DpTasRequest *rq, const char *path, int any_rom, char *err, size_t errsz) {
    size_t n = 0;
    uint8_t *d = du_read_file(path, &n);
    if (!d) { snprintf(err, errsz, "cannot read %s", path); return 0; }
    DpBk2 b; memset(&b, 0, sizeof b);
    char ignored[160];
    // only BizHawk movies name their console and ROM here; the other formats are checked by their reader
    if (n < 4 || memcmp(d, "PK", 2) || !dp_bk2_open(d, n, &b, ignored, sizeof ignored)) { free(d); return 1; }
    int ok = 1;
    char plat[32], word[40];
    header_platform(&b, plat, sizeof plat);
    const DpPlatInfo *info = dp_platform_find(rq->platform);
    if (plat[0] && info && info->movie_platforms) {
        snprintf(word, sizeof word, " %s ", plat);
        if (!strcasestr(info->movie_platforms, word)) {
            snprintf(err, errsz, "%s: movie platform %s, not %s", path, plat, rq->platform);
            ok = 0;
        }
    }
    if (ok && rq->rom && (b.has_sha1 || b.has_md5)) {
        if ((b.has_sha1 && digest_matches(rq->rom, rq->rom_size, b.sha1, 1)) ||
            (b.has_md5 && digest_matches(rq->rom, rq->rom_size, b.md5, 0)))
            fprintf(stderr, "deepeel: TAS %s: ROM identity verified\n", path);
        else if (!any_rom) {   // another revision desyncs by construction
            snprintf(err, errsz, "TAS %s refused: recorded on another ROM; --tas-any-rom forces it", path);
            ok = 0;
        }
    }
    dp_bk2_free(&b);
    free(d);
    return ok;
}

int dp_tas_source(const DpTasRequest *rq, const char *path, uint32_t frames, DpCoreConfig *cfg, char *err, size_t errsz) {
    static char file[4096], emu[128];   // one movie per process: the config keeps these pointers
    snprintf(file, sizeof file, "%s", path);
    const char *base = strrchr(file, '/'), *rom_base = strrchr(rq->rom_path, '/');
    cfg->dsy_rom = rq->rom_path;
    cfg->dsy_movie = file;
    if (!cfg->tas_name) cfg->tas_name = base ? base + 1 : file;
    if (!cfg->tas_rom) cfg->tas_rom = rom_base ? rom_base + 1 : rq->rom_path;
    if (cfg->random_movie) return 1;
    if (!cfg->tas_emu) {
        const char *said = getenv("DEEPEEL_TAS_EMU");
        if (said && *said) snprintf(emu, sizeof emu, "%s", said);
        else dp_tasshot_emu(rq->rom_path, frames, file, emu, sizeof emu);
        if (!*emu) {
            snprintf(err, errsz, "TASVideos could not resolve %s (%u frames); run `deepeel tasdb sync`, "
                     "or name the recording emulator with --tas-emu", file, frames);
            return 0;
        }
        cfg->tas_emu = emu;
    }
    fprintf(stderr, "deepeel: replay %s (%u frames, source %s)\n", file, frames, cfg->tas_emu);
    int knobs = dp_emu_profile_apply(rq->platform, cfg->tas_emu, cfg->dsy_aligned);
    if (knobs) fprintf(stderr, "deepeel: compat profile of %s applied (%d settings)\n", cfg->tas_emu, knobs);
    return 1;
}

int dp_tas_open(const DpTasRequest *rq, DpCoreConfig *cfg, DpMovie *movie, char *err, size_t errsz) {
    char path[4096];
    memset(movie, 0, sizeof *movie);
    if (!dp_tas_resolve(rq->spec, path, sizeof path, err, errsz) || !dp_tas_check(rq, path, cfg->tas_any_rom, err, errsz) ||
        !dp_movie_load(rq->platform, path, movie, err, errsz))
        return 0;
    if (!dp_tas_source(rq, path, movie->timeline_frames ? movie->timeline_frames : movie->frames, cfg, err, errsz)) {
        dp_movie_free(movie);
        return 0;
    }
    cfg->tas_masks32 = movie->masks;
    cfg->tas_frames = movie->frames;
    cfg->tas_timeline_frames = movie->timeline_frames;
    cfg->tas_lost_frames = movie->lost_frames;
    cfg->tas_lost_names = movie->lost_names;
    return 1;
}

void dp_tas_skip_boot(DpCoreConfig *cfg, uint32_t frames) {
    if (!frames || frames >= cfg->tas_frames) return;
    if (cfg->tas_masks32) cfg->tas_masks32 += frames;
    if (cfg->tas_masks) cfg->tas_masks += frames;
    cfg->tas_frames -= frames;
    if (cfg->tas_timeline_frames > frames) cfg->tas_timeline_frames -= frames;
}
