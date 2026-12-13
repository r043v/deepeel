// Windows only (see posix_win.h): the POSIX calls the sources use, over the Win32 API.
#ifdef _WIN32
#include <windows.h>
#include <poll.h>
#include <limits.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>

void *memmem(const void *h, size_t hl, const void *n, size_t nl) {
    if (!nl) return (void *)h;
    for (const unsigned char *p = h; hl >= nl; p++, hl--)
        if (*p == *(const unsigned char *)n && !memcmp(p, n, nl)) return (void *)p;
    return NULL;
}
char *strcasestr(const char *h, const char *n) {
    const size_t nl = strlen(n);
    for (; *h; h++) if (!_strnicmp(h, n, nl)) return (char *)h;
    return nl ? NULL : (char *)h;
}
char *strndup(const char *s, size_t n) {
    size_t l = 0; while (l < n && s[l]) l++;
    char *r = malloc(l + 1);
    if (r) { memcpy(r, s, l); r[l] = 0; }
    return r;
}
long long getline(char **line, size_t *cap, FILE *f) {
    size_t n = 0; int c;
    if (!*line || !*cap) { *cap = 256; *line = malloc(*cap); if (!*line) return -1; }
    while ((c = fgetc(f)) != EOF) {
        if (n + 2 > *cap) { char *g = realloc(*line, *cap * 2); if (!g) return -1; *line = g; *cap *= 2; }
        (*line)[n++] = (char)c;
        if (c == '\n') break;
    }
    if (!n) return -1;
    (*line)[n] = 0;
    return (long long)n;
}
int setenv(const char *name, const char *value, int overwrite) {
    if (!overwrite && getenv(name)) return 0;
    return _putenv_s(name, value);
}
int unsetenv(const char *name) { return _putenv_s(name, ""); }
long sysconf(int name) {
    SYSTEM_INFO si; GetSystemInfo(&si);
    return name == 84 ? (long)si.dwNumberOfProcessors : (long)si.dwPageSize;
}
static char *slashes(char *s) {
    if (s) for (char *p = s; *p; ++p) if (*p == '\\') *p = '/';
    return s;
}

long long readlink(const char *path, char *buf, size_t n) {
    if (strcmp(path, "/proc/self/exe")) { errno = EINVAL; return -1; }
    DWORD len = GetModuleFileNameA(NULL, buf, (DWORD)n);
    if (!len || len >= n) { errno = len ? ENAMETOOLONG : ENOENT; return -1; }
    slashes(buf);
    return len;
}

char *dp_which(const char *name) {
    const char *path = getenv("PATH");
    char buf[PATH_MAX];
    if (!path || !*path) return NULL;
    DWORD len = SearchPathA(path, name, ".exe", sizeof buf, buf, NULL);
    return len && len < sizeof buf ? strdup(slashes(buf)) : NULL;
}

// MinGW's CRT has no SIGALRM. Wait for any running callback before returning to the caller.
static VOID CALLBACK stop_timer(void *context, BOOLEAN fired) {
    (void)fired;
    *(volatile sig_atomic_t *)context = 1;
}
void *dp_timer_start(unsigned seconds, volatile sig_atomic_t *stop) {
    HANDLE timer;
    if (seconds > (INFINITE - 1) / 1000 ||
        !CreateTimerQueueTimer(&timer, NULL, stop_timer, (void *)stop, seconds * 1000, 0, WT_EXECUTEONLYONCE))
        return NULL;
    return timer;
}
void dp_timer_stop(void *timer) {
    if (timer) DeleteTimerQueueTimer(NULL, timer, INVALID_HANDLE_VALUE);
}
#endif

