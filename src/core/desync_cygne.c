// desync_cygne.c: the WonderSwan reference, BizHawk's Cygne core of the very release that recorded the movie.
// Releases up to 1.x are Windows builds, so instead of running them the core is compiled from the release's git tag
// (tools/cygne_ref) and fed the movie's complete input log, rotation and second button set included.
//   desync cygne-reference "BizHawk 1.11.6" ROM MOVIE.bk2 OUT.dsy [--frames N] [--from-frame N]
// The release comes from the TASVideos API (`desync run` passes it on), never from the movie header.
// DEEPEEL_BIZHAWK_SRC: BizHawk git checkout (~/dev/BizHawk).  DEEPEEL_CYGNE_DIR: build cache (~/.cache/deepeel).
// DEEPEEL_CYGNE_SCRIPT: tools/cygne_ref/build.sh, when it is not beside the build directory.
#include "desync_src.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// the cygne_ref of one release, built on first use; NULL with du_err set
char *dp_cygne_prepare(const char *emulator) {
    const char *version = strrchr(emulator, ' ');
    version = version ? version + 1 : emulator;
    if (!*version || strspn(version, "0123456789.") != strlen(version)) {
        snprintf(du_err, sizeof du_err, "no BizHawk release in \"%s\"", emulator);
        return NULL;
    }
    const char *home = getenv("HOME"), *cache = getenv("DEEPEEL_CYGNE_DIR"), *checkout = getenv("DEEPEEL_BIZHAWK_SRC");
    const char *script = getenv("DEEPEEL_CYGNE_SCRIPT");
    char *dir = cache && *cache ? du_fmt("%s/cygne-%s", cache, version) : du_fmt("%s/.cache/deepeel/cygne-%s", home ? home : ".", version);
    char *bin = du_fmt("%s/cygne_ref", dir);
    char *self = du_self_exe(), *selfdir = self ? du_dirname(self) : du_fmt(".");
    char *build = script && *script ? du_fmt("%s", script) : du_fmt("%s/../tools/cygne_ref/build.sh", selfdir);
    char *builddir = du_dirname(build), *driver = du_fmt("%s/cygne_ref.cpp", builddir);
    struct stat bs, ds;   // a driver newer than its binary is built again
    if (access(bin, X_OK) || (!stat(bin, &bs) && !stat(driver, &ds) && ds.st_mtime > bs.st_mtime)) {
        char *source = checkout && *checkout ? du_fmt("%s", checkout) : du_fmt("%s/dev/BizHawk", home ? home : ".");
        Proc p = {0};
        sv_add(&p.argv, "sh"); sv_add(&p.argv, build); sv_add(&p.argv, source); sv_add(&p.argv, version); sv_add(&p.argv, dir);
        const int rc = du_run(&p, NULL);
        sv_free(&p.argv);
        free(source);
        if (rc || access(bin, X_OK)) {
            snprintf(du_err, sizeof du_err, "cannot build the Cygne core of BizHawk %s (see DEEPEEL_BIZHAWK_SRC)", version);
            free(bin); bin = NULL;
        }
    }
    free(self); free(selfdir); free(build); free(builddir); free(driver);
    free(dir);
    return bin;
}

static int extract(const char *movie, const char *member, const char *dir) {
    size_t n = 0;
    uint8_t *data = du_zip_member(movie, member, &n);
    if (!data) return 0;
    char *path = du_fmt("%s/%s", dir, member);
    const int ok = du_write_file(path, data, n);
    free(path); free(data);
    return ok;
}

int dp_desync_cygne_reference(int argc, char **argv) {
    const char *pos[4] = {0};
    long frames = -1, from = 1;
    int np = 0;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atol(argv[++i]);
        else if (!strcmp(argv[i], "--from-frame") && i + 1 < argc) from = atol(argv[++i]);
        else if (np < 4 && argv[i][0] != '-') pos[np++] = argv[i];
        else { np = -1; break; }
    }
    if (np != 4 || from < 1 || !frames) {
        fprintf(stderr, "usage: deepeel desync cygne-reference EMULATOR ROM MOVIE OUT.dsy [--frames N] [--from-frame N]\n");
        return 2;
    }
    const char *emulator = pos[0], *rom = pos[1], *movie = pos[2], *out = pos[3];
    char *bin = dp_cygne_prepare(emulator);
    if (!bin) { fprintf(stderr, "cygne-reference: %s\n", du_err); return 2; }
    char *dir = du_fmt("%s.movie", out), *pipe = du_fmt("%s.pipe", out);
    mkdir(dir, 0700);
    int rc = 2;
    if (!extract(movie, "Input Log.txt", dir) || !extract(movie, "SyncSettings.json", dir)) {
        fprintf(stderr, "cygne-reference: %s: not a BK2 with an input log and sync settings\n", movie);
    } else {
        char *self = du_self_exe();
        Proc p = {0};
        sv_add(&p.argv, self ? self : "deepeel"); sv_add(&p.argv, "desync"); sv_add(&p.argv, "ingest");
        sv_add(&p.argv, pipe); sv_add(&p.argv, out);
        sv_add(&p.argv, "--aligned"); sv_add(&p.argv, "--platform"); sv_add(&p.argv, "ws");   // records are completed movie frames
        // the last record ingest waits for: the requested one, else the movie's own end
        if (frames > 0) { sv_add(&p.argv, "--last"); sv_addf(&p.argv, "%ld", frames); }
        sv_add(&p.argv, "--");
        sv_add(&p.argv, bin); sv_add(&p.argv, rom); sv_add(&p.argv, dir); sv_add(&p.argv, pipe);
        sv_add(&p.argv, "--from-frame"); sv_addf(&p.argv, "%ld", from);
        if (frames > 0) { sv_add(&p.argv, "--frames"); sv_addf(&p.argv, "%ld", frames); }
        rc = du_run(&p, NULL) ? 1 : 0;
        sv_free(&p.argv);
        free(self);
    }
    const char *members[] = {"Input Log.txt", "SyncSettings.json"};
    for (int i = 0; i < 2; i++) { char *m = du_fmt("%s/%s", dir, members[i]); unlink(m); free(m); }
    rmdir(dir);
    free(dir); free(pipe); free(bin);
    return rc;
}
