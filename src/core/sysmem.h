// system memory figures in bytes, one reader for every host: /proc/meminfo on Linux, GlobalMemoryStatusEx on Windows
#ifndef DP_SYSMEM_H
#define DP_SYSMEM_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#endif

typedef struct { uint64_t avail, total, swap_total, swap_free; } DpSysMem;

// 1 when the figures could be read (avail and total at least)
static inline int dp_sysmem(DpSysMem *m) {
    memset(m, 0, sizeof *m);
#ifdef _WIN32
    MEMORYSTATUSEX s; s.dwLength = sizeof s;
    if (!GlobalMemoryStatusEx(&s)) return 0;
    m->avail = s.ullAvailPhys; m->total = s.ullTotalPhys;
    m->swap_total = s.ullTotalPageFile > s.ullTotalPhys ? s.ullTotalPageFile - s.ullTotalPhys : 0;   // the page file alone, as /proc's SwapTotal
    m->swap_free = s.ullAvailPageFile > s.ullAvailPhys ? s.ullAvailPageFile - s.ullAvailPhys : 0;
    return m->total != 0;
#else
    FILE *f = fopen("/proc/meminfo", "r");
    if (!f) return 0;
    char l[160]; unsigned long long kb;
    while (fgets(l, sizeof l, f)) {
        if (sscanf(l, "MemAvailable: %llu", &kb) == 1) m->avail = kb << 10;
        else if (sscanf(l, "MemTotal: %llu", &kb) == 1) m->total = kb << 10;
        else if (sscanf(l, "SwapTotal: %llu", &kb) == 1) m->swap_total = kb << 10;
        else if (sscanf(l, "SwapFree: %llu", &kb) == 1) m->swap_free = kb << 10;
    }
    fclose(f);
    return m->total != 0;
#endif
}
// the directory of the campaign's live files (screens, phase, flags): memory only on Linux, the temp directory elsewhere
static inline const char *dp_shm_dir(void) {
#ifdef _WIN32
    static char d[520];
    if (!d[0]) {
        const char *t = getenv("TEMP"); if (!t || !*t) t = getenv("TMP"); if (!t || !*t) t = ".";
        snprintf(d, sizeof d, "%s", t);
        for (char *c = d; *c; c++) if (*c == '\\') *c = '/';
    }
    return d;
#else
    return "/dev/shm";
#endif
}
#endif