#ifdef _WIN32
#include <io.h>
#include <sys/mman.h>
// Mappings are remembered by address: UnmapViewOfFile for a file view, VirtualFree for anonymous memory.
static struct { void *p; int file; } g_map[4096]; static int g_nmap; static CRITICAL_SECTION g_mu; static INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK mm_init(PINIT_ONCE o, PVOID p, PVOID *c) { (void)o; (void)p; (void)c; InitializeCriticalSection(&g_mu); return TRUE; }
static DWORD prot_page(int prot) { return (prot & PROT_WRITE) ? PAGE_READWRITE : (prot & PROT_READ) ? PAGE_READONLY : PAGE_NOACCESS; }
void *mmap(void *addr, size_t len, int prot, int flags, int fd, long long off) {
    (void)addr;
    InitOnceExecuteOnce(&g_once, mm_init, NULL, NULL);
    void *p = NULL; int file = 0;
    if ((flags & MAP_ANONYMOUS) || fd < 0) {
        p = VirtualAlloc(NULL, len, MEM_RESERVE | MEM_COMMIT, prot_page(prot));
    } else {
        HANDLE h = (HANDLE)_get_osfhandle(fd);
        const int rw = (prot & PROT_WRITE) && (flags & MAP_SHARED);
        HANDLE m = CreateFileMappingA(h, NULL, rw ? PAGE_READWRITE : PAGE_WRITECOPY, 0, 0, NULL);
        if (!m) return MAP_FAILED;
        const DWORD acc = rw ? FILE_MAP_WRITE : (prot & PROT_WRITE) ? FILE_MAP_COPY : FILE_MAP_READ;
        p = MapViewOfFile(m, acc, (DWORD)((unsigned long long)off >> 32), (DWORD)off, len);
        CloseHandle(m);
        file = 1;
    }
    if (!p) return MAP_FAILED;
    EnterCriticalSection(&g_mu);
    if (g_nmap < (int)(sizeof g_map / sizeof g_map[0])) { g_map[g_nmap].p = p; g_map[g_nmap++].file = file; }
    LeaveCriticalSection(&g_mu);
    return p;
}
int munmap(void *addr, size_t len) {
    (void)len;
    InitOnceExecuteOnce(&g_once, mm_init, NULL, NULL);
    int file = -1;
    EnterCriticalSection(&g_mu);
    for (int i = 0; i < g_nmap; i++) if (g_map[i].p == addr) { file = g_map[i].file; g_map[i] = g_map[--g_nmap]; break; }
    LeaveCriticalSection(&g_mu);
    if (file < 0) return -1;
    return (file ? UnmapViewOfFile(addr) : VirtualFree(addr, 0, MEM_RELEASE)) ? 0 : -1;
}
int mprotect(void *addr, size_t len, int prot) { DWORD old; return VirtualProtect(addr, len, prot_page(prot), &old) ? 0 : -1; }
int madvise(void *addr, size_t len, int advice) { (void)addr; (void)len; (void)advice; return 0; }
int msync(void *addr, size_t len, int flags) { (void)flags; return FlushViewOfFile(addr, len) ? 0 : -1; }

