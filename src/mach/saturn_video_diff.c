// Recompose the published framebuffer, never the command list being prepared.
#include "../platform/saturn/saturn_platform.h"
#include "../core/dsy_reader.h"
#include "saturn_vdp.h"
#ifdef DP_HAS_SATURN_VULKAN
#include "saturn_vulkan.h"
#endif
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PIXELS (SATURN_VDP_MAX_W * SATURN_VDP_MAX_H)
typedef struct {
    Saturn machine;
#ifdef DP_HAS_SATURN_VULKAN
    SaturnVulkan *video;
#endif
    uint32_t full[PIXELS], layer[PIXELS], best[PIXELS];
    uint8_t ref[3 * PIXELS];
    unsigned w, h, ref_low_bits;
    uint8_t palette[sizeof(((SaturnState *)0)->cram)];
    int fixed_palette;
} Video;

static int load_record(Video *v, const DsyRec *rec)
{
    SaturnState *s = &v->machine.state;
    s->vdp1_draw_fb = 1;
    struct { const char *name; void *dst; size_t len; } blocks[] = {
        {"vdp1display", s->framebuffer[0], sizeof s->framebuffer[0]},
        {"vdp2reg", s->vdp2_regs, sizeof s->vdp2_regs},
        {"vram", s->vdp2, sizeof s->vdp2},
        {"cram", s->cram, sizeof s->cram}
    };
    for (unsigned i = 0; i < sizeof blocks / sizeof blocks[0]; i++) {
        const DsyBlk *b = dsy_find(rec, blocks[i].name);
        if (!b || b->len != blocks[i].len) {
            fprintf(stderr, "frame %u: need %s (%zu bytes), capture with DEEPEEL_SAT_DSY_VDP1_FB=1\n",
                    rec->frame, blocks[i].name, blocks[i].len);
            return 0;
        }
        memcpy(blocks[i].dst, b->d, b->len);
    }
    if (v->fixed_palette) memcpy(s->cram, v->palette, sizeof v->palette);
    return 1;
}

static int render(Video *v, uint32_t *pixels)
{
    unsigned w = 0, h = 0;
#ifdef DP_HAS_SATURN_VULKAN
    if (v->video) {
        if (!saturn_vulkan_render(v->video, &v->machine, NULL, pixels, &w, &h)) {
            fprintf(stderr, "Vulkan render failed\n");
            return 0;
        }
    } else
#endif
        saturn_render(&v->machine, pixels, &w, &h);
    if (w == v->w && h == v->h) return 1;
    fprintf(stderr, "render %ux%u differs from cropped reference %ux%u\n", w, h, v->w, v->h);
    return 0;
}

static int reference(Video *v, const char *path, unsigned crop)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 0; }
    unsigned maxval;
    char sep;
    int ok = fscanf(f, "P6 %u %u %u%c", &v->w, &v->h, &maxval, &sep) == 4 &&
        (sep == '\n' || sep == ' ') && maxval == 255 && v->w && v->w <= SATURN_VDP_MAX_W &&
        v->h <= SATURN_VDP_MAX_H && v->h > 2 * crop;
    if (ok) {
        size_t stride = v->w * 3;
        ok = fread(v->ref, stride, v->h, f) == v->h;
        v->h -= 2 * crop;
        if (ok && crop) memmove(v->ref, v->ref + crop * stride, v->h * stride);
    }
    fclose(f);
    if (ok)
        for (unsigned i = 0; i < 3 * v->w * v->h; i++)
            v->ref_low_bits += (v->ref[i] & 7) != 0;
    if (!ok) fprintf(stderr, "expected P6 RGB888 reference with valid dimensions and crop\n");
    return ok;
}

static double rmse(const Video *v, const uint32_t *pixels)
{
    uint64_t sum = 0;
    for (unsigned i = 0; i < v->w * v->h; i++)
        for (unsigned k = 0; k < 3; k++) {
            int d = (int)((pixels[i] >> (16 - 8*k)) & 255) - v->ref[3*i+k];
            sum += d*d;
        }
    return sqrt((double)sum / (3 * v->w * v->h));
}

