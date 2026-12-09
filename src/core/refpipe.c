// The reader side of the generic reference-frame pipe (refpipe.h).
#include "refpipe.h"
#include "desync.h"
#include "../explore/md_ref_feed.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#ifndef F_SETPIPE_SZ
#define F_SETPIPE_SZ 1031
#endif

typedef struct { int fd; double timeout; } Pipe;

static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec * 1e-9; }

// exactly n bytes; 1 ok, 0 EOF at a record boundary (got == 0 and eof_ok), -1 error (message on stderr)
static int read_full(Pipe *p, void *dst, size_t n, int eof_ok) {
    uint8_t *d = dst; size_t got = 0; double last = now_s();
    while (got < n) {
        struct pollfd pf = { p->fd, POLLIN, 0 };
        int r = poll(&pf, 1, 1000);
        if (r < 0 && errno != EINTR) { perror("ingest: poll"); return -1; }
        if (r <= 0) {
            if (now_s() - last > p->timeout) { fprintf(stderr, "ingest: the producer was silent for %.0f s\n", p->timeout); return -1; }
            continue;
        }
        ssize_t k = read(p->fd, d + got, n - got);
        if (k < 0) { if (errno == EAGAIN || errno == EINTR) continue; perror("ingest: read"); return -1; }
        if (k == 0) {   // the writer left (a FIFO reports EOF only after a writer connected)
            if (got == 0 && eof_ok) return 0;
            fprintf(stderr, "ingest: the producer closed the pipe in the middle of a record\n"); return -1;
        }
        got += (size_t)k; last = now_s();
    }
    return 1;
}

static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

int dp_desync_ingest(int argc, char **argv) {
    const char *pipe_path = NULL, *out = NULL, *feed_path = NULL; long first = 1, last = 0; double timeout = 300;
    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--first") && i + 1 < argc) first = atol(argv[++i]);
        else if (!strcmp(argv[i], "--last") && i + 1 < argc) last = atol(argv[++i]);
        else if (!strcmp(argv[i], "--feed") && i + 1 < argc) feed_path = argv[++i];
        else if (!strcmp(argv[i], "--timeout") && i + 1 < argc) timeout = atof(argv[++i]);
        else if (!pipe_path) pipe_path = argv[i];
        else if (!out) out = argv[i];
        else { fprintf(stderr, "ingest: unexpected %s\n", argv[i]); return 2; }
    }
    if (!pipe_path || !out) { fprintf(stderr, "usage: deepeel desync ingest PIPE OUT.dsy [--first N] [--last N] [--feed FEED] [--timeout S]\n"); return 2; }
    unlink(pipe_path);
    if (mkfifo(pipe_path, 0600)) { perror("ingest: mkfifo"); return 2; }
    Pipe p = { open(pipe_path, O_RDONLY | O_NONBLOCK), timeout };   // opened before the producer: its open of the write end succeeds at once
    if (p.fd < 0) { perror("ingest: open"); return 2; }
    fcntl(p.fd, F_SETPIPE_SZ, 1 << 20);   // best effort: a whole frame fits
    DpMdRefFeed *feed = feed_path ? dp_md_ref_feed_open(feed_path, 0) : NULL;
    if (feed_path && !feed) { fprintf(stderr, "ingest: cannot open the feed %s\n", feed_path); return 2; }
    DpDsyWriter w; if (!dp_dsy_open_ex(&w, out, 1, dp_dsy_env_interval())) { fprintf(stderr, "ingest: cannot create %s\n", out); return 2; }
    dp_dsy_async_start(&w);

    int rc = 1; uint8_t *buf = NULL; size_t cap = 0; uint32_t *px = NULL; char screen[256] = ""; unsigned sw = 0, sh = 0; long frame = 0;
    uint8_t head[5];
    if (read_full(&p, head, 5, 0) != 1 || memcmp(head, "DRP1", 4)) { fprintf(stderr, "ingest: no DRP1 header\n"); goto done; }
    {
        uint8_t nb[256]; unsigned n = head[4];
        if (n && read_full(&p, nb, n, 0) != 1) goto done;
        memcpy(screen, nb, n); screen[n] = 0;
        uint8_t wh[4]; if (read_full(&p, wh, 4, 0) != 1) goto done;
        sw = (unsigned)(wh[0] | wh[1] << 8); sh = (unsigned)(wh[2] | wh[3] << 8);
        if (n && sw && sh) px = malloc((size_t)sw * sh * 4);
    }
    for (;;) {
        uint8_t rh[8]; int r = read_full(&p, rh, 8, 1);
        if (r < 0) goto done;
        if (r == 0) { rc = last && frame != last ? 1 : 0; if (rc) fprintf(stderr, "ingest: the stream ended at frame %ld of %ld\n", frame, last); goto done; }
        uint32_t fr = u32(rh), size = u32(rh + 4);
        if (size > (1u << 30)) { fprintf(stderr, "ingest: absurd record size %u\n", size); goto done; }
        if (size > cap) { free(buf); buf = malloc(cap = size); if (!buf) goto done; }
        if (read_full(&p, buf, size, 0) != 1) goto done;
        unsigned n = size >= 2 ? (unsigned)(buf[0] | buf[1] << 8) : 0, off = 2;
        const char *names[64]; const uint8_t *data[64]; uint32_t lens[64]; char nm[64][32];
        if (n > 64) { fprintf(stderr, "ingest: %u blocks at frame %u\n", n, fr); goto done; }
        const uint8_t *shot = NULL;
        for (unsigned i = 0; i < n; i++) {
            if (off >= size) { fprintf(stderr, "ingest: truncated record at frame %u\n", fr); goto done; }
            unsigned l = buf[off++];
            if (l >= 32 || off + l + 4 > size) { fprintf(stderr, "ingest: bad block name at frame %u\n", fr); goto done; }
            memcpy(nm[i], buf + off, l); nm[i][l] = 0; off += l;
            uint32_t dl = u32(buf + off); off += 4;
            if (off + dl > size) { fprintf(stderr, "ingest: bad block length at frame %u\n", fr); goto done; }
            names[i] = nm[i]; data[i] = buf + off; lens[i] = dl; off += dl;
            if (px && !strcmp(nm[i], screen) && dl == (size_t)sw * sh * 4) shot = data[i];
        }
        frame = fr;
        if ((long)fr >= first && !dp_dsy_frame(&w, fr, n, names, data, lens)) { fprintf(stderr, "ingest: DSY write failed at frame %u\n", fr); goto done; }
        if (feed && shot) {   // lead-sync: the reference waits while the candidate is behind, so both windows show the same frame
            double deadline = now_s() + 30;
            while (feed->leader < fr) {
                if (now_s() > deadline) { fprintf(stderr, "ingest: the candidate stalled before frame %u\n", fr); goto done; }
                usleep(2000);
            }
            for (size_t i = 0, c = (size_t)sw * sh; i < c; i++) px[i] = u32(shot + 4 * i) & 0xFFFFFFu;
            dp_md_ref_publish(feed, px, (int)sw, (int)sh, fr, (uint32_t)(last ? last : fr), last && (long)fr == last);
        }
        if (last && (long)fr == last) { rc = 0; goto done; }
    }
done:
    if (!dp_dsy_flush(&w)) rc = 1;
    dp_dsy_close(&w);
    free(buf); free(px); close(p.fd); unlink(pipe_path);
    return rc;
}
