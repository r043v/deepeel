#define _GNU_SOURCE
#ifdef _WIN32
#include "compat/proc.h"
#endif
#include "dputil.h"
#include "zip.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;
char du_err[512];

void sv_add(Strv *s, const char *x) {
    if (s->n + 2 > s->cap) { s->cap = s->cap ? s->cap * 2 : 16; s->v = realloc(s->v, (size_t)s->cap * sizeof *s->v); }
    s->v[s->n++] = strdup(x);
    s->v[s->n] = NULL;
}
void sv_addf(Strv *s, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    char *t = NULL;
    if (vasprintf(&t, fmt, ap) < 0) t = NULL;
    va_end(ap);
    if (t) { sv_add(s, t); free(t); }
}
void sv_free(Strv *s) { for (int i = 0; i < s->n; i++) free(s->v[i]); free(s->v); memset(s, 0, sizeof *s); }

uint8_t *du_read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(du_err, sizeof du_err, "cannot open %s: %s", path, strerror(errno)); return NULL; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n + 1);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); snprintf(du_err, sizeof du_err, "cannot read %s", path); return NULL; }
    fclose(f); b[n] = 0;
    if (len) *len = (size_t)n;
    return b;
}
int du_write_file(const char *path, const void *data, size_t len) {
    char tmp[PATH_MAX]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { snprintf(du_err, sizeof du_err, "cannot write %.400s: %s", tmp, strerror(errno)); return 0; }
    int ok = fwrite(data, 1, len, f) == len;
    ok = fclose(f) == 0 && ok;
    if (!ok || rename(tmp, path)) { snprintf(du_err, sizeof du_err, "cannot write %s", path); return 0; }
    return 1;
}
char *du_resolve(const char *path) {
    char buf[PATH_MAX];
    if (realpath(path, buf)) return strdup(buf);
    // not existing yet: resolve the parent, append the leaf
    char *d = du_dirname(path); const char *b = du_basename(path);
    char out[PATH_MAX * 2];
    if (!strcmp(d, path) || !realpath(d, buf)) {
        if (path[0] == '/') snprintf(out, sizeof out, "%s", path);
        else { char cwd[PATH_MAX]; if (!getcwd(cwd, sizeof cwd)) cwd[0] = 0; snprintf(out, sizeof out, "%s/%s", cwd, path); }
    } else snprintf(out, sizeof out, "%s/%s", buf, b);
    free(d);
    return strdup(out);
}
char *du_self_exe(void) {
    char buf[PATH_MAX]; ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return NULL;
    buf[n] = 0; return strdup(buf);
}
char *du_which(const char *name) {
#ifdef _WIN32
    return dp_which(name);
#else
    if (strchr(name, '/')) return access(name, X_OK) ? NULL : du_resolve(name);
    const char *p = getenv("PATH"); if (!p) return NULL;
    char *dup = strdup(p), *save = NULL, *r = NULL;
    for (char *d = strtok_r(dup, ":", &save); d && !r; d = strtok_r(NULL, ":", &save)) {
        char t[PATH_MAX]; snprintf(t, sizeof t, "%s/%s", *d ? d : ".", name);
        if (!access(t, X_OK) && du_is_file(t)) r = strdup(t);
    }
    free(dup); return r;
#endif
}
int du_is_dir(const char *p) { struct stat s; return !stat(p, &s) && S_ISDIR(s.st_mode); }
int du_is_file(const char *p) { struct stat s; return !stat(p, &s) && S_ISREG(s.st_mode); }
long du_size(const char *p) { struct stat s; return stat(p, &s) ? -1 : (long)s.st_size; }
int du_mkdir_p(const char *path) {
    char t[PATH_MAX]; snprintf(t, sizeof t, "%s", path);
    for (char *p = t + 1; *p; p++) if (*p == '/') { *p = 0; mkdir(t, 0777); *p = '/'; }
    return !mkdir(t, 0777) || errno == EEXIST;
}
static int rm_cb(const char *p, const struct stat *s, int t, struct FTW *w) { (void)s; (void)t; (void)w; return remove(p); }
int du_rm_rf(const char *path) { return nftw(path, rm_cb, 32, FTW_DEPTH | FTW_PHYS); }
int du_move(const char *from, const char *to) {
    if (!rename(from, to)) return 1;
    size_t n; uint8_t *d = du_read_file(from, &n);
    if (!d) return 0;
    FILE *f = fopen(to, "wb"); int ok = f && fwrite(d, 1, n, f) == n; if (f) ok = fclose(f) == 0 && ok;
    free(d);
    if (ok) unlink(from); else snprintf(du_err, sizeof du_err, "cannot move %s to %s", from, to);
    return ok;
}
char *du_dirname(const char *path) {
    const char *s = strrchr(path, '/');
    if (!s) return strdup(".");
    if (s == path) return strdup("/");
    return strndup(path, (size_t)(s - path));
}
const char *du_basename(const char *path) { const char *s = strrchr(path, '/'); return s ? s + 1 : path; }
int du_has_suffix(const char *s, const char *suf) { size_t a = strlen(s), b = strlen(suf); return a >= b && !strcasecmp(s + a - b, suf); }
char *du_with_suffix(const char *path, const char *suffix) {
    const char *slash = strrchr(path, '/'), *dot = strrchr(path, '.');
    size_t keep = dot && (!slash || dot > slash + 1) ? (size_t)(dot - path) : strlen(path);
    char *r = malloc(keep + strlen(suffix) + 1);
    memcpy(r, path, keep); strcpy(r + keep, suffix);
    return r;
}
uint8_t *du_zip_member(const char *zip, const char *name, size_t *len) {
    size_t n; uint8_t *z = du_read_file(zip, &n);
    if (!z) return NULL;
    if (!dp_zip_is(z, n)) { snprintf(du_err, sizeof du_err, "%s is not a zip archive", zip); free(z); return NULL; }
    char needle[256]; snprintf(needle, sizeof needle, "=%s", name);
    size_t out = 0; uint8_t *r = dp_zip_read(z, n, needle, &out, NULL);
    free(z);
    if (!r) { snprintf(du_err, sizeof du_err, "%s: no entry %s", zip, name); return NULL; }
    // dp_zip_read yields a NUL-terminated buffer only for stored entries: always hand out a terminated copy
    uint8_t *t = malloc(out + 1); memcpy(t, r, out); t[out] = 0; free(r);
    if (len) *len = out;
    return t;
}

