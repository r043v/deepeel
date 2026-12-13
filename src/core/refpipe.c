// The reader side of the generic reference-frame pipe (refpipe.h).
#ifdef _WIN32
#include "compat/proc.h"
#endif
#include "refpipe.h"
#include "dputil.h"
#include "desync.h"
#include "screencmp.h"
#include "../explore/md_ref_feed.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef F_SETPIPE_SZ
#define F_SETPIPE_SZ 1031
#endif

typedef struct { int fd; double timeout; pid_t producer; int exited; } Pipe;

static volatile sig_atomic_t g_stop;
static pid_t g_child;
static void on_term(int s) { (void)s; g_stop = 1; if (g_child > 0) kill(-g_child, SIGTERM); }

static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// exactly n bytes: 1 ok, 0 EOF at a record boundary (when eof_ok), -1 error (message on stderr)
static int read_full(Pipe *p, void *dst, size_t n, int eof_ok) {
    uint8_t *d = dst; size_t got = 0; double last = now_s();
    while (got < n) {
        if (g_stop) return -1;
        struct pollfd pf = { p->fd, POLLIN, 0 };
        int r = poll(&pf, 1, 500);
        if (r < 0 && errno != EINTR) { perror("ingest: poll"); return -1; }
        if (r <= 0) {
            if (p->producer > 0 && !p->exited) {   // a producer that died without ever closing its end must not hold the reader for the timeout
                int st; if (waitpid(p->producer, &st, WNOHANG) == p->producer) { p->exited = 1; p->producer = -(int)(WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st)) - 1; }
            }
            if (p->exited && now_s() - last > 2.0) { fprintf(stderr, "ingest: the producer exited before the stream was complete\n"); return -1; }
            if (now_s() - last > p->timeout) { fprintf(stderr, "ingest: the producer was silent for %.0f s\n", p->timeout); return -1; }
            continue;
        }
        ssize_t k = read(p->fd, d + got, n - got);
        if (k < 0) { if (errno == EAGAIN || errno == EINTR) continue; perror("ingest: read"); return -1; }
        if (k == 0) {
            if (got == 0 && eof_ok) return 0;
            fprintf(stderr, "ingest: the producer closed the pipe in the middle of a record\n"); return -1;
        }
        got += (size_t)k; last = now_s();
    }
    return 1;
}

static int wait_producer(Pipe *p, int *code) {   // 1 when it ended with `code`
    if (p->producer == 0) return 0;
    if (p->exited) { *code = -(int)p->producer - 1; return 1; }
    for (int i = 0; i < 600; i++) {   // up to 30 s to leave after the last frame
        int st; pid_t r = waitpid(p->producer, &st, WNOHANG);
        if (r == p->producer) { *code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st); p->exited = 1; return 1; }
        usleep(50000);
    }
    kill(-p->producer, SIGTERM); waitpid(p->producer, NULL, 0);
    *code = 124; return 1;
}

int dp_desync_ingest(int argc, char **argv) {
    const char *pipe_path = NULL, *out = NULL, *feed_path = NULL, *screen_as = NULL; long first = 1, last = 0; double timeout = 300; int aligned = 0, cmd = -1;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--")) { cmd = i + 1; break; }
        if (!strcmp(argv[i], "--first") && i + 1 < argc) first = atol(argv[++i]);
        else if (!strcmp(argv[i], "--last") && i + 1 < argc) last = atol(argv[++i]);
        else if (!strcmp(argv[i], "--feed") && i + 1 < argc) feed_path = argv[++i];
        else if (!strcmp(argv[i], "--screen-as") && i + 1 < argc) screen_as = argv[++i];
        else if (!strcmp(argv[i], "--timeout") && i + 1 < argc) timeout = atof(argv[++i]);
        else if (!strcmp(argv[i], "--aligned")) aligned = 1;
        else if (!pipe_path) pipe_path = argv[i];
        else if (!out) out = argv[i];
        else { fprintf(stderr, "ingest: unexpected %s\n", argv[i]); return 2; }
    }
    if (!pipe_path || !out) { fprintf(stderr, "usage: deepeel desync ingest PIPE OUT.dsy [--first N] [--last N] [--feed FEED] [--aligned] [--screen-as NAME] [--timeout S] [-- PRODUCER ARGS...]\n"); return 2; }
