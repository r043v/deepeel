// desync: find where two emulations of the same input stop agreeing.
#include "core/desync.h"
#include "core/dsy_reader.h"
#include "core/dputil.h"
#include "core/dpmasks.h"
#include "platform/pce/pce.h"
#include "core/landmarks.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int dp_desync_bizhawk_reference(int argc, char **argv);
int dp_desync_explain(int argc, char **argv);
int dp_desync_fceux_reference(int argc, char **argv);
int dp_desync_first(int argc, char **argv);
int dp_desync_gambatte_reference(int argc, char **argv);
int dp_desync_hw(int argc, char **argv);
int dp_desync_ingest(int argc, char **argv);
int dp_desync_inspect_session(const char *deepeel, const char *dir);
int dp_desync_log(int argc, char **argv);
int dp_desync_lr_feed(int argc, char **argv);
int dp_desync_lr_reference(int argc, char **argv);
int dp_desync_ng_events(int argc, char **argv);
int dp_desync_run(int argc, char **argv);
int dp_desync_snes_reference(int argc, char **argv);
int dp_desync_spins(int argc, char **argv);
int dp_desync_timeline(int argc, char **argv);
int dp_desync_timing(int argc, char **argv);
int dp_desync_tracecmp(int argc, char **argv);

// The PC Engine movie reader tells an emulating host which frame cut recorded the movie; nothing is emulated here.
void dp_pce_reference(int pcehawk) { (void)pcehawk; }

// deepeel desync masks MOVIE OUT [--port N]: one controller (1 = first) as one byte per frame (the bizhawk_dsy / lr_dsy input)
static int cmd_masks(int argc, char **argv) {
    int port = 0;
    if (argc == 4 && !strcmp(argv[2], "--port")) { port = atoi(argv[3]) - 1; argc = 2; }
    if (argc != 2) { fprintf(stderr, "usage: deepeel desync masks MOVIE OUT.masks [--port N]\n"); return 2; }
    size_t n; uint8_t *m = dp_movie_masks_port(argv[0], port, &n);
    if (!m || !du_write_file(argv[1], m, n)) { fprintf(stderr, "desync masks: %s\n", du_err); return 2; }
    fprintf(stderr, "%zu frames\n", n); free(m); return 0;
}

