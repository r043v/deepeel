// cli.h: the exploration command line every console shares. A command sets its configuration (the kernel
// defaults, then the platform profile), reads each argument through dp_cli_option and keeps only the options
// that are really its own; what is given on the command line therefore always wins over a default.
#ifndef DP_EXPLORE_CLI_H
#define DP_EXPLORE_CLI_H
#include "core.h"

#define DP_CLI_TAS_MAX 8

typedef struct {
    const char *tas[DP_CLI_TAS_MAX];   // --tas, in order
    int tas_n;
    const char *text, *summary, *map, *cov, *rtcode;   // outputs (--evidence and --romdata live in the config)
    const char *spx;                   // --spx: the machine's driver export (the SPC700 file the recompiler reads)
    const char *watch_dump;            // --watch-dump: the last published frame as a PPM, no window
    int watch;                         // --watch [FPS]: the game screen in a window
    unsigned time_limit;               // --time-limit: seconds before a clean stop
} DpCli;

// How many explorers this host can hold, announced on stderr (--jobs auto).
unsigned dp_cli_auto_jobs(void);
// Reads argv[*i]: 1 consumed (*i is on its last word), 0 not a common option, -1 refused (already said why).
int dp_cli_option(DpCli *x, DpCoreConfig *c, int argc, char **argv, int *i);
// The movie a single exploration replays, NULL without --tas; says which ones are left out.
const char *dp_cli_movie(const DpCli *x);
// The watch window, the kernel run, the frame dump. Returns 1 when the exploration succeeded.
int dp_cli_run(const DpCli *x, const char *id, DpMachine *m, size_t rom_size, DpCoreConfig *c, DpCoreResult *r);
// The report on `out`, then every output file asked for.
void dp_cli_report(const DpCli *x, FILE *out, const char *id, const char *rom, const DpMachine *m,
                   const DpCoreConfig *c, const DpCoreResult *r);

#endif
