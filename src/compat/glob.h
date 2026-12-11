// Windows only: glob over FindFirstFile (posix_win.c); patterns with a wildcard in the last path component only.
#ifndef DP_COMPAT_GLOB_H
#define DP_COMPAT_GLOB_H
#include <stddef.h>
typedef struct { size_t gl_pathc; char **gl_pathv; size_t gl_offs; } glob_t;
#define GLOB_NOMATCH 3
int glob(const char *pat, int flags, int (*err)(const char *, int), glob_t *g);
void globfree(glob_t *g);
#endif
