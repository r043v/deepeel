// Windows only: process control the campaign and the desync tools use (posix_win.c). Included by the files that signal or spawn.
#ifndef DP_COMPAT_PROC_H
#define DP_COMPAT_PROC_H
#ifdef _WIN32
#include <stddef.h>
#include <stdio.h>
#include <sys/types.h>
int dp_kill(int pid, int sig);
#define kill dp_kill
#define killpg(p, s) dp_kill(-(p), (s))
#ifndef SIGCONT
#define SIGCONT 18
#endif
#ifndef SIGSTOP
#define SIGSTOP 19
#endif
// Starts argv[0] with argv; log: stdout+stderr go to that file; capfd: stdout is a pipe whose read end comes back (a CRT fd);
// background: lowest priority. envp NULL inherits the environment. Returns the process id, -1 on failure.
int dp_spawn(char *const *argv, char *const *envp, const char *cwd, const char *log, int *capfd, int background);
int dp_named_reader(const char *name);
int dp_spawn_scout(char *const *argv, const char *cwd, int *capfd);
double dp_proc_cpu_seconds(int pid);
#define _SC_CLK_TCK 2
#define DP_MTIME_NS(st) ((long long)(st).st_mtime * 1000000000LL)
#endif
#endif