#include <io.h>
#include <fcntl.h>
#undef fclose
long long pread(int fd, void *buf, size_t n, long long off) {
    OVERLAPPED ov = {0}; DWORD got = 0;
    ov.Offset = (DWORD)off; ov.OffsetHigh = (DWORD)((unsigned long long)off >> 32);
    if (!ReadFile((HANDLE)_get_osfhandle(fd), buf, (DWORD)n, &got, &ov) && GetLastError() != ERROR_HANDLE_EOF) return -1;
    return got;
}
long long pwrite(int fd, const void *buf, size_t n, long long off) {
    OVERLAPPED ov = {0}; DWORD put = 0;
    ov.Offset = (DWORD)off; ov.OffsetHigh = (DWORD)((unsigned long long)off >> 32);
    if (!WriteFile((HANDLE)_get_osfhandle(fd), buf, (DWORD)n, &put, &ov)) return -1;
    return put;
}
char *realpath(const char *path, char *out) {
    return slashes(_fullpath(out, path, out ? PATH_MAX : 0));
}
int posix_fallocate(int fd, long long off, long long len) { return _chsize_s(fd, off + len) ? -1 : 0; }
// SIGINT between processes: a named event per process; each process runs a thread (started at load) that raises SIGINT when it fires.
// SIGSTOP/SIGCONT suspend and resume every thread (ntdll); anything else ends the process.
typedef LONG (NTAPI *NtProc)(HANDLE);
static DWORD WINAPI int_watch(LPVOID ev) { for (;;) { WaitForSingleObject((HANDLE)ev, INFINITE); raise(SIGINT); Sleep(50); } return 0; }
__attribute__((constructor)) static void dp_int_init(void) {
    char name[64]; snprintf(name, sizeof name, "Local\\deepeel_int_%lu", GetCurrentProcessId());
    HANDLE ev = CreateEventA(NULL, FALSE, FALSE, name);
    if (ev) CreateThread(NULL, 0, int_watch, ev, 0, NULL);
}
int dp_kill(int pid, int sig) {
    const DWORD id = (DWORD)(pid < 0 ? -pid : pid);
    if (id == GetCurrentProcessId()) return sig ? raise(sig) : 0;
    if (sig == 0) { HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, id); if (!h) return -1; const int alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT; CloseHandle(h); return alive ? 0 : -1; }
    if (sig == SIGINT) {
        char name[64]; snprintf(name, sizeof name, "Local\\deepeel_int_%lu", id);
        HANDLE ev = OpenEventA(EVENT_MODIFY_STATE, FALSE, name);
        if (!ev) return -1;
        const BOOL ok = SetEvent(ev); CloseHandle(ev); return ok ? 0 : -1;
    }
    if (sig == 18 || sig == 19) {
        static NtProc fn[2]; if (!fn[0]) { HMODULE nt = GetModuleHandleA("ntdll.dll"); fn[0] = (NtProc)GetProcAddress(nt, "NtResumeProcess"); fn[1] = (NtProc)GetProcAddress(nt, "NtSuspendProcess"); }
        HANDLE h = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, id); if (!h || !fn[sig == 19]) return -1;
        const LONG r = fn[sig == 19](h); CloseHandle(h); return r >= 0 ? 0 : -1;
    }
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, id);
    if (!h) return -1;
    const BOOL ok = TerminateProcess(h, 1); CloseHandle(h); return ok ? 0 : -1;
}
static struct { FILE *f; char **buf; size_t *size; } g_ms[16];
FILE *open_memstream(char **buf, size_t *size) {
    FILE *f = tmpfile(); if (!f) return NULL;
    *buf = NULL; *size = 0;
    for (int i = 0; i < 16; i++) if (!g_ms[i].f) { g_ms[i].f = f; g_ms[i].buf = buf; g_ms[i].size = size; return f; }
    fclose(f); return NULL;
}
int dp_fclose(FILE *f) {
    for (int i = 0; i < 16; i++) if (g_ms[i].f == f) {
        fflush(f); long n = ftell(f); rewind(f);
        char *b = malloc((size_t)n + 1);
        if (b) { size_t g = fread(b, 1, (size_t)n, f); b[g] = 0; *g_ms[i].buf = b; *g_ms[i].size = g; }
        g_ms[i].f = NULL;
        break;
    }
    return fclose(f);
}
#endif

#ifdef _WIN32
#include <glob.h>
#include <sys/wait.h>
int glob(const char *pat, int flags, int (*err)(const char *, int), glob_t *g) {
    (void)flags; (void)err;
    g->gl_pathc = 0; g->gl_pathv = NULL; g->gl_offs = 0;
    char dir[MAX_PATH]; snprintf(dir, sizeof dir, "%s", pat);
    char *sl = strrchr(dir, '/'); char *bs = strrchr(dir, '\\'); if (bs > sl) sl = bs;
    const size_t dl = sl ? (size_t)(sl - dir) + 1 : 0;
    // a wildcard in an inner component (dir/*/snaps/*.state): expand recursively one level at a time
    char *star = strpbrk(dir, "*?");
    if (star && sl && star < sl) {
        size_t hl = (size_t)(star - dir);
        while (hl && dir[hl - 1] != '/' && dir[hl - 1] != '\\') hl--;
        char comp[MAX_PATH]; const char *ce = strpbrk(star, "/\\");
        snprintf(comp, sizeof comp, "%.*s%.*s", (int)hl, dir, (int)(ce - dir - (long)hl), dir + hl);
        char rest[MAX_PATH]; snprintf(rest, sizeof rest, "%s", ce);
        WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(comp, &fd);
        if (h == INVALID_HANDLE_VALUE) return GLOB_NOMATCH;
        size_t cap = 0;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
            char sub[MAX_PATH * 2]; snprintf(sub, sizeof sub, "%.*s%s%s", (int)hl, dir, fd.cFileName, rest);
            glob_t gs;
            if (glob(sub, 0, NULL, &gs)) continue;
            if (g->gl_pathc + gs.gl_pathc > cap) { cap = (g->gl_pathc + gs.gl_pathc) * 2; g->gl_pathv = realloc(g->gl_pathv, cap * sizeof *g->gl_pathv); }
            for (size_t i = 0; i < gs.gl_pathc; i++) g->gl_pathv[g->gl_pathc++] = _strdup(gs.gl_pathv[i]);
            globfree(&gs);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
        return g->gl_pathc ? 0 : GLOB_NOMATCH;
    }
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return GLOB_NOMATCH;
    size_t cap = 0;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        if (g->gl_pathc == cap) { cap = cap ? cap * 2 : 64; g->gl_pathv = realloc(g->gl_pathv, cap * sizeof *g->gl_pathv); }
        char full[MAX_PATH * 2]; snprintf(full, sizeof full, "%.*s%s", (int)dl, dir, fd.cFileName);
        g->gl_pathv[g->gl_pathc++] = _strdup(full);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return g->gl_pathc ? 0 : GLOB_NOMATCH;
}
void globfree(glob_t *g) { for (size_t i = 0; i < g->gl_pathc; i++) free(g->gl_pathv[i]); free(g->gl_pathv); g->gl_pathv = NULL; g->gl_pathc = 0; }
int dp_named_reader(const char *name) {
    HANDLE h = CreateNamedPipeA(name, PIPE_ACCESS_INBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1, 0, 1 << 20, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) { errno = EIO; return -1; }
    int fd = _open_osfhandle((intptr_t)h, _O_RDONLY | _O_BINARY);
    if (fd < 0) CloseHandle(h);
    return fd;
}

