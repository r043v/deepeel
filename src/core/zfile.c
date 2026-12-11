// See zfile.h.  Layout: "DPZ1", then chunks of up to 8 MiB raw: u32 raw length, u32 stored length (== raw length: stored as is), data.
#define _GNU_SOURCE
#include "zfile.h"
#include <errno.h>
#include <lz4.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define ZCHUNK (8u << 20)

typedef struct { uint8_t *buf; size_t len, cap, pos; int write; char *path; } Z;

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

#ifndef _WIN32
static ssize_t zread(void *c, char *b, size_t n) {
    Z *z = c; if (z->pos >= z->len) return 0;
    if (n > z->len - z->pos) n = z->len - z->pos;
    memcpy(b, z->buf + z->pos, n); z->pos += n; return (ssize_t)n;
}
static ssize_t zwrite(void *c, const char *b, size_t n) {
    Z *z = c;
    if (z->pos + n > z->cap) {
        size_t nc = z->cap ? z->cap : (1u << 20);
        while (nc < z->pos + n) nc *= 2;
        uint8_t *nb = realloc(z->buf, nc); if (!nb) { errno = ENOMEM; return -1; }
        z->buf = nb; z->cap = nc;
    }
    if (z->pos > z->len) memset(z->buf + z->len, 0, z->pos - z->len);
    memcpy(z->buf + z->pos, b, n); z->pos += n; if (z->pos > z->len) z->len = z->pos;
    return (ssize_t)n;
}
static int zseek(void *c, off_t *off, int wh) {
    Z *z = c; int64_t b = wh == SEEK_SET ? 0 : wh == SEEK_CUR ? (int64_t)z->pos : (int64_t)z->len, p = b + *off;
    if (p < 0) { errno = EINVAL; return -1; }
    z->pos = (size_t)p; *off = p; return 0;
}
static int zflush_out(Z *z) {   // compress the buffer and publish it atomically
    const char *e = getenv("DEEPEEL_ZFILE"); int plain = e && *e == '0';
    char tmp[4200]; snprintf(tmp, sizeof tmp, "%s.zt", z->path);
    FILE *f = fopen(tmp, "wb"); if (!f) return -1;
    int ok = 1;
    if (plain) ok = fwrite(z->buf, 1, z->len, f) == z->len;
    else {
        uint8_t *out = malloc((size_t)LZ4_compressBound(ZCHUNK) + 8);
        ok = out && fwrite("DPZ1", 1, 4, f) == 4;
        for (size_t off = 0; ok && off < z->len; off += ZCHUNK) {
            uint32_t n = (uint32_t)(z->len - off < ZCHUNK ? z->len - off : ZCHUNK);
            int cl = LZ4_compress_default((const char *)z->buf + off, (char *)out + 8, (int)n, LZ4_compressBound((int)n));
            const uint8_t *src = out + 8; uint32_t sl = (uint32_t)cl;
            if (cl <= 0 || (uint32_t)cl >= n) { src = z->buf + off; sl = n; }
            uint8_t h[8]; put32(h, n); put32(h + 4, sl);
            ok = fwrite(h, 1, 8, f) == 8 && fwrite(src, 1, sl, f) == sl;
        }
        free(out);
    }
    if (fclose(f) || !ok || rename(tmp, z->path)) { unlink(tmp); return -1; }
    return 0;
}
static int zclose(void *c) {
    Z *z = c; int rc = z->write ? zflush_out(z) : 0;
    free(z->buf); free(z->path); free(z); return rc;
}
static const cookie_io_functions_t ZIO = { zread, zwrite, zseek, zclose };
#endif

FILE *dp_zopen(const char *path, const char *mode) {
    const int w = mode[0] == 'w';
#ifdef _WIN32
    if (w || mode[0] != 'r') return fopen(path, mode);
#else
    if (!w && mode[0] != 'r') return fopen(path, mode);
#endif   // append, update: plain
    Z *z = calloc(1, sizeof *z); if (!z) return NULL;
    z->write = w; z->path = strdup(path);
    if (!w) {
        FILE *f = fopen(path, "rb"); if (!f) { free(z->path); free(z); return NULL; }
        struct stat st; uint8_t *raw = NULL; size_t n = 0;
        if (!fstat(fileno(f), &st) && st.st_size > 0) { raw = malloc((size_t)st.st_size); n = raw ? fread(raw, 1, (size_t)st.st_size, f) : 0; }
        fclose(f);
        if (!raw && st.st_size > 0) { free(z->path); free(z); return NULL; }
        if (n >= 4 && !memcmp(raw, "DPZ1", 4)) {
            size_t total = 0, off = 4;
            for (size_t o = 4; o + 8 <= n; ) { total += get32(raw + o); o += 8 + get32(raw + o + 4); }
            z->buf = malloc(total ? total : 1); z->cap = total;
            int ok = z->buf != NULL;
            while (ok && off + 8 <= n) {
                uint32_t rl = get32(raw + off), sl = get32(raw + off + 4); off += 8;
                if (off + sl > n || z->len + rl > total) { ok = 0; break; }
                if (sl == rl) memcpy(z->buf + z->len, raw + off, rl);
                else ok = LZ4_decompress_safe((const char *)raw + off, (char *)z->buf + z->len, (int)sl, (int)rl) == (int)rl;
                z->len += rl; off += sl;
            }
            free(raw);
            if (!ok) { free(z->buf); free(z->path); free(z); return NULL; }
        } else { z->buf = raw; z->len = z->cap = n; }
    }
#ifdef _WIN32
    // no fopencookie: the decompressed bytes go through a temporary file; writing is uncompressed
    FILE *f = NULL;
    if (!w) { f = tmpfile(); if (f && z->len && fwrite(z->buf, 1, z->len, f) != z->len) { fclose(f); f = NULL; } if (f) rewind(f); }
    free(z->buf); free(z->path); free(z);
    return f;
#else
    FILE *f = fopencookie(z, w ? "w+" : "r", ZIO);
    if (!f) { free(z->buf); free(z->path); free(z); }
    return f;
#endif
}
