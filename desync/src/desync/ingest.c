// The reader side of the generic reference-frame pipe (refpipe.h).
#ifdef _WIN32
#include "proc.h"
#endif
#include "dsy4/refpipe.h"
#include "dsy4/typemap.h"
#include "desync/util.h"
#include "desync/desync.h"
#include "desync/screencmp.h"
#include "desync/ref_feed.h"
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
    const char *pipe_path = NULL, *out = NULL, *feed_path = NULL, *screen_as = NULL, *platform = NULL; long first = 1, last = 0; double timeout = 300; int aligned = 0, cmd = -1;
    char raw_name[32] = ""; unsigned long raw_size = 0;   // --raw NAME:SIZE: headerless frames of one domain, numbered from 0
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--")) { cmd = i + 1; break; }
        if (!strcmp(argv[i], "--first") && i + 1 < argc) first = atol(argv[++i]);
        else if (!strcmp(argv[i], "--last") && i + 1 < argc) last = atol(argv[++i]);
        else if (!strcmp(argv[i], "--feed") && i + 1 < argc) feed_path = argv[++i];
        else if (!strcmp(argv[i], "--platform") && i + 1 < argc) platform = argv[++i];
        else if (!strcmp(argv[i], "--screen-as") && i + 1 < argc) screen_as = argv[++i];
        else if (!strcmp(argv[i], "--timeout") && i + 1 < argc) timeout = atof(argv[++i]);
        else if (!strcmp(argv[i], "--aligned")) aligned = 1;
        else if (!strcmp(argv[i], "--raw") && i + 1 < argc) {
            const char *v = argv[++i], *c = strchr(v, ':'); char *end = NULL;
            raw_size = c ? strtoul(c + 1, &end, 0) : 0;
            if (!c || c == v || (size_t)(c - v) >= sizeof raw_name || !raw_size || raw_size > (1u << 30) || *end) { fprintf(stderr, "ingest: --raw is NAME:SIZE\n"); return 2; }
            memcpy(raw_name, v, (size_t)(c - v)); raw_name[c - v] = 0;
        }
        else if (!pipe_path) pipe_path = argv[i];
        else if (!out) out = argv[i];
        else { fprintf(stderr, "ingest: unexpected %s\n", argv[i]); return 2; }
    }
    if (!pipe_path || !out) { fprintf(stderr, "usage: desync ingest PIPE OUT.dsy [--first N] [--last N] [--feed FEED] [--aligned] [--screen-as NAME] [--platform NAME] [--raw NAME:SIZE] [--timeout S] [-- PRODUCER ARGS...]\n"); return 2; }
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
    struct stat pst;
    const int is_file = cmd < 0 && !stat(pipe_path, &pst) && S_ISREG(pst.st_mode);   // a DRP1 stream recorded in a plain file (a Lua hook, a small tool): imported as is
    if (!is_file) { unlink(pipe_path); if (mkfifo(pipe_path, 0600)) { perror("ingest: mkfifo"); return 2; } }
    Pipe p = { open(pipe_path, is_file ? O_RDONLY : O_RDONLY | O_NONBLOCK), timeout, 0, 0 };   // a pipe is opened before the producer: its open of the write end succeeds at once
    if (p.fd < 0) { perror("ingest: open"); return 2; }
    if (!is_file) fcntl(p.fd, F_SETPIPE_SZ, 1 << 20);   // best effort: a whole frame fits
#endif
    DpMdRefFeed *feed = feed_path ? dp_md_ref_feed_open(feed_path, 0) : NULL;
    if (feed_path && !feed) { fprintf(stderr, "ingest: cannot open the feed %s\n", feed_path); return 2; }
    DpScrWriter *scr = dp_scr_open_env();
    const int nodsy = !strcmp(out, "-");   // feed/screen only: no DSY record
    DpDsyWriter w = {0}; if (!nodsy && !dp_dsy_open_ex(&w, out, aligned, dp_dsy_env_interval())) { fprintf(stderr, "ingest: cannot create %s\n", out); return 2; }
    if (!nodsy && platform) {   // a self-describing header: the producer and the platform's typed register layout (typemap.h), as a deepeel capture carries
        char *mb = NULL; size_t ms = 0; FILE *mf = open_memstream(&mb, &ms);
        if (mf) { fprintf(mf, "producer=reference\nplatform=%s\n", platform); const char *t = dp_platform_types(platform); if (t) fputs(t, mf); fclose(mf); w.meta = mb; w.metalen = (uint32_t)ms; }
    }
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
    if (raw_size) {   // a plain memory dump, one block per frame (an emulator script, a debug dump): no record header
        if (!(buf = malloc(raw_size))) goto done;
        const char *names[1] = { raw_name }; const uint8_t *data[1]; uint32_t lens[1] = { (uint32_t)raw_size };
        for (uint32_t fr = 0;; fr++) {
            int r = read_full(&p, buf, raw_size, 1);
            if (r < 0) goto done;
            if (r == 0 || (last && (long)fr > last)) { rc = last && (long)fr <= last; if (rc) fprintf(stderr, "ingest: the dump ended before frame %ld\n", last); goto done; }
            data[0] = buf;
            if (!nodsy && (long)fr >= first && !dp_dsy_frame(&w, fr, 1, names, data, lens)) { fprintf(stderr, "ingest: DSY write failed at frame %u\n", fr); goto done; }
        }
    }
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
    if (!is_file) unlink(pipe_path);   // a stream recorded in a plain file is the caller's
#endif
    return rc;
}

// ------------------------------------------------------------------------------------------------ supervision (producer side: refout.c)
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
    int rc = dp_desync_ingest(a.n - 3, a.v + 3);   // the arguments after "desync ingest"
    free(self); free(pipe);
    return rc;
}