// The reference reader polls byte pipes only. An unconnected server is still waiting for its first writer.
int poll(struct pollfd *fds, unsigned long n, int timeout) {
    ULONGLONG start = GetTickCount64();
    for (;;) {
        int ready = 0;
        for (unsigned long i = 0; i < n; ++i) {
            fds[i].revents = 0;
            if (fds[i].fd < 0) continue;
            DWORD bytes;
            if (PeekNamedPipe((HANDLE)_get_osfhandle(fds[i].fd), NULL, 0, NULL, &bytes, NULL)) {
                if (bytes) fds[i].revents = fds[i].events & POLLIN;
            } else {
                DWORD err = GetLastError();
                if (err == ERROR_BROKEN_PIPE || err == ERROR_PIPE_NOT_CONNECTED) fds[i].revents = POLLHUP;
                else if (err != ERROR_PIPE_LISTENING && err != ERROR_BAD_PIPE) { errno = EIO; return -1; }
            }
            if (fds[i].revents) ++ready;
        }
        if (ready || (timeout >= 0 && GetTickCount64() - start >= (DWORD)timeout)) return ready;
        Sleep(1);
    }
}
// waitpid over a table of process handles registered by dp_spawn (pid -> handle)
extern HANDLE dp_proc_handle(int pid);
extern void dp_proc_forget(int pid);
pid_t waitpid(pid_t pid, int *status, int options) {
    HANDLE h = dp_proc_handle(pid < 0 ? -pid : pid);
    if (!h) return -1;
    DWORD r = WaitForSingleObject(h, (options & WNOHANG) ? 0 : INFINITE);
    if (r == WAIT_TIMEOUT) return 0;
    DWORD code = 0; GetExitCodeProcess(h, &code);
    if (status) *status = (int)(code & 0xff) << 8;
    dp_proc_forget(pid < 0 ? -pid : pid);
    return pid;
}

