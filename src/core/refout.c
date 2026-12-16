// refout.c: the producer side of the reference-frame pipe (refpipe.h).  No dependency on the rest of deepeel: an external
// reference core (a native emulator harness) compiles this one file to feed `deepeel desync ingest`.
#include "refpipe.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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
