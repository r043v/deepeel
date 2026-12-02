#include "dppng.h"
#include "dputil.h"
#include "zip.h"
#include <stdlib.h>
#include <string.h>

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static int paeth(int a, int b, int c) {
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

// binary PPM (P6, maxval 255): the Snes9x harness writes its frames this way under a .png name
static uint32_t *decode_ppm(const uint8_t *d, size_t n, int *w, int *h) {
    size_t i = 2; long v[3]; int k = 0;
    while (k < 3 && i < n) {
        while (i < n && (d[i] == ' ' || d[i] == '\n' || d[i] == '\r' || d[i] == '\t')) i++;
        if (i < n && d[i] == '#') { while (i < n && d[i] != '\n') i++; continue; }
        long x = 0; int digits = 0;
        while (i < n && d[i] >= '0' && d[i] <= '9') { x = x * 10 + (d[i++] - '0'); digits++; }
        if (!digits) return NULL;
        v[k++] = x;
    }
    if (k < 3 || i >= n || v[2] != 255 || v[0] < 1 || v[1] < 1 || v[0] > 8192 || v[1] > 8192) return NULL;
    i++;   // the single whitespace after maxval
    size_t px = (size_t)v[0] * (size_t)v[1];
    if (n - i < px * 3) return NULL;
    uint32_t *out = malloc(px * sizeof *out);
    if (!out) return NULL;
    for (size_t q = 0; q < px; q++) out[q] = (uint32_t)d[i + q * 3] << 16 | (uint32_t)d[i + q * 3 + 1] << 8 | d[i + q * 3 + 2];
    *w = (int)v[0]; *h = (int)v[1];
    return out;
}

uint32_t *dp_img_decode(const uint8_t *d, size_t n, int *w, int *h) {
    if (n > 2 && d[0] == 'P' && d[1] == '6') return decode_ppm(d, n, w, h);
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a };
    if (n < 33 || memcmp(d, sig, 8)) return NULL;
    uint32_t W = 0, H = 0; int depth = 0, ctype = -1, interlace = 0;
    uint8_t *idat = NULL; size_t idat_n = 0; uint8_t pal[256 * 3] = {0};
    uint32_t *out = NULL; int ended = 0;
    for (size_t pos = 8; pos + 12 <= n;) {
        uint32_t len = be32(d + pos); const uint8_t *type = d + pos + 4, *body = d + pos + 8;
        if (pos + 12 + (size_t)len > n) goto fail;   // truncated: the file is still being written
        if (!memcmp(type, "IHDR", 4) && len >= 13) { W = be32(body); H = be32(body + 4); depth = body[8]; ctype = body[9]; interlace = body[12]; }
        else if (!memcmp(type, "PLTE", 4)) memcpy(pal, body, len > 768 ? 768 : len);
        else if (!memcmp(type, "IDAT", 4)) { uint8_t *g = realloc(idat, idat_n + len); if (!g) goto fail; idat = g; memcpy(idat + idat_n, body, len); idat_n += len; }
        else if (!memcmp(type, "IEND", 4)) { ended = 1; break; }
        pos += 12 + (size_t)len;
    }
    if (!ended || !W || !H || W > 8192 || H > 8192 || depth != 8 || interlace || idat_n < 3) goto fail;
    int ch = ctype == 0 ? 1 : ctype == 2 ? 3 : ctype == 3 ? 1 : ctype == 4 ? 2 : ctype == 6 ? 4 : 0;
    if (!ch) goto fail;
    size_t raw_n; uint8_t *raw = dp_inflate(idat + 2, idat_n - 2, &raw_n);   // skip the zlib header; the Adler-32 tail is ignored
    free(idat); idat = NULL;
    size_t stride = (size_t)W * ch;
    if (!raw || raw_n < (stride + 1) * H) { free(raw); return NULL; }
    out = malloc((size_t)W * H * sizeof *out);
    uint8_t *prev = calloc(1, stride), *cur = malloc(stride);
    if (!out || !prev || !cur) { free(raw); free(prev); free(cur); free(out); return NULL; }
    for (uint32_t y = 0; y < H; y++) {
        const uint8_t *row = raw + (size_t)y * (stride + 1); int f = row[0]; row++;
        for (size_t x = 0; x < stride; x++) {
            int a = x >= (size_t)ch ? cur[x - ch] : 0, b = prev[x], c = x >= (size_t)ch ? prev[x - ch] : 0, v = row[x];
            switch (f) { case 1: v += a; break; case 2: v += b; break; case 3: v += (a + b) / 2; break; case 4: v += paeth(a, b, c); break; default: break; }
            cur[x] = (uint8_t)v;
        }
        for (uint32_t x = 0; x < W; x++) {
            const uint8_t *p = cur + (size_t)x * ch; uint32_t r, g, b;
            if (ctype == 3) { r = pal[p[0] * 3]; g = pal[p[0] * 3 + 1]; b = pal[p[0] * 3 + 2]; }
            else if (ch < 3) r = g = b = p[0];
            else { r = p[0]; g = p[1]; b = p[2]; }
            out[(size_t)y * W + x] = r << 16 | g << 8 | b;
        }
        memcpy(prev, cur, stride);
    }
    free(raw); free(prev); free(cur);
    *w = (int)W; *h = (int)H;
    return out;
fail:
    free(idat); free(out);
    return NULL;
}

uint32_t *dp_img_load(const char *path, int *w, int *h) {
    size_t n; uint8_t *d = du_read_file(path, &n);
    if (!d) return NULL;
    uint32_t *px = dp_img_decode(d, n, w, h);
    free(d);
    return px;
}
