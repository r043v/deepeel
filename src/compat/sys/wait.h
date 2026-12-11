// Windows only: process status macros over a Win32 exit code (posix_win.c: waitpid on process handles).
#ifndef DP_COMPAT_WAIT_H
#define DP_COMPAT_WAIT_H
#include <sys/types.h>
#define WNOHANG 1
#define WIFEXITED(s) (((s) & 0x7f) == 0)
#define WEXITSTATUS(s) (((s) >> 8) & 0xff)
#define WIFSIGNALED(s) (((s) & 0x7f) != 0)
#define WTERMSIG(s) ((s) & 0x7f)
typedef int pid_t_dp;
pid_t waitpid(pid_t pid, int *status, int options);
#endif
