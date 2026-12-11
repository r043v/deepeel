// quoting for the commands handed to popen/system: ROM names hold apostrophes ("Link's Awakening").
// POSIX hosts use single quotes; Windows command lines use double quotes
// (dp_popen/dp_system skip it: CreateProcess is given the command line directly).
#ifndef DP_SHQUOTE_H
#define DP_SHQUOTE_H
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define DP_DEVNULL "NUL"
// s as one double-quoted word (truncated, still closed, when out is too small); backslashes before the closing quote are doubled
static inline const char *dp_shquote(const char *s, char *out, size_t n) {
    size_t o = 0, bs = 0;
    if (n < 3) { if (n) out[0] = 0; return out; }
    out[o++] = '"';
    for (; *s && o + 4 < n; s++) {
        if (*s == '"') { out[o++] = '\\'; out[o++] = '"'; bs = 0; continue; }
        bs = *s == '\\' ? bs + 1 : 0;
        out[o++] = *s;
    }
    while (bs-- && o + 2 < n) out[o++] = '\\';
    out[o++] = '"'; out[o] = 0;
    return out;
}
// popen/system without cmd.exe (posix_win.c): the command line goes to CreateProcess as it is, a trailing
// 2>NUL, 2>&1 or >&2 is honoured; no other shell syntax
FILE *dp_popen(const char *cmd, const char *mode);
int dp_pclose(FILE *f);
int dp_system(const char *cmd);
#define pclose dp_pclose
#else
#define DP_DEVNULL "/dev/null"
// s as one single-quoted shell word (truncated, still closed, when out is too small)
static inline const char *dp_shquote(const char *s, char *out, size_t n) {
    size_t o = 0;
    if (n < 3) { if (n) out[0] = 0; return out; }
    out[o++] = '\'';
    for (; *s && o + 6 < n; s++) {
        if (*s == '\'') { out[o++] = '\''; out[o++] = '\\'; out[o++] = '\''; out[o++] = '\''; }
        else out[o++] = *s;
    }
    out[o++] = '\''; out[o] = 0;
    return out;
}
#define dp_popen popen
#define dp_system system
#endif
#endif