const char *du_env_get(const Strv *env, const char *key) {
    size_t k = strlen(key);
    for (int i = 0; i < env->n; i++) if (!strncmp(env->v[i], key, k) && env->v[i][k] == '=') return env->v[i] + k + 1;
    return NULL;
}

#ifdef _WIN32
pid_t du_spawn(const Proc *p, int *capfd) {
    int ne = 0; while (environ[ne]) ne++;
    char **envp = calloc((size_t)(ne + p->env.n + 1), sizeof *envp); int n = 0;
    for (int i = 0; i < ne; i++) {
        const char *e = environ[i];
        if (p->strip_dp && (!strncmp(e, "DEEPEEL_TAS_", 12) || !strncmp(e, "DEEPEEL_DSY_", 12))) continue;
        if (p->drop && !strncmp(e, p->drop, strlen(p->drop)) && e[strlen(p->drop)] == '=') continue;
        int overridden = 0;
        for (int k = 0; k < p->env.n && !overridden; k++) {
            const char *eq = strchr(p->env.v[k], '=');
            overridden = eq && !strncmp(e, p->env.v[k], (size_t)(eq - p->env.v[k])) && e[eq - p->env.v[k]] == '=';
        }
        if (!overridden) envp[n++] = (char *)e;
    }
    for (int k = 0; k < p->env.n; k++) envp[n++] = p->env.v[k];
    envp[n] = NULL;
    const int pid = dp_spawn(p->argv.v, envp, p->cwd, p->log, p->log ? NULL : capfd, 0);
    free(envp);
    if (pid < 0) snprintf(du_err, sizeof du_err, "cannot run %s", p->argv.v[0]);
    return pid;
}
#else
pid_t du_spawn(const Proc *p, int *capfd) {
    int pipefd[2] = { -1, -1 };
    if (capfd && pipe(pipefd)) { snprintf(du_err, sizeof du_err, "pipe: %s", strerror(errno)); return -1; }
    pid_t pid = fork();
    if (pid < 0) { snprintf(du_err, sizeof du_err, "fork: %s", strerror(errno)); return -1; }
    if (pid) {
        if (capfd) { close(pipefd[1]); *capfd = pipefd[0]; }
        return pid;
    }
    setpgid(0, 0);
    if (p->cwd && chdir(p->cwd)) { perror(p->cwd); _exit(127); }
    if (p->log) {
        int fd = open(p->log, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd < 0) { perror(p->log); _exit(127); }
        dup2(fd, 1); dup2(fd, 2); close(fd);
    } else if (capfd) { dup2(pipefd[1], 1); close(pipefd[0]); close(pipefd[1]); }
    int ne = 0; while (environ[ne]) ne++;
    char **envp = calloc((size_t)(ne + p->env.n + 1), sizeof *envp); int n = 0;
    for (int i = 0; i < ne; i++) {
        const char *e = environ[i];
        if (p->strip_dp && (!strncmp(e, "DEEPEEL_TAS_", 12) || !strncmp(e, "DEEPEEL_DSY_", 12))) continue;
        if (p->drop && !strncmp(e, p->drop, strlen(p->drop)) && e[strlen(p->drop)] == '=') continue;
        int overridden = 0;
        for (int k = 0; k < p->env.n && !overridden; k++) {
            const char *eq = strchr(p->env.v[k], '=');
            overridden = eq && !strncmp(e, p->env.v[k], (size_t)(eq - p->env.v[k])) && e[eq - p->env.v[k]] == '=';
        }
        if (overridden) continue;
        if (p->strip_dp && !strncmp(e, "DEEPEEL_TASDB=", 14)) {
            char *r = du_resolve(e + 14); char *t; if (asprintf(&t, "DEEPEEL_TASDB=%s", r) > 0) envp[n++] = t; free(r); continue;
        }
        envp[n++] = (char *)e;
    }
    for (int k = 0; k < p->env.n; k++) envp[n++] = p->env.v[k];
    envp[n] = NULL;
    execvpe(p->argv.v[0], p->argv.v, envp);
    fprintf(stderr, "cannot run %s: %s\n", p->argv.v[0], strerror(errno));
    _exit(127);
}
#endif
int du_wait(pid_t pid, double timeout) {
    int st = 0;
    if (timeout <= 0) { while (waitpid(pid, &st, 0) < 0 && errno == EINTR); }
    else {
        struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
        for (;;) {
            pid_t r = waitpid(pid, &st, WNOHANG);
            if (r == pid) break;
            if (r < 0 && errno != EINTR) return -1;
            struct timespec t1; clock_gettime(CLOCK_MONOTONIC, &t1);
            if ((double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9 > timeout) {
                kill(-pid, SIGKILL); waitpid(pid, &st, 0);
                snprintf(du_err, sizeof du_err, "timed out after %.0f s", timeout);
                return 124;
            }
            struct timespec d = { 0, 20 * 1000 * 1000 }; nanosleep(&d, NULL);
        }
    }
    return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}
int du_run(const Proc *p, char **capture) {
    int fd = -1;
    pid_t pid = du_spawn(p, capture ? &fd : NULL);
    if (pid < 0) return -1;
    if (capture) {
        size_t n = 0, cap = 4096; char *b = malloc(cap); ssize_t r;
        while ((r = read(fd, b + n, cap - n - 1)) > 0) { n += (size_t)r; if (n + 1 >= cap) b = realloc(b, cap *= 2); }
        close(fd); b[n] = 0; *capture = b;
    }
    return du_wait(pid, p->timeout);
}

char *du_fmt(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); char *t = NULL;
    if (vasprintf(&t, fmt, ap) < 0) t = NULL;
    va_end(ap); return t;
}
char *du_join(const char *a, const char *b) { return du_fmt("%s/%s", a, b); }
char *du_wine_path(const char *p) {
    char *r = du_fmt("Z:%s", p);
    for (char *c = r; r && *c; c++) if (*c == '/') *c = '\\';
    return r;
}
void sv_set(Strv *s, const char *k, const char *v) {
    size_t kl = strlen(k); char *e = du_fmt("%s=%s", k, v);
    if (!e) return;
    for (int i = 0; i < s->n; i++) if (!strncmp(s->v[i], k, kl) && s->v[i][kl] == '=') { free(s->v[i]); s->v[i] = e; return; }
    sv_add(s, e); free(e);
}
void sv_setf(Strv *s, const char *k, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); char *t = NULL;
    if (vasprintf(&t, fmt, ap) < 0) t = NULL;
    va_end(ap);
    if (t) { sv_set(s, k, t); free(t); }
}
int du_has_prefix(const char *s, const char *p) { return s && p && !strncmp(s, p, strlen(p)); }
