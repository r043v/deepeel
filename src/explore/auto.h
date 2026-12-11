// auto.h: the autonomous coverage campaign (`deepeel ROM [OVERFLOW_DIR]`)
#ifndef DP_AUTO_H
#define DP_AUTO_H
#include <stddef.h>
// exe: this executable (children are `exe [platform] explore ...`); platform: gb, nes, pce, md, sms, gg, sg, msx, ngp or ws; overflow: optional disk for the bulk data; outdir: small outputs (PNG, reports)
void dp_auto_force_movie(const char *path);
void dp_auto_set_limits(unsigned seconds, unsigned plateau_seconds);   // end the campaign on time, or on no new coverage
// `builder` (m0boy) turns the coverage into a native scout once the campaign levels off; NULL: no scout
void dp_auto_set_scout(int enabled);
int dp_auto_state(const char *outdir, const char *name);
int dp_auto_child_option(const char *opt);        // 1 flag, 2 flag + value, 0 not a kernel option the campaign forwards
void dp_auto_add_child_arg(const char *arg);      // forwarded to every exploration child, in order
int dp_auto_snapshot_search(const char *outdir, const char *platform, const char *target);
int dp_auto_campaign(const char *exe, const char *platform, const char *rom, const char *overflow, size_t rom_size, const char *outdir, const char *name, const char *const *ids, size_t nids, const char *boot_profile);
#endif