// ---- spawning ----------------------------------------------------------------------------------------------
#include <sys/resource.h>
static struct { int pid; HANDLE h; } g_proc[1024]; static int g_nproc; static CRITICAL_SECTION g_pmu; static INIT_ONCE g_ponce = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK p_init(PINIT_ONCE o, PVOID p, PVOID *c) { (void)o; (void)p; (void)c; InitializeCriticalSection(&g_pmu); return TRUE; }
HANDLE dp_proc_handle(int pid) {
    InitOnceExecuteOnce(&g_ponce, p_init, NULL, NULL);
    HANDLE h = NULL; EnterCriticalSection(&g_pmu);
    for (int i = 0; i < g_nproc; i++) if (g_proc[i].pid == pid) { h = g_proc[i].h; break; }
    LeaveCriticalSection(&g_pmu); return h;
}
void dp_proc_forget(int pid) {
    InitOnceExecuteOnce(&g_ponce, p_init, NULL, NULL);
    EnterCriticalSection(&g_pmu);
    for (int i = 0; i < g_nproc; i++) if (g_proc[i].pid == pid) { CloseHandle(g_proc[i].h); g_proc[i] = g_proc[--g_nproc]; break; }
    LeaveCriticalSection(&g_pmu);
}
static void quote_arg(char **dst, size_t *cap, size_t *len, const char *a) {
    const size_t need = strlen(a) * 2 + 4;
    if (*len + need >= *cap) { *cap = (*cap + need) * 2; *dst = realloc(*dst, *cap); }
    char *o = *dst + *len; *o++ = '"';
    for (size_t bs = 0; *a; a++) {
        if (*a == '\\') bs++;
        else if (*a == '"') { while (bs--) *o++ = '\\'; bs = 0; *o++ = '\\'; *o++ = '"'; continue; }
        else bs = 0;
        if (*a == '\\') { *o++ = '\\'; continue; }
        *o++ = *a;
        bs = 0;
    }
    // trailing backslashes before the closing quote must be doubled
    size_t t = 0; while (o[-1 - (long)t] == '\\') t++;
    for (size_t i = 0; i < t; i++) *o++ = '\\';
    *o++ = '"'; *o++ = ' '; *len = (size_t)(o - *dst);
}
static int spawn_process(char *const *argv, char *const *envp, const char *cwd, const char *log, int *capfd, int background, int merge_err) {
    InitOnceExecuteOnce(&g_ponce, p_init, NULL, NULL);
    char *cmd = NULL; size_t cap = 0, len = 0;
    for (char *const *a = argv; *a; a++) quote_arg(&cmd, &cap, &len, *a);
    cmd[len ? len - 1 : 0] = 0;
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi;
    HANDLE out = INVALID_HANDLE_VALUE, rd = NULL;
    if (log) out = CreateFileA(log, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    else if (capfd) { if (!CreatePipe(&rd, &out, &sa, 0)) { free(cmd); return -1; } SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0); }
    if (out != INVALID_HANDLE_VALUE) { si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = out; si.hStdError = merge_err ? out : GetStdHandle(STD_ERROR_HANDLE); si.hStdInput = GetStdHandle(STD_INPUT_HANDLE); }
    char *env = NULL;
    if (envp) {   // a double-NUL block, sorted as Windows wants it is not required in practice
        size_t n = 1; for (char *const *e = envp; *e; e++) n += strlen(*e) + 1;
        env = malloc(n); char *o = env; for (char *const *e = envp; *e; e++) { size_t l = strlen(*e) + 1; memcpy(o, *e, l); o += l; } *o = 0;
    }
    const DWORD flags = (background ? BELOW_NORMAL_PRIORITY_CLASS | IDLE_PRIORITY_CLASS * 0 : 0) | CREATE_NEW_PROCESS_GROUP;
    const BOOL ok = CreateProcessA(NULL, cmd, NULL, NULL, TRUE, flags, env, cwd, &si, &pi);
    free(cmd); free(env);
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (!ok) { if (rd) CloseHandle(rd); return -1; }
    if (background) SetPriorityClass(pi.hProcess, IDLE_PRIORITY_CLASS);
    CloseHandle(pi.hThread);
    if (capfd) *capfd = rd ? _open_osfhandle((intptr_t)rd, _O_RDONLY | _O_BINARY) : -1;
    EnterCriticalSection(&g_pmu);
    if (g_nproc < 1024) { g_proc[g_nproc].pid = (int)pi.dwProcessId; g_proc[g_nproc++].h = pi.hProcess; } else CloseHandle(pi.hProcess);
    LeaveCriticalSection(&g_pmu);
    return (int)pi.dwProcessId;
}
int dp_spawn(char *const *argv, char *const *envp, const char *cwd, const char *log, int *capfd, int background) {
    return spawn_process(argv, envp, cwd, log, capfd, background, 1);
}
int dp_spawn_scout(char *const *argv, const char *cwd, int *capfd) {
    return spawn_process(argv, NULL, cwd, NULL, capfd, 0, 0);
}
int getrusage(int who, struct rusage *r) {
    (void)who; FILETIME c, e, k, u;
    memset(r, 0, sizeof *r);
    if (!GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) return -1;
    const unsigned long long ut = ((unsigned long long)u.dwHighDateTime << 32 | u.dwLowDateTime) / 10, kt = ((unsigned long long)k.dwHighDateTime << 32 | k.dwLowDateTime) / 10;
    r->ru_utime.tv_sec = (long)(ut / 1000000); r->ru_utime.tv_usec = (long)(ut % 1000000);
    r->ru_stime.tv_sec = (long)(kt / 1000000); r->ru_stime.tv_usec = (long)(kt % 1000000);
    return 0;
}
pid_t wait4(pid_t pid, int *status, int options, struct rusage *ru) {
    HANDLE h = dp_proc_handle(pid);
    if (ru) memset(ru, 0, sizeof *ru);
    if (!h) return -1;
    if (WaitForSingleObject(h, (options & WNOHANG) ? 0 : INFINITE) == WAIT_TIMEOUT) return 0;
    FILETIME c, e, k, u; DWORD code = 0;
    if (ru && GetProcessTimes(h, &c, &e, &k, &u)) {
        const unsigned long long ut = ((unsigned long long)u.dwHighDateTime << 32 | u.dwLowDateTime) / 10, kt = ((unsigned long long)k.dwHighDateTime << 32 | k.dwLowDateTime) / 10;
        ru->ru_utime.tv_sec = (long)(ut / 1000000); ru->ru_utime.tv_usec = (long)(ut % 1000000);
        ru->ru_stime.tv_sec = (long)(kt / 1000000); ru->ru_stime.tv_usec = (long)(kt % 1000000);
    }
    GetExitCodeProcess(h, &code);
    if (status) *status = (int)(code & 0xff) << 8;
    dp_proc_forget(pid); return pid;
}
int vasprintf(char **out, const char *fmt, va_list ap) {
    va_list c; va_copy(c, ap); const int n = vsnprintf(NULL, 0, fmt, c); va_end(c);
    if (n < 0 || !(*out = malloc((size_t)n + 1))) return -1;
    return vsnprintf(*out, (size_t)n + 1, fmt, ap);
}
int asprintf(char **out, const char *fmt, ...) { va_list ap; va_start(ap, fmt); const int n = vasprintf(out, fmt, ap); va_end(ap); return n; }

