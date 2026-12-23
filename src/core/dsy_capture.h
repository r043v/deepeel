// dsy_capture.h: one frame of a deepeel machine written as a DSY4 record.
#ifndef DP_DSY_CAPTURE_H
#define DP_DSY_CAPTURE_H
#include "desync/desync.h"
#include "dsy4/domain_map.h"
struct DpMachine;
int dp_dsy_capture(DpDsyWriter *w, struct DpMachine *m, uint32_t frame);
void dp_dsy_sh2_stop(FILE *out, uint32_t pc, uint32_t pr, uint32_t r4);
// A machine that only lists its areas (`domains`, `events` of DpMachine) needs no map of its own: this builds one from them.  NULL when it has neither.
DpDomainMap *dp_dm_adopt(struct DpMachine *m);
DpDm *dp_dm_machine_events(DpDomainMap *map, struct DpMachine *m);   // adds the "events" domain (the machine's `events` rows, 16 bytes each); NULL without `events`
// gb-boot: a real boot ROM against the boot ROM HLE at the hand-off (src/core/desync_gbboot.c); 0 identical, 1 diverged, 2 error
int dp_desync_gbboot(int argc, char **argv);
int dp_platform_explore_cmd(const char *name, const char *out[3]);   // shared by desync run and the auto campaign
#endif