#ifdef _WIN32
    char endpoint[128];
    if (strncmp(pipe_path, "\\\\.\\pipe\\", 9)) {
        if (cmd < 0) { fprintf(stderr, "ingest: expected a Windows named pipe or -- PRODUCER\n"); return 2; }
        snprintf(endpoint, sizeof endpoint, "\\\\.\\pipe\\deepeel-%lu", (unsigned long)getpid());
        pipe_path = endpoint;
    }
    Pipe p = { dp_named_reader(pipe_path), timeout, 0, 0 };
    if (p.fd < 0) { perror("ingest: named pipe"); return 2; }
#else
    unlink(pipe_path);
    if (mkfifo(pipe_path, 0600)) { perror("ingest: mkfifo"); return 2; }
    Pipe p = { open(pipe_path, O_RDONLY | O_NONBLOCK), timeout, 0, 0 };   // opened before the producer: its open of the write end succeeds at once
    if (p.fd < 0) { perror("ingest: open"); return 2; }
    fcntl(p.fd, F_SETPIPE_SZ, 1 << 20);   // best effort: a whole frame fits
#endif
    DpMdRefFeed *feed = feed_path ? dp_md_ref_feed_open(feed_path, 0) : NULL;
    if (feed_path && !feed) { fprintf(stderr, "ingest: cannot open the feed %s\n", feed_path); return 2; }
    DpScrWriter *scr = dp_scr_open_env();
    const int nodsy = !strcmp(out, "-");   // feed/screen only: no DSY record
    DpDsyWriter w = {0}; if (!nodsy && !dp_dsy_open_ex(&w, out, aligned, dp_dsy_env_interval())) { fprintf(stderr, "ingest: cannot create %s\n", out); return 2; }
    if (!nodsy) dp_dsy_async_start(&w);
    int prc = -1;
    if (cmd >= 0 && cmd < argc) {
        setenv("DEEPEEL_REF_PIPE", pipe_path, 1);
        if (feed || scr) setenv("DEEPEEL_REF_SCREEN", "1", 1);
#ifdef _WIN32
        pid_t pid = dp_spawn(argv + cmd, NULL, NULL, NULL, NULL, 0);
#else
        pid_t pid = fork();
        if (pid == 0) { setpgid(0, 0); execvp(argv[cmd], argv + cmd); perror(argv[cmd]); _exit(127); }
#endif
        if (pid < 0) { perror("ingest: spawn"); close(p.fd); return 2; }
        p.producer = g_child = pid;
        signal(SIGTERM, on_term); signal(SIGINT, on_term);
    }

    int rc = 1; uint8_t *buf = NULL; size_t cap = 0; uint32_t *px = NULL, *tile = NULL; size_t pxcap = 0; long frame = 0; double t_first = 0;
    uint8_t head[4];
    if (read_full(&p, head, 4, 0) != 1 || memcmp(head, "DRP1", 4)) { fprintf(stderr, "ingest: no DRP1 header\n"); goto done; }
    for (;;) {
        uint8_t rh[8]; int r = read_full(&p, rh, 8, 1);
        if (r < 0) goto done;
        if (r == 0) { rc = last && frame != last ? 1 : 0; if (rc) fprintf(stderr, "ingest: the stream ended at frame %ld of %ld\n", frame, last); goto done; }
        uint32_t fr = u32(rh), size = u32(rh + 4);
        if (size > (1u << 30)) { fprintf(stderr, "ingest: absurd record size %u\n", size); goto done; }
        if (size > cap) { free(buf); buf = malloc(cap = size); if (!buf) goto done; }
        if (read_full(&p, buf, size, 0) != 1) goto done;
        unsigned n = size >= 2 ? (unsigned)(buf[0] | buf[1] << 8) : 0, off = 2;
        const char *names[66]; const uint8_t *data[66]; uint32_t lens[66]; char nm[66][32];
        if (n > 64) { fprintf(stderr, "ingest: %u blocks at frame %u\n", n, fr); goto done; }
        unsigned k = 0; const uint8_t *shot = NULL; unsigned sw = 0, sh = 0; const uint8_t *fd = NULL;
        for (unsigned i = 0; i < n; i++) {
            if (off >= size) { fprintf(stderr, "ingest: truncated record at frame %u\n", fr); goto done; }
            unsigned l = buf[off++];
            if (l >= 32 || off + l + 4 > size) { fprintf(stderr, "ingest: bad block name at frame %u\n", fr); goto done; }
            char name[32]; memcpy(name, buf + off, l); name[l] = 0; off += l;
            uint32_t dl = u32(buf + off); off += 4;
            if (off + dl > size) { fprintf(stderr, "ingest: bad block length at frame %u\n", fr); goto done; }
            const uint8_t *d = buf + off; off += dl;
            if (!strcmp(name, "@screen") && dl >= 4) {
                sw = (unsigned)(d[0] | d[1] << 8); sh = (unsigned)(d[2] | d[3] << 8);
                if ((size_t)sw * sh * 4 + 4 != dl) { fprintf(stderr, "ingest: bad screen size at frame %u\n", fr); goto done; }
                shot = d + 4;
                if (screen_as) { memcpy(nm[k], screen_as, strlen(screen_as) + 1); names[k] = nm[k]; data[k] = shot; lens[k] = dl - 4; k++; }
            } else if (!strcmp(name, "@feed") && dl == 16) fd = d;
            else { memcpy(nm[k], name, l + 1); names[k] = nm[k]; data[k] = d; lens[k] = dl; k++; }
        }
        frame = fr;
        if (!t_first) t_first = now_s();
        if (!nodsy && k && (long)fr >= first && !dp_dsy_frame(&w, fr, k, names, data, lens)) { fprintf(stderr, "ingest: DSY write failed at frame %u\n", fr); goto done; }
        if (shot) {
            size_t c = (size_t)sw * sh;
            if (c > pxcap) { free(px); px = malloc((pxcap = c) * 4); if (!px) goto done; }
            for (size_t i = 0; i < c; i++) px[i] = u32(shot + 4 * i) & 0xFFFFFFu;
            if (scr && dp_scr_wants(scr, fr)) dp_scr_put(scr, fr, px, (int)sw, (int)sh);
            if (feed) {
                if (!fd) {   // the producer does not pace itself: the reference waits while the candidate is behind, both windows show one frame
                    double deadline = now_s() + 30;
                    while (feed->leader < fr && !g_stop) {
                        if (now_s() > deadline) { fprintf(stderr, "ingest: the candidate stalled before frame %u\n", fr); goto done; }
                        usleep(2000);
                    }
                }
                int sx = ((int)sw + DP_MDRF_MAX_W - 1) / DP_MDRF_MAX_W, sy = ((int)sh + DP_MDRF_MAX_H - 1) / DP_MDRF_MAX_H, ow = (int)sw / sx, oh = (int)sh / sy;
                if (!tile) tile = malloc((size_t)DP_MDRF_MAX_W * DP_MDRF_MAX_H * 4);
                for (int y = 0; y < oh; y++) for (int x = 0; x < ow; x++) tile[y * ow + x] = px[(size_t)y * sy * sw + (size_t)x * sx];
                uint32_t vf = fd ? u32(fd) : fr, tot = fd ? u32(fd + 4) : (uint32_t)(last ? last : fr), done_f = fd ? u32(fd + 8) : (last && (long)fr == last);
                dp_md_ref_publish(feed, tile, ow, oh, vf, tot, (int)done_f);
                feed->unsync_x10 = fd ? u32(fd + 12) : (uint32_t)(10.0 * (double)(fr) / (now_s() - t_first + 1e-3));
            }
        }
        if (last && (long)fr == last) { rc = 0; goto done; }
    }
