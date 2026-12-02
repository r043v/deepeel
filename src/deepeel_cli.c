#include "deepeel.h"
#include "core/dputil.h"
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

int main(int argc, char **argv) {
    if (argc < 3 || strcmp(argv[1], "desync")) return deepeel_main(argc, argv);
    if (!strcmp(argv[2], "explain")) return dp_desync_explain(argc - 3, argv + 3);
    if (!strcmp(argv[2], "first")) return dp_desync_first(argc - 3, argv + 3);
    if (!strcmp(argv[2], "timeline")) return dp_desync_timeline(argc - 3, argv + 3);
    if (!strcmp(argv[2], "trace-cmp")) return dp_desync_tracecmp(argc - 3, argv + 3);
    if (!strcmp(argv[2], "timing")) return dp_desync_timing(argc - 3, argv + 3);
    if (!strcmp(argv[2], "snes-reference")) return dp_desync_snes_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "gambatte-reference")) return dp_desync_gambatte_reference(argc - 3, argv + 3);
    if (!strcmp(argv[2], "run")) return dp_desync_run(argc - 3, argv + 3);
    struct stat path;
    if (argc == 4 && !strcmp(argv[2], "inspect") && !stat(argv[3], &path) && S_ISDIR(path.st_mode))
        { char *self = du_self_exe(); return dp_desync_inspect_session(self ? self : argv[0], argv[3]); }
    return deepeel_main(argc, argv);
}
