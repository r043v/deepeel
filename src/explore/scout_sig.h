// What a published native scout was made from, so that a later run of the campaign can play it without building it
// again, and what it costs against what it finds.
#pragma once
#include <stddef.h>

typedef struct { char text[3000]; } DpScoutSig;   // "" when the machine or the inputs cannot be identified

// rom: the cartridge or disc file.  system: the native project system.  config: the machine of the run
// (DEEPEEL_STATE_CONFIG).  The revision is the fingerprint of the running executable: it embeds the recompiler and
// the runtime sources a build is made from.
void dp_scout_sig(DpScoutSig *s, const char *rom, const char *system, const char *config);
// Copies `built` to <outdir>/scout.good and describes it in scout.good.sig, both by rename; good: the published
// path.  code: ROM bytes of code the build was made from.  0: not published.
int dp_scout_publish(const DpScoutSig *s, const char *built, const char *outdir, size_t code, char *good, size_t cap);
// 1: <outdir>/scout.good was made from these inputs and is whole.  0 with *why NULL: none was kept.
int dp_scout_reuse(const DpScoutSig *s, const char *outdir, char *good, size_t cap, size_t *code, const char **why);

// Observations of one campaign, CPU seconds of all the processes involved.
typedef struct {
    unsigned builds;
    double build_cpu, pass_cpu;        // the builds with their coverage export; the scout passes
    unsigned long long bytes;          // new code the scouts reported
    unsigned long long inst_bytes;     // what the instrumented workers added
    double inst_cpu;
} DpScoutCost;
// CPU seconds the instrumented side would have needed for the scouts' bytes, less what the scouts cost.
// per_build: the same for one average build and its passes, the estimate for the next one.  0: nothing to compare.
int dp_scout_net(const DpScoutCost *c, double *so_far, double *per_build);
