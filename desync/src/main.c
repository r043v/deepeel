// desync: find where two emulations of the same input stop agreeing.
// Everything that works on captures is here.  What drives an emulator (run, watch, the *-reference recorders, masks) needs movie
// formats and machine cores: those subcommands are handed to deepeel (DEEPEEL=/path/to/deepeel, else the PATH).
#include "desync/cli.h"
#include "desync/util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char *const g_relay[] = { "run", "watch", "masks", "gb-boot", "saturn-video", "lr-feed", "lr-reference", "snes-reference",
                                       "gambatte-reference", "fceux-reference", "bizhawk-reference", "cygne-reference" };

static int relay(int argc, char **argv) {
    const char *env = getenv("DEEPEEL");
    char *exe = env && *env ? strdup(env) : du_which("deepeel");
    if (!exe) { fprintf(stderr, "desync %s: needs deepeel (set DEEPEEL=/path/to/deepeel or put it on the PATH)\n", argv[1]); return 2; }
    Proc p; memset(&p, 0, sizeof p);
    sv_add(&p.argv, exe); sv_add(&p.argv, "desync");
    for (int i = 1; i < argc; i++) sv_add(&p.argv, argv[i]);
    const int rc = du_run(&p, NULL);
    if (rc < 0) fprintf(stderr, "desync %s: cannot start %s: %s\n", argv[1], exe, du_err);
    sv_free(&p.argv); free(exe);
    return rc < 0 ? 2 : rc;
}

int main(int argc, char **argv) {
    if (argc >= 2 && !strcmp(argv[1], "desync")) { argc--; argv++; }   // the spelling of `deepeel desync ...`, used by the capture supervisor
    if (argc >= 2) {
        if (!strcmp(argv[1], "--version")) { puts("desync " DESYNC_VERSION); return 0; }
        for (size_t i = 0; i < sizeof g_relay / sizeof *g_relay; i++) if (!strcmp(argv[1], g_relay[i])) return relay(argc, argv);
        struct stat st;
        if (argc == 3 && !strcmp(argv[1], "inspect") && !stat(argv[2], &st) && S_ISDIR(st.st_mode)) return relay(argc, argv);   // a session folder
    }
    return dp_desync_main(argc, argv);
}
