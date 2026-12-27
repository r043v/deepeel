// Static analysis of a Saturn disc (`deepeel saturn static`): the code of every file of the disc, the sound drivers and
// the effect programs, written as deepeel coverage v1 lines that the recompiler reads as they are.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
// `profiles` are coverage v1 files of played sessions: they say where the files are loaded.  `bios` may be NULL.
// Returns 0 when `out` is written.
int dp_saturn_static(const char *disc, const char *const *profiles, unsigned profile_count, const char *bios, const char *out);
#ifdef __cplusplus
}
#endif
