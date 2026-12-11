// Windows only: getrusage/setpriority/wait4 over Win32 process times (posix_win.c).
#ifndef DP_COMPAT_RESOURCE_H
#define DP_COMPAT_RESOURCE_H
#include <sys/types.h>
#include <time.h>
struct dp_tv { long tv_sec; long tv_usec; };
struct rusage { struct dp_tv ru_utime, ru_stime; long ru_maxrss; };
#define PRIO_PROCESS 0
#define RUSAGE_SELF 0
#define RUSAGE_CHILDREN -1
typedef int clockid_t_dp;
int getrusage(int who, struct rusage *r);
static inline int setpriority(int w, int id, int p) { (void)w; (void)id; (void)p; return 0; }
pid_t wait4(pid_t pid, int *status, int options, struct rusage *ru);
#endif
