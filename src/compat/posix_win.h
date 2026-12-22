// Windows only: POSIX calls the sources use that mingw lacks, force-included in every C file of the Windows build
// (-include, see CMakeLists.txt); implemented in posix_win.c. The Linux build never sees this directory. Only stdio.h/stddef.h
// are pulled in: io.h and windows.h declare read/write/byte, which the sources define themselves.
#ifndef DP_POSIX_WIN_H
#define DP_POSIX_WIN_H
#ifdef _WIN32
#include <stddef.h>
#include <stdio.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/stat.h>
_CRTIMP int __cdecl _commit(int);
int __cdecl _mkdir(const char *);
#define fsync _commit
// POSIX rename replaces an existing destination (the live .frame/.st publication relies on it); the CRT's does not
int dp_rename(const char *from, const char *to);
#define rename dp_rename
// mkdir(path, mode) -> _mkdir(path); the one-argument declaration in mingw's io.h/direct.h is renamed, not broken
#define DP_MKSEL(a, b, n, ...) n
#define mkdir(...) DP_MKSEL(__VA_ARGS__, dp_mkdir2, dp_mkdir1)(__VA_ARGS__)
#define dp_mkdir2(p, m) _mkdir(p)
#define lstat stat
#define O_CLOEXEC 0
#ifndef O_DIRECTORY
#define O_DIRECTORY 0
#endif
#define _SC_NPROCESSORS_ONLN 84
#define _SC_PAGESIZE 30
#ifndef SIGUSR1
#define SIGUSR1 30
#endif
#ifndef SIGALRM
#define SIGALRM 14
#endif
#ifndef SIGKILL
#define SIGKILL 9
#endif
#ifndef SIGPIPE
#define SIGPIPE 13
#endif
#ifndef SIGHUP
#define SIGHUP 1
#endif
#ifndef SIGQUIT
#define SIGQUIT 3
#endif
long long pread(int fd, void *buf, size_t n, long long off);
long long pwrite(int fd, const void *buf, size_t n, long long off);
char *realpath(const char *path, char *out);
int posix_fallocate(int fd, long long off, long long len);
FILE *fmemopen(void *buf, size_t len, const char *mode);
FILE *open_memstream(char **buf, size_t *size);
void *memmem(const void *h, size_t hl, const void *n, size_t nl);
char *strcasestr(const char *h, const char *n);
char *strndup(const char *s, size_t n);
long long getline(char **line, size_t *cap, FILE *f);
int setenv(const char *name, const char *value, int overwrite);
int unsetenv(const char *name);
long sysconf(int name);
long long readlink(const char *path, char *buf, size_t n);
void *dp_timer_start(unsigned seconds, volatile sig_atomic_t *stop);
void dp_timer_stop(void *timer);
char *dp_which(const char *name);
// sigaction/sigemptyset over signal(): the campaign only installs a plain handler for SIGINT
struct sigaction { void (*sa_handler)(int); int sa_flags; int sa_mask; };
static inline int sigemptyset(int *m) { *m = 0; return 0; }
static inline int sigaction(int sig, const struct sigaction *a, struct sigaction *old) {
    void (*prev)(int) = signal(sig, a ? a->sa_handler : SIG_DFL);
    if (prev == SIG_ERR) return -1;
    if (old) { old->sa_handler = prev; old->sa_flags = 0; old->sa_mask = 0; }
    return 0;
}
// open_memstream is a temporary file read back by fclose (dp_fclose, posix_win.c)
int dp_fclose(FILE *f);
#define fclose dp_fclose
#include <stdarg.h>
int vasprintf(char **out, const char *fmt, va_list ap);
int asprintf(char **out, const char *fmt, ...);
#endif
#endif