#include <sys/statvfs.h>
#include <sys/file.h>
int statvfs(const char *path, struct statvfs *s) {
    ULARGE_INTEGER avail, total, fre;
    if (!GetDiskFreeSpaceExA(path, &avail, &total, &fre)) return -1;
    s->f_frsize = s->f_bsize = 1; s->f_bavail = avail.QuadPart; s->f_bfree = fre.QuadPart; s->f_blocks = total.QuadPart;
    return 0;
}
int flock(int fd, int op) {
    HANDLE h = (HANDLE)_get_osfhandle(fd); OVERLAPPED ov = {0};
    if (op & LOCK_UN) return UnlockFileEx(h, 0, MAXDWORD, MAXDWORD, &ov) ? 0 : -1;
    const DWORD fl = ((op & LOCK_EX) ? LOCKFILE_EXCLUSIVE_LOCK : 0) | ((op & LOCK_NB) ? LOCKFILE_FAIL_IMMEDIATELY : 0);
    return LockFileEx(h, fl, 0, MAXDWORD, MAXDWORD, &ov) ? 0 : -1;
}
double dp_proc_cpu_seconds(int pid) {
    HANDLE h = dp_proc_handle(pid); FILETIME c, e, k, u;
    if (!h || !GetProcessTimes(h, &c, &e, &k, &u)) return 0;
    return (double)(((unsigned long long)u.dwHighDateTime << 32 | u.dwLowDateTime) + ((unsigned long long)k.dwHighDateTime << 32 | k.dwLowDateTime)) * 1e-7;
}
// read-only memory stream: the bytes go through a temporary file
FILE *fmemopen(void *buf, size_t len, const char *mode) {
    (void)mode; FILE *f = tmpfile(); if (!f) return NULL;
    if (len && fwrite(buf, 1, len, f) != len) { fclose(f); return NULL; }
    rewind(f); return f;
}
#endif

