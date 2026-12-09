#include "deepeel.h"
#include "core/dputil.h"
#include "core/dpmasks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int dp_desync_explain(int argc, char **argv);
int dp_desync_first(int argc, char **argv);
int dp_desync_timeline(int argc, char **argv);
int dp_desync_timing(int argc, char **argv);
int dp_desync_tracecmp(int argc, char **argv);
int dp_desync_run(int argc, char **argv);
int dp_desync_inspect_session(const char *deepeel, const char *dir);
int dp_desync_snes_reference(int argc, char **argv);
int dp_desync_gambatte_reference(int argc, char **argv);
int dp_desync_bizhawk_reference(int argc, char **argv);
int dp_desync_fceux_reference(int argc, char **argv);
int dp_desync_lr_reference(int argc, char **argv);
int dp_desync_lr_feed(int argc, char **argv);
int dp_desync_ingest(int argc, char **argv);

// deepeel desync masks MOVIE OUT [--port N]: one controller (1 = first) as one byte per frame (the bizhawk_dsy / lr_dsy input)
static int cmd_masks(int argc, char **argv) {
    int port = 0;
    if (argc == 4 && !strcmp(argv[2], "--port")) { port = atoi(argv[3]) - 1; argc = 2; }
    if (argc != 2) { fprintf(stderr, "usage: deepeel desync masks MOVIE OUT.masks [--port N]\n"); return 2; }
    size_t n; uint8_t *m = dp_movie_masks_port(argv[0], port, &n);
    if (!m || !du_write_file(argv[1], m, n)) { fprintf(stderr, "desync masks: %s\n", du_err); return 2; }
    fprintf(stderr, "%zu frames\n", n); free(m); return 0;
}

int dp_desync_log(int argc, char **argv);
int dp_desync_hw(int argc, char **argv);
int dp_desync_spins(int argc, char **argv);
int dp_desync_ng_events(int argc, char **argv);

int main(int argc, char **argv) {
    if (argc < 3 || strcmp(argv[1], "desync")) return deepeel_main(argc, argv);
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
    return deepeel_main(argc, argv);
}