done:
    if (rc && p.producer > 0 && !p.exited) kill(-p.producer, SIGTERM);
    if (!nodsy) { if (!dp_dsy_flush(&w)) rc = 1; dp_dsy_close(&w); }
    if (scr) dp_scr_close(scr);
    // a complete stream is the success criterion: an emulator that kills itself at shutdown (BizHawk, 137) is not a failure
    if (!rc && p.producer && wait_producer(&p, &prc) && prc) fprintf(stderr, "ingest: stream complete; the producer then exited %d\n", prc);
    else if (rc && p.producer > 0 && !p.exited) { waitpid(p.producer, NULL, 0); }
    free(buf); free(px); free(tile); close(p.fd);
#ifndef _WIN32
    unlink(pipe_path);
#endif
    return rc;
}

// ------------------------------------------------------------------------------------------------ producer side
struct DpRefOut { int fd; uint8_t *buf; size_t cap; };

static int write_all(int fd, const void *p, size_t n) {
    const uint8_t *b = p;
    while (n) { ssize_t w = write(fd, b, n); if (w < 0) { if (errno == EINTR) continue; return 0; } b += w; n -= (size_t)w; }
    return 1;
}
int dp_refout_wants_screen(void) { const char *e = getenv("DEEPEEL_REF_SCREEN"); return e && *e == '1'; }
DpRefOut *dp_refout_open(void) {
    const char *path = getenv("DEEPEEL_REF_PIPE");
    if (!path || !*path) return NULL;
#ifdef _WIN32
    int fd = open(path, O_WRONLY | O_BINARY);
#else
    int fd = open(path, O_WRONLY);
#endif
    if (fd < 0) { perror("refpipe: open"); return NULL; }
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN);   // a reader that left is a write error, not a signal death
#endif
    DpRefOut *o = calloc(1, sizeof *o);
    if (!o || !write_all(fd, "DRP1", 4)) { free(o); close(fd); return NULL; }
    o->fd = fd; return o;
}
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
int dp_refout_frame(DpRefOut *o, uint32_t frame, unsigned n, const char *const *names, const uint8_t *const *data, const uint32_t *lens,
                    const uint32_t *px, int w, int h) {
    size_t need = 10 + 2;
    for (unsigned i = 0; i < n; i++) need += 5 + strlen(names[i]) + lens[i];
    size_t shot = px ? 4 + (size_t)w * h * 4 : 0;
    if (px) need += 5 + 7 + shot;
    if (need > o->cap) { free(o->buf); o->buf = malloc(o->cap = need); if (!o->buf) { o->cap = 0; return 0; } }
    uint8_t *b = o->buf; size_t off = 8;
    b[off++] = (uint8_t)(n + (px ? 1 : 0)); b[off++] = (uint8_t)((n + (px ? 1 : 0)) >> 8);
    for (unsigned i = 0; i < n; i++) {
        size_t l = strlen(names[i]); b[off++] = (uint8_t)l; memcpy(b + off, names[i], l); off += l;
        put32(b + off, lens[i]); off += 4; memcpy(b + off, data[i], lens[i]); off += lens[i];
    }
    if (px) {
        b[off++] = 7; memcpy(b + off, "@screen", 7); off += 7; put32(b + off, (uint32_t)shot); off += 4;
        b[off++] = (uint8_t)w; b[off++] = (uint8_t)(w >> 8); b[off++] = (uint8_t)h; b[off++] = (uint8_t)(h >> 8);
        for (size_t i = 0; i < (size_t)w * h; i++) { put32(b + off, px[i]); off += 4; }
    }
    put32(b, frame); put32(b + 4, (uint32_t)(off - 8));
    return write_all(o->fd, b, off);
}
void dp_refout_close(DpRefOut *o) { if (!o) return; close(o->fd); free(o->buf); free(o); }

