// dputil.h: process, file and zip helpers shared by the desync session tools (run, reference capture).
#ifndef DP_UTIL_H
#define DP_UTIL_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

typedef struct { char **v; int n, cap; } Strv;
void sv_add(Strv *s, const char *x);
void sv_addf(Strv *s, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void sv_free(Strv *s);
void sv_set(Strv *s, const char *k, const char *v);          // "K=V" list: replace K or append
void sv_setf(Strv *s, const char *k, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
char *du_fmt(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   // malloc'd printf; NULL on failure
int du_has_prefix(const char *s, const char *prefix);
char *du_join(const char *a, const char *b);                 // "a/b"
char *du_wine_path(const char *unix_path);                   // "Z:\\dir\\file" as Wine sees it

extern char du_err[512];                                   // last failure reason of the helpers below
uint8_t *du_read_file(const char *path, size_t *len);      // NUL-terminated copy; NULL on error (du_err set)
int du_write_file(const char *path, const void *data, size_t len);   // atomic: temp + rename
char *du_resolve(const char *path);                        // absolute path, symlinks resolved when it exists
char *du_self_exe(void);
char *du_which(const char *name);                          // PATH lookup, or NULL
int du_is_dir(const char *path);
int du_is_file(const char *path);
long du_size(const char *path);                            // -1 when missing
int du_mkdir_p(const char *path);
int du_rm_rf(const char *path);
int du_move(const char *from, const char *to);             // rename, or copy + unlink across devices
char *du_dirname(const char *path);                        // malloc
const char *du_basename(const char *path);
int du_has_suffix(const char *s, const char *suf);         // case-insensitive
char *du_with_suffix(const char *path, const char *suffix);  // replace the last extension ("a/b.dsy" + ".states" -> "a/b.states")
uint8_t *du_zip_member(const char *zip, const char *name, size_t *len);   // exact entry name; NULL when absent

typedef struct {
    Strv argv;            // program + arguments
    Strv env;             // "K=V" overrides applied after the stripping below
    const char *cwd;
    const char *log;      // stdout+stderr go here when set
    int strip_dp;         // drop inherited DEEPEEL_TAS_* / DEEPEEL_DSY_*
    const char *drop;     // one inherited variable to drop
    double timeout;       // seconds; 0 = none
} Proc;

pid_t du_spawn(const Proc *p, int *capture_fd);            // capture_fd != NULL: the child's stdout comes back through a pipe
int du_wait(pid_t pid, double timeout);                    // exit code; 128+signal; 124 on timeout
int du_run(const Proc *p, char **capture);                 // spawn + (read capture) + wait
const char *du_env_get(const Strv *env, const char *key);  // value of "key=" in an override list, or NULL
#endif