// deepeel desync A.dsy B.dsy [--window N] [--offset-a N] [--offset-b N] [--show K] [--search N] [--ignore block:lo-hi]... [--ring DIR]
// --search N: B may drift by up to N frames (a real BIOS boots in more frames than the HLE hand-off, so the TAS
// inputs land 240 frames apart on Clockwork Knight): the offset is searched at the first frame and re-searched
// whenever a compared frame differs by more than a few thousand bytes, each adoption being reported
// compares two per-frame state streams (src/core/desync.h) and reports the first divergence with the last N frames
static int cmd_desync(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[2], "pack")) {   // deepeel desync pack IN OUT [--snap N] [--aligned]: rewrite any DSY in the standard layout
        const char *in = NULL, *out = NULL; unsigned snap = dp_dsy_env_interval(); int aligned = -1;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "--snap") && i + 1 < argc) snap = (unsigned)strtoul(argv[++i], NULL, 10);
            else if (!strcmp(argv[i], "--aligned")) aligned = 1;
            else if (!in) in = argv[i]; else if (!out) out = argv[i];
            else { fprintf(stderr, "deepeel desync pack: unexpected %s\n", argv[i]); return 2; }
        }
        if (!in || !out) { fprintf(stderr, "usage: deepeel desync pack IN OUT [--snap N] [--aligned]\n"); return 2; }
        DsyReader r; if (!dsy_open(&r, in, 0)) return 1;
        r.allow_empty = 1;
        if (aligned < 0) aligned = r.magic == '2' || (r.magic == '3' && r.aligned);
        DpDsyWriter w; if (!dp_dsy_open_ex(&w, out, aligned, snap)) { dsy_close(&r); fprintf(stderr, "deepeel desync pack: cannot create %s\n", out); return 1; }
        DsyRec rec; unsigned long n = 0; int rc;
        while ((rc = dsy_next(&r, &rec)) > 0) {
            const char *nm[64]; const uint8_t *dt[64]; uint32_t ln[64]; unsigned k = rec.n < 64 ? rec.n : 64;
            for (unsigned q = 0; q < k; q++) { nm[q] = rec.b[q].name; dt[q] = rec.b[q].d; ln[q] = rec.b[q].len; }
            dp_dsy_frame(&w, rec.frame, k, nm, dt, ln); dsy_rec_free(&rec); n++;
        }
        dp_dsy_close(&w); dsy_close(&r);
        if (rc < 0) { fprintf(stderr, "deepeel desync pack: %s is damaged\n", in); return 1; }
        printf("packed %lu records -> %s (snapshot every %u)\n", n, out, snap); return 0;
    }
    if (argc >= 6 && !strcmp(argv[2], "image")) {   // desync image A.dsy3 FRAME OUT.ppm [--width W --height H]: one frame's "image" block as PPM
        // FRAME may be a range FIRST-LAST[:STEP]; OUT.ppm then holds a %u that receives the frame number
        char *dash = strchr(argv[4], '-');
        const uint32_t want = (uint32_t)strtoul(argv[4], NULL, 10);
        const uint32_t last = dash ? (uint32_t)strtoul(dash + 1, NULL, 10) : want;
        const char *colon = dash ? strchr(dash, ':') : NULL;
        const uint32_t step = colon ? (uint32_t)strtoul(colon + 1, NULL, 10) : 1;
        unsigned w = 320, h = 224;
        for (int i = 6; i + 1 < argc; i += 2) { if (!strcmp(argv[i], "--width")) w = (unsigned)atoi(argv[i + 1]); else if (!strcmp(argv[i], "--height")) h = (unsigned)atoi(argv[i + 1]); }
        DsyReader r; if (!dsy_open(&r, argv[3], 0)) return 1;
        r.allow_empty = 1;
        DsyRec rec; int rc, found = 0;
        const int ranged = dash != NULL;
        while ((ranged || !found) && (rc = dsy_next(&r, &rec)) > 0) {
            if (rec.frame >= want && rec.frame <= last && (rec.frame - want) % (step ? step : 1) == 0)
                for (unsigned q = 0; q < rec.n; q++)
                    if (!strcmp(rec.b[q].name, "image") && rec.b[q].len >= w * h * 3) {
                        char name[512];
                        if (ranged) snprintf(name, sizeof name, argv[5], rec.frame);   // the user's OUT pattern holds one %u
                        else snprintf(name, sizeof name, "%s", argv[5]);
                        FILE *o = fopen(name, "wb");
                        if (o) { fprintf(o, "P6\n%u %u\n255\n", w, h); fwrite(rec.b[q].d, 1, (size_t)w * h * 3, o); fclose(o); found = 1; }
                    }
            const int done = rec.frame >= last;
            dsy_rec_free(&rec);
            if (done) break;
        }
        dsy_close(&r);
        if (!found) { fprintf(stderr, "deepeel desync image: no image block at frame %u in %s\n", want, argv[3]); return 1; }
        return 0;
    }
    if (argc >= 3 && !strcmp(argv[2], "inspect")) {
        int start = 3, json = 0, sampled = 0, domain_count = 0, sustain = 0;
        unsigned nign = 0; DpDsyIgnore ign[32];
        char *domains[32]; const char *platform = NULL;
        while (start < argc) {
            if (!strcmp(argv[start], "--json")) {
                json = 1;
                start++;
            } else if (!strcmp(argv[start], "--platform") && start + 1 < argc) {
                platform = argv[start + 1];
                start += 2;
            } else if (!strcmp(argv[start], "--sampled")) {
                sampled = 1;
                start++;
            } else if (!strcmp(argv[start], "--sustain") && start + 1 < argc) {
                sustain = atoi(argv[start + 1]);
                start += 2;
            } else if (!strcmp(argv[start], "--ignore") && start + 1 < argc && nign < 32) {
                char *spec = argv[start + 1], *colon = strchr(spec, ':'), *dash = colon ? strchr(colon, '-') : NULL;
                if (!dash || colon - spec >= (long)sizeof ign[0].block) { fprintf(stderr, "desync inspect: --ignore DOMAIN:LO-HI\n"); return 2; }
                memset(&ign[nign], 0, sizeof ign[nign]);
                memcpy(ign[nign].block, spec, (size_t)(colon - spec));
                ign[nign].lo = (uint32_t)strtoul(colon + 1, NULL, 0); ign[nign].hi = (uint32_t)strtoul(dash + 1, NULL, 0); nign++;
                start += 2;
            } else if (!strcmp(argv[start], "--domain") && start + 1 < argc && domain_count < 32 &&
                       argv[start + 1][0] && strlen(argv[start + 1]) < 24 &&
                       strspn(argv[start + 1], "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") ==
                       strlen(argv[start + 1])) {
                domains[domain_count++] = argv[start + 1];
                start += 2;
            } else break;
        }
        if (argc - start < 2 || argv[start][0] == '-') {
            fprintf(stderr, "usage: deepeel desync inspect [--json] [--sampled] [--sustain N] [--platform NAME] [--ignore DOMAIN:LO-HI]... [--domain NAME]... baseline.dsy candidate.dsy...\n");
            return 2;
        }
        return dp_dsy_inspect_ex(argc - start, argv + start, stdout, json, domain_count, domains, sampled, ign, nign, sustain, dp_landmarks(platform));
    }
    if (argc < 4) { fprintf(stderr, "usage: deepeel desync A.dsy B.dsy [--domain NAME] [--live-b] [--from FRAME] [--window N] [--offset-a N] [--offset-b N] [--show K] [--ranges] [--baseline] [--search N] [--tolerance N] [--ignore block:lo-hi] [--ring DIR]\n"); return 2; }
    DpDsyOptions o; DpDsyIgnore ign[32]; const char *selected[32];
    memset(&o, 0, sizeof o);
    for (int i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "--window") && i + 1 < argc) o.window = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--from") && i + 1 < argc) o.from = (uint32_t)strtoul(argv[++i], NULL, 10);
        else if (!strcmp(argv[i], "--offset-a") && i + 1 < argc) o.offset_a = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--offset-b") && i + 1 < argc) o.offset_b = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--search") && i + 1 < argc) o.search = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--tolerance") && i + 1 < argc) o.tolerance = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--show") && i + 1 < argc) o.show = (unsigned)atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ring") && i + 1 < argc) o.ring_dir = argv[++i];
        else if (!strcmp(argv[i], "--ranges")) o.ranges = 1;
        else if (!strcmp(argv[i], "--live-b")) o.live_b = 1;
        else if (!strcmp(argv[i], "--domain") && i + 1 < argc && o.domain_count < 32)
            selected[o.domain_count++] = argv[++i];
        else if (!strcmp(argv[i], "--baseline")) o.baseline = 1;
        else if (!strcmp(argv[i], "--ignore") && i + 1 < argc && o.nignore < 32) {
            char *a = argv[++i], *c = strchr(a, ':');
            DpDsyIgnore *g = &ign[o.nignore];
            if (!c) { fprintf(stderr, "--ignore wants block:lo-hi (hex)\n"); return 2; }
            snprintf(g->block, sizeof g->block, "%.*s", (int)(c - a), a);
            g->lo = (uint32_t)strtoul(c + 1, &c, 16);
            g->hi = *c == '-' ? (uint32_t)strtoul(c + 1, NULL, 16) : g->lo;
            o.nignore++;
        } else { fprintf(stderr, "desync: unknown option %s\n", argv[i]); return 2; }
    }
    o.ignore = ign;
    o.domains = o.domain_count ? selected : NULL;
    uint32_t n = 0;
    int rc = dp_dsy_compare(argv[2], argv[3], &o, stdout, &n);
    return rc < 0 ? 2 : rc;
}