static unsigned changed(const Video *v)
{
    unsigned n = 0;
    for (unsigned i = 0; i < v->w * v->h; i++)
        n += ((v->full[i] ^ v->layer[i]) & 0xffffff) != 0;
    return n;
}

static int measure(Video *v, const DsyRec *rec, double *score)
{
    if (!load_record(v, rec) || !render(v, v->full)) return 0;
    *score = rmse(v, v->full);
    unsigned low_bits = 0;
    for (unsigned i = 0; i < v->w * v->h; i++)
        for (unsigned shift = 0; shift < 24; shift += 8)
            low_bits += ((v->full[i] >> shift) & 7) != 0;
    SaturnState *s = &v->machine.state;
    uint8_t *r = s->vdp2_regs;
    unsigned bg = r[0x21];
    unsigned offsets = r[0x111];
    r[0x111] &= ~0x1f; // Disable color offsets on NBG0-3 and RBG0 only.
    if (!render(v, v->layer)) return 0;
    double no_offset = rmse(v, v->layer);
    unsigned offset_pixels = changed(v);
    r[0x111] = offsets;
    r[0x21] = 0;
    if (!render(v, v->layer)) return 0;
    double no_bg = rmse(v, v->layer);
    unsigned bg_pixels = changed(v);
    r[0x21] = bg;
    memset(s->framebuffer[0], 0, sizeof s->framebuffer[0]);
    if (!render(v, v->layer)) return 0;
    printf("frame=%u rmse=%.4f no_bg=%.4f no_vdp1=%.4f bg_pixels=%u vdp1_pixels=%u "
           "BGON=%02x%02x CCCTL=%02x%02x COAR=%02x%02x "
           "CLOFEN=%02x CLOFSL=%02x COBR=%02x%02x no_bg_offset=%.4f offset_pixels=%u rgb_low3=%u ref_low3=%u\n",
           rec->frame, *score, no_bg, rmse(v, v->layer), bg_pixels, changed(v),
           r[32], bg, r[236], r[237], r[276], r[277],
           offsets, r[0x113], r[0x11a], r[0x11b], no_offset, offset_pixels, low_bits, v->ref_low_bits);
    return 1;
}

// One vote per pair of non-black pixels gives the intersection for each
// translation, without wrapping pixels at the image boundaries.
typedef struct {
    unsigned count, left, top, right, bottom;
    int pos[PIXELS];
} Mask;

static void add_pixel(Mask *m, unsigned x, unsigned y, unsigned stride)
{
    if (!m->count || x < m->left) m->left = x;
    if (!m->count || x > m->right) m->right = x;
    if (!m->count || y < m->top) m->top = y;
    if (!m->count || y > m->bottom) m->bottom = y;
    m->pos[m->count++] = (int)(y * stride + x);
}

static void describe(const char *name, const Mask *m)
{
    printf("%s_pixels=%u %s_box=", name, m->count, name);
    if (m->count) printf("%u,%u-%u,%u ", m->left, m->top, m->right, m->bottom);
    else printf("empty ");
}

static int align_masks(const Video *v)
{
    int stride = 2 * (int)v->w - 1;
    int center = (int)(v->h - 1) * stride + (int)v->w - 1;
    unsigned *votes = calloc(2 * center + 1, sizeof *votes);
    Mask *a = calloc(1, sizeof *a), *b = calloc(1, sizeof *b);
    if (!votes || !a || !b) { free(a); free(b); free(votes); return 0; }
    for (unsigned i = 0; i < v->w * v->h; i++) {
        const uint8_t *rgb = v->ref + 3*i;
        if (v->best[i] & 0xffffff) add_pixel(a, i % v->w, i / v->w, stride);
        if (rgb[0] || rgb[1] || rgb[2]) add_pixel(b, i % v->w, i / v->w, stride);
    }
    describe("candidate", a);
    describe("ref", b);
    for (unsigned i = 0; i < a->count; i++)
        for (unsigned j = 0; j < b->count; j++)
            votes[center - a->pos[i] + b->pos[j]]++;
    int peak = center;
    for (int i = 0; i <= 2 * center; i++)
        if (votes[i] > votes[peak]) peak = i;
    unsigned total = a->count + b->count - votes[peak];
    printf("intersection=%u dx=%d dy=%d aligned_intersection=%u iou=%.6f\n",
           votes[center], peak % stride - center % stride, peak / stride - center / stride,
           votes[peak], total ? (double)votes[peak] / total : 1.0);
    free(a); free(b); free(votes);
    return 1;
}