// ---- popen / system without cmd.exe ------------------------------------------------------------------------
// The command line is what dp_shquote produced: double-quoted words, then optional 2>NUL / 2>&1 / >&2.
static int cmd_split(char *cmd, int *err_null, int *err_out, int *out_err) {
    *err_null = *err_out = *out_err = 0;
    for (;;) {
        size_t n = strlen(cmd);
        while (n && cmd[n - 1] == ' ') cmd[--n] = 0;
        if (n >= 6 && !strcmp(cmd + n - 6, " 2>NUL")) { *err_null = 1; cmd[n - 6] = 0; }
        else if (n >= 5 && !strcmp(cmd + n - 5, " 2>&1")) { *err_out = 1; cmd[n - 5] = 0; }
        else if (n >= 4 && !strcmp(cmd + n - 4, " >&2")) { *out_err = 1; cmd[n - 4] = 0; }
        else return 1;
    }
}
static HANDLE spawn_cmd(const char *line, int piped, HANDLE *rd) {
    char *cmd = _strdup(line); int err_null, err_out, out_err;
    cmd_split(cmd, &err_null, &err_out, &out_err);
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE wr = NULL, nul = INVALID_HANDLE_VALUE, o = GetStdHandle(STD_OUTPUT_HANDLE), e = GetStdHandle(STD_ERROR_HANDLE);
    if (piped) {
        if (!CreatePipe(rd, &wr, &sa, 0)) { free(cmd); return NULL; }
        SetHandleInformation(*rd, HANDLE_FLAG_INHERIT, 0);
        o = wr;
    } else if (out_err) o = e;
    if (err_out) e = o;
    if (err_null) { nul = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL); e = nul; }
    STARTUPINFOA si = { sizeof si }; PROCESS_INFORMATION pi;
    si.dwFlags = STARTF_USESTDHANDLES; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE); si.hStdOutput = o; si.hStdError = e;
    BOOL ok = CreateProcessA(NULL, cmd, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi);
    free(cmd);
    if (wr) CloseHandle(wr);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) { if (piped) { CloseHandle(*rd); *rd = NULL; } return NULL; }
    CloseHandle(pi.hThread);
    return pi.hProcess;
}
static struct { FILE *f; HANDLE h; } g_popen[64];
static CRITICAL_SECTION g_popen_mu; static INIT_ONCE g_popen_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK popen_init(PINIT_ONCE o, PVOID p, PVOID *c) { (void)o; (void)p; (void)c; InitializeCriticalSection(&g_popen_mu); return TRUE; }
FILE *dp_popen(const char *cmd, const char *mode) {
    (void)mode;   // read only
    InitOnceExecuteOnce(&g_popen_once, popen_init, NULL, NULL);
    HANDLE rd = NULL, h = spawn_cmd(cmd, 1, &rd);
    if (!h) return NULL;
    FILE *f = _fdopen(_open_osfhandle((intptr_t)rd, _O_RDONLY | _O_BINARY), "rb");
    if (!f) { CloseHandle(rd); CloseHandle(h); return NULL; }
    EnterCriticalSection(&g_popen_mu);
    for (int i = 0; i < 64; i++) if (!g_popen[i].f) { g_popen[i].f = f; g_popen[i].h = h; h = NULL; break; }
    LeaveCriticalSection(&g_popen_mu);
    if (h) CloseHandle(h);   // table full: the exit code is lost
    return f;
}
int dp_pclose(FILE *f) {
    HANDLE h = NULL;
    InitOnceExecuteOnce(&g_popen_once, popen_init, NULL, NULL);
    EnterCriticalSection(&g_popen_mu);
    for (int i = 0; i < 64; i++) if (g_popen[i].f == f) { h = g_popen[i].h; g_popen[i].f = NULL; break; }
    LeaveCriticalSection(&g_popen_mu);
    fclose(f);
    if (!h) return -1;
    DWORD code = 1; WaitForSingleObject(h, INFINITE); GetExitCodeProcess(h, &code); CloseHandle(h);
    return (int)code;
}
int dp_system(const char *cmd) {
    HANDLE h = spawn_cmd(cmd, 0, NULL);
    if (!h) return -1;
    DWORD code = 1; WaitForSingleObject(h, INFINITE); GetExitCodeProcess(h, &code); CloseHandle(h);
    return (int)code;
}

int dp_rename(const char *from, const char *to) {
    if (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING)) return 0;
    errno = EACCES; return -1;
}