static const char *const USAGE =
    "usage: desync A.dsy B.dsy [options]        first diverging frame of two captures\n"
    "       desync run ...                      capture and compare an emulation and its reference\n"
    "       desync inspect|pack|image ...       read, rewrite or picture captures\n"
    "       desync first|timeline|timing|trace-cmp|log|hw|events|spins|explain ...\n"
    "       desync watch|masks|ingest ...\n";

int main(int argc, char **argv) {
    if (argc < 2 || !strcmp(argv[1], "--help") || !strcmp(argv[1], "-h")) { fputs(USAGE, argc < 2 ? stderr : stdout); return argc < 2 ? 2 : 0; }
    if (strcmp(argv[1], "desync")) {   // `desync X` and `<host> desync X` are the same command
        char **v = malloc((size_t)(argc + 2) * sizeof *v);
        if (!v) return 1;
        v[0] = argv[0]; v[1] = "desync";
        for (int i = 1; i <= argc; i++) v[i + 1] = argv[i];
        argv = v; argc++;
    }
    if (argc < 3) { fputs(USAGE, stderr); return 2; }
    if (!strcmp(argv[2], "explain")) return dp_desync_explain(argc - 3, argv + 3);
    if (!strcmp(argv[2], "log")) return dp_desync_log(argc - 3, argv + 3);
    if (!strcmp(argv[2], "hw")) return dp_desync_hw(argc - 3, argv + 3);
    if (!strcmp(argv[2], "spins")) return dp_desync_spins(argc - 3, argv + 3);
    if (!strcmp(argv[2], "first")) return dp_desync_first(argc - 3, argv + 3);
    if (!strcmp(argv[2], "timeline")) return dp_desync_timeline(argc - 3, argv + 3);
    if (!strcmp(argv[2], "trace-cmp")) return dp_desync_tracecmp(argc - 3, argv + 3);
    if (!strcmp(argv[2], "timing")) return dp_desync_timing(argc - 3, argv + 3);
    if (!strcmp(argv[2], "events")) return dp_desync_ng_events(argc - 3, argv + 3);
    if (!strcmp(argv[2], "snes-reference")) return dp_desync_snes_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "gambatte-reference")) return dp_desync_gambatte_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "fceux-reference")) return dp_desync_fceux_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "bizhawk-reference")) return dp_desync_bizhawk_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "lr-reference")) return dp_desync_lr_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "ingest")) return dp_desync_ingest(argc - 3, argv + 3);
    if (!strcmp(argv[2], "lr-feed")) return dp_desync_lr_feed(argc - 3, argv + 3);
    if (!strcmp(argv[2], "masks")) return cmd_masks(argc - 3, argv + 3);
    if (!strcmp(argv[2], "watch")) {   // alias of `desync run --watch`
        char **v = malloc((size_t)(argc + 1) * sizeof *v); int n = 0; v[n++] = "--watch";
        for (int i = 3; i < argc; i++) v[n++] = argv[i];
        return dp_desync_run(n, v);
    }
    if (!strcmp(argv[2], "run")) return dp_desync_run(argc - 3, argv + 3);
    struct stat path;
    if (argc == 4 && !strcmp(argv[2], "inspect") && !stat(argv[3], &path) && S_ISDIR(path.st_mode))
        { char *self = du_self_exe(); return dp_desync_inspect_session(self ? self : argv[0], argv[3]); }
    return cmd_desync(argc, argv);
}