static int number(const char *s, unsigned *n)
{
    char *end;
    unsigned long long value = strtoull(s, &end, 10);
    if (*s < '0' || *s > '9' || *end || value > UINT32_MAX) return 0;
    *n = (unsigned)value;
    return 1;
}

int dp_saturn_video_diff(int argc, char **argv)
{
    unsigned first, last, crop = 0, donor = 0;
    int align = 0, freeze = 0;
    for (int i = 7; i < argc; i++) {
        if (!strcmp(argv[i], "--align")) align = 1;
        else if (!strcmp(argv[i], "--crop-y") && i + 1 < argc && number(argv[i+1], &crop)) i++;
        else if (!strcmp(argv[i], "--cram-frame") && i + 1 < argc && number(argv[i+1], &donor)) {
            freeze = 1;
            i++;
        } else goto usage;
    }
    if (argc < 7 || !number(argv[4], &first) || !number(argv[5], &last) ||
        first > last || donor > first || crop >= SATURN_VDP_MAX_H / 2) {
usage:
        fprintf(stderr, "usage: deepeel desync saturn-video CAPTURE.dsy FIRST LAST REF.ppm "
                        "[--crop-y N] [--align] [--cram-frame N<=FIRST]\n");
        return 2;
    }
    Video *v = calloc(1, sizeof *v);
    DsyReader reader;
    if (!v || !reference(v, argv[6], crop) || !dsy_open(&reader, argv[3], 0)) { free(v); return 1; }
#ifdef DP_HAS_SATURN_VULKAN
    v->video = saturn_vulkan_create();
    if (v->video) printf("renderer=Vulkan\n");
    else
#endif
        printf("renderer=CPU\n");
    const char *const names[] = {"vdp1display", "vdp2reg", "vram", "cram"};
    reader.want = names;
    reader.nwant = 4;
    reader.allow_empty = reader.check_order = 1;
    dsy_seek(&reader, freeze ? donor : first);
    double best = 256;
    unsigned frame = 0, count = 0;
    DsyRec rec;
    int rc;
    while ((rc = dsy_next(&reader, &rec)) > 0) {
        unsigned n = rec.frame;
        if (freeze && !v->fixed_palette && n >= donor) {
            const DsyBlk *block = dsy_find(&rec, "cram");
            if (n != donor || !block || block->len != sizeof v->palette) {
                fprintf(stderr, "missing or invalid cram at frame %u\n", donor);
                dsy_rec_free(&rec);
                rc = -1;
                break;
            }
            memcpy(v->palette, block->d, sizeof v->palette);
            v->fixed_palette = 1;
            printf("cram_frame=%u\n", donor);
        }
        if (n >= first && n <= last) {
            double score;
            if (!measure(v, &rec, &score)) { dsy_rec_free(&rec); rc = -1; break; }
            if (score < best) {
                best = score;
                frame = n;
                if (align) memcpy(v->best, v->full, v->w * v->h * sizeof *v->best);
            }
            count++;
        }
        dsy_rec_free(&rec);
        if (n >= last) break;
    }
#ifdef DP_HAS_SATURN_VULKAN
    if (v->video) saturn_vulkan_close(v->video);
#endif
    dsy_close(&reader);
    if (rc < 0 || !count) {
        if (rc >= 0) fprintf(stderr, "no frames in range\n");
        free(v);
        return 1;
    }
    printf("best_frame=%u rmse=%.4f measured=%u\n", frame, best, count);
    int ok = !align || align_masks(v);
    free(v);
    return ok ? 0 : 1;
}
