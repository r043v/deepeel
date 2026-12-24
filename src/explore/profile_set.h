// profile_set.h: the recompiler's profile of a campaign (DpPlatInfo.profile_opt), a set of text lines merged across every
// child, restart and recompiled run.  A file starts with "deepeel-<platform>-<extension>-v1".  The first two fields of a
// line name an entry (Saturn: the opcode alone; GBA: address and size of an instruction in RAM); of two lines for one
// entry the first is kept, except that one whose third field is "natural" replaces one where it is "forced".
#ifndef DP_PROFILE_SET_H
#define DP_PROFILE_SET_H

typedef struct DpProfileSet DpProfileSet;

DpProfileSet *dp_profile_new(void);
void dp_profile_merge(DpProfileSet *s, const char *path);                       // a file that is missing or not a profile adds nothing
void dp_profile_merge_dir(DpProfileSet *s, const char *dir, const char *ext);   // every *.<ext>
int dp_profile_save(const DpProfileSet *s, const char *path, const char *platform, const char *ext);   // sorted, atomic; an empty set writes nothing
void dp_profile_free(DpProfileSet *s);

#endif