int dp_refout_supervise(const char *sub, int argc, char **argv, const char *out, long first, long last, const char *feed, int aligned) {
    if (getenv("DEEPEEL_REF_PIPE")) return -1;
    char *self = du_self_exe(), *pipe = du_fmt("%s.pipe", strcmp(out, "-") ? out : (feed ? feed : "ref"));
    Strv a = {0};
    sv_add(&a, self ? self : "deepeel"); sv_add(&a, "desync"); sv_add(&a, "ingest"); sv_add(&a, pipe); sv_add(&a, out);
    if (first > 1) { sv_add(&a, "--first"); sv_addf(&a, "%ld", first); }
    if (last > 0) { sv_add(&a, "--last"); sv_addf(&a, "%ld", last); }
    if (feed) { sv_add(&a, "--feed"); sv_add(&a, feed); }
    if (aligned) sv_add(&a, "--aligned");
    sv_add(&a, "--"); sv_add(&a, self ? self : "deepeel"); sv_add(&a, "desync"); sv_add(&a, sub);
    for (int i = 0; i < argc; i++) sv_add(&a, argv[i]);
    int rc = dp_desync_ingest(a.n - 3, a.v + 3);   // the arguments after "deepeel desync ingest"
    free(self); free(pipe);
    return rc;
}
