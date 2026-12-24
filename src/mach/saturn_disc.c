// See saturn_disc.h.  A disc holds hundreds of megabytes but nearly all of it is streams (video, long samples): without
// them the files of a game take 15 to 30 MB.  The ROM space gets the boot area and directories, the files that are not
// streams, then the sectors no file owns.  The boot program is already there as the boot image: its sectors lead to it.
#include "saturn_disc.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include "../explore/core.h"
#include "../report/report.h"
#if defined __has_include
#if __has_include("saturn_files.h")
#include "saturn_files.h"
#define HAS_FILES 1
#endif
#endif

enum { SECTOR = 2048, HEAD = 65536, WHOLE_MAX = 32 << 20 };
#define NO_FILE UINT32_MAX

#ifndef HAS_FILES
typedef struct { char path[120]; uint32_t lba, size; } SaturnFile;
typedef enum { SATURN_FILE_UNKNOWN } SaturnFileKind;
#endif

struct DpSaturnDisc {
    const SaturnImage *image;
    SaturnFile *files;
    uint8_t *kind, *inner;   // SaturnFileKind; what a compressed file holds, or 1 << SaturnPlace of what is loaded
    uint32_t *full;          // size once unpacked
    uint8_t *use;            // 1 << SaturnPlace where most of the file was seen (dp_saturn_disc_uses)
    unsigned count;
    uint32_t sectors, used;  // sectors of the disc; of the window
    uint32_t *slot;          // per disc sector: ROM index of its first byte + 1, 0 = no place
};

static int sector_read(const DpSaturnDisc *d, uint32_t lba, uint8_t out[SECTOR])
{
#ifdef HAS_FILES   // a packed disc decodes the sector on demand
    const SaturnFile one = { .lba = lba, .size = SECTOR };
    return saturn_file_read(d->image, &one, 0, out, SECTOR);
#else
    const uint64_t at = (uint64_t)lba * d->image->sector_size + d->image->sector_header;
    if (at + SECTOR > d->image->disc_size) return 0;
    memcpy(out, d->image->disc + at, SECTOR);
    return 1;
#endif
}

static int place(DpSaturnDisc *d, uint32_t lba)
{
    if (lba >= d->sectors || d->slot[lba]) return 1;
    if (d->used >= DP_SATURN_DISC_WINDOW / SECTOR) return 0;
    d->slot[lba] = (uint32_t)(d->image->size + (size_t)d->used++ * SECTOR) + 1;
    return 1;
}

static uint32_t file_sectors(const SaturnFile *f) { return f->size / SECTOR + (f->size % SECTOR != 0); }

#ifdef HAS_FILES
static int is_stream(unsigned kind)
{
    return kind == SATURN_FILE_CINEPAK || kind == SATURN_FILE_MPEG || kind == SATURN_FILE_AIFF ||
           kind == SATURN_FILE_WAVE || kind == SATURN_FILE_ADX || kind == SATURN_FILE_EMPTY ||
           kind == SATURN_FILE_CDDA;
}

static void classify(DpSaturnDisc *d, unsigned i)
{
    const SaturnFile *f = &d->files[i];
    const uint32_t head = f->size < HEAD ? f->size : HEAD;
    d->kind[i] = SATURN_FILE_EMPTY;
    d->full[i] = f->size;
    if (saturn_file_is_cdda(d->image, f)) { d->kind[i] = SATURN_FILE_CDDA; return; }
    uint8_t *data = head ? malloc(head) : NULL;
    if (!data) return;
    if (saturn_file_read(d->image, f, 0, data, head)) {
        d->kind[i] = (uint8_t)saturn_file_kind(data, head);
        if (head < f->size && !is_stream(d->kind[i])) {   // the other formats are judged on the whole file
            uint8_t *whole = f->size <= WHOLE_MAX ? realloc(data, f->size) : NULL;
            if (whole) data = whole;
            if (whole && saturn_file_read(d->image, f, 0, data, f->size)) d->kind[i] = (uint8_t)saturn_file_kind(data, f->size);
            else d->kind[i] = SATURN_FILE_UNKNOWN;
        }
        if (d->kind[i] == SATURN_FILE_PRS) {
            const size_t n = saturn_prs(data, f->size, NULL, 0);
            uint8_t *plain = n ? malloc(n) : NULL;
            if (plain && saturn_prs(data, f->size, plain, n) == n) { d->inner[i] = (uint8_t)saturn_file_kind(plain, n); d->full[i] = (uint32_t)n; }
            free(plain);
        }
    }
    free(data);
}

static unsigned file_loads(const DpSaturnDisc *d, unsigned i, SaturnLoad loads[SATURN_LOADS_MAX])
{
    uint8_t head[SECTOR];
    if (d->kind[i] != SATURN_FILE_LOADS || !saturn_file_read(d->image, &d->files[i], 0, head, SECTOR)) return 0;
    return saturn_loads(head, d->files[i].size, loads);
}

static int same_bytes(const DpSaturnDisc *d, const SaturnFile *a, const SaturnFile *b, uint32_t from, uint32_t size)
{
    uint8_t x[SECTOR], y[SECTOR];
    for (uint32_t k = 0; k < size; k += SECTOR) {
        const uint32_t n = size - k < SECTOR ? size - k : SECTOR;
        if (!saturn_file_read(d->image, a, k, x, n) || !saturn_file_read(d->image, b, from + k, y, n) || memcmp(x, y, n)) return 0;
    }
    return 1;
}

// where the load lists put things, and the files that hold one of those alone (the list may round its size up)
static void classify_loads(DpSaturnDisc *d)
{
    SaturnLoad loads[SATURN_LOADS_MAX];
    for (unsigned i = 0; i < d->count; i++) {
        const unsigned n = file_loads(d, i, loads);
        for (unsigned l = 0; l < n; l++) {
            d->inner[i] |= (uint8_t)(1u << loads[l].place);
            if (loads[l].packing || loads[l].size < 64) continue;
            for (unsigned k = 0; k < d->count; k++) {
                const uint32_t size = d->files[k].size;
                if ((d->kind[k] != SATURN_FILE_UNKNOWN && d->kind[k] != SATURN_FILE_PART) || size > loads[l].size || loads[l].size - size > 3 ||
                    !same_bytes(d, &d->files[k], &d->files[i], loads[l].offset, size)) continue;
                d->kind[k] = SATURN_FILE_PART;
                d->inner[k] |= (uint8_t)(1u << loads[l].place);
            }
        }
    }
}

// the boot image already holds the program: its whole sectors share the image's bytes when they are the same
static void share_boot(DpSaturnDisc *d)
{
    const SaturnImage *image = d->image;
    uint8_t data[SECTOR];
    for (unsigned k = 0; k < image->count; k++) {
        const SaturnSegment *s = &image->segments[k];
        const uint64_t lba = s->file_offset / image->sector_size;
        if (s->file_offset % image->sector_size != image->sector_header || s->addr < image->base) continue;
        for (uint32_t off = 0; off + SECTOR <= s->size; off += SECTOR) {
            const uint64_t at = (uint64_t)(s->addr - image->base) + off, sector = lba + off / SECTOR;
            if (at + SECTOR > image->size || sector >= d->sectors) break;
            if (!d->slot[sector] && sector_read(d, (uint32_t)sector, data) && !memcmp(data, image->bytes + at, SECTOR))
                d->slot[sector] = (uint32_t)at + 1;
        }
    }
}
#endif

DpSaturnDisc *dp_saturn_disc_open(const SaturnImage *image)
{
    if (!image->disc || !image->sector_size) return NULL;
    DpSaturnDisc *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->image = image;
    d->sectors = (uint32_t)(image->disc_size / image->sector_size);
    d->slot = calloc(d->sectors ? d->sectors : 1, sizeof *d->slot);
    if (!d->slot) goto fail;
#ifdef HAS_FILES
    d->count = saturn_files(image, &d->files);
#endif
    if (!d->count) {
        for (uint32_t s = 0; s < d->sectors && place(d, s); s++) { }
        return d;
    }
#ifdef HAS_FILES
    d->kind = calloc(d->count, 1);
    d->inner = calloc(d->count, 1);
    uint8_t *owned = calloc(d->sectors ? d->sectors : 1, 1);
    d->full = calloc(d->count, sizeof *d->full);
    d->use = calloc(d->count, 1);
    if (!d->kind || !d->inner || !d->full || !d->use || !owned) { free(owned); goto fail; }
    share_boot(d);
    uint32_t first = d->sectors, program = NO_FILE;
    for (unsigned i = 0; i < d->count; i++) {
        const SaturnFile *f = &d->files[i];
        classify(d, i);
        if (f->size && f->lba < first) first = f->lba;
        if (image->count > 1 && f->size && f->lba == image->segments[1].file_offset / image->sector_size) program = i;
        for (uint32_t k = 0, n = file_sectors(f); k < n && f->lba < d->sectors && k < d->sectors - f->lba; k++) owned[f->lba + k] = 1;
    }
    if (program != NO_FILE) d->kind[program] = SATURN_FILE_PROGRAM;
    classify_loads(d);
    for (uint32_t s = 0; s < first && place(d, s); s++) { }
    for (unsigned i = 0; i < d->count; i++) {
        if (is_stream(d->kind[i])) continue;
        for (uint32_t k = 0, n = file_sectors(&d->files[i]); k < n && place(d, d->files[i].lba + k); k++) { }
    }
    static const uint8_t zero[SECTOR];
    uint8_t data[SECTOR];
    for (uint32_t s = first; s < d->sectors; s++)
        if (!owned[s] && !d->slot[s] && sector_read(d, s, data) && memcmp(data, zero, SECTOR) && !place(d, s)) break;
    free(owned);
    return d;
#endif
fail:
    dp_saturn_disc_close(d);
    return NULL;
}

void dp_saturn_disc_close(DpSaturnDisc *d)
{
    if (!d) return;
    free(d->files); free(d->kind); free(d->inner); free(d->full); free(d->use); free(d->slot);
    free(d);
}

size_t dp_saturn_disc_size(const DpSaturnDisc *d) { return d ? (size_t)d->used * SECTOR : 0; }

void dp_saturn_disc_fill(const DpSaturnDisc *d, uint8_t *rom)
{
    if (!d) return;
    for (uint32_t s = 0; s < d->sectors; s++)
        if (d->slot[s] > d->image->size) (void)sector_read(d, s, rom + d->slot[s] - 1);
}

int64_t dp_saturn_disc_index(const DpSaturnDisc *d, uint32_t offset)
{
    const uint32_t s = offset / SECTOR;
    return s < d->sectors && d->slot[s] ? (int64_t)d->slot[s] - 1 + offset % SECTOR : -1;
}

#ifdef HAS_FILES
static uint8_t map_class(unsigned kind)
{
    switch (kind) {
    case SATURN_FILE_PRS: return DP_MAP_INF_DATA;
    case SATURN_FILE_BMP: case SATURN_FILE_GIF: case SATURN_FILE_JPEG: return DP_MAP_DATA_VRAM;
    case SATURN_FILE_PALETTE: return DP_MAP_DATA_CRAM;
    case SATURN_FILE_TEXT: return DP_MAP_DATA_TEXT;
    case SATURN_FILE_M68K:   // code, but of the sound 68000: the SH-2 scan has nothing to find there
    case SATURN_FILE_EFFECT:
#ifdef SATURN_FILES_SOUND
    case SATURN_FILE_SOUND:
#endif
        return DP_MAP_DATA_AUDIO;
    case SATURN_FILE_TONE: return DP_MAP_DATA_SAMPLE;
    default: return 0;       // unknown, programs, streams (outside the window)
    }
}

static uint8_t place_class(unsigned place)
{
    switch (place) {
    case SATURN_PLACE_SOUND: return DP_MAP_DATA_AUDIO;
    case SATURN_PLACE_VDP1: case SATURN_PLACE_VDP2: return DP_MAP_DATA_VRAM;
    case SATURN_PLACE_COLOR: return DP_MAP_DATA_CRAM;
    default: return 0;       // work RAM: program or data
    }
}

static void mark(const DpSaturnDisc *d, uint8_t *known, const SaturnFile *f, uint32_t from, uint32_t size, uint8_t c)
{
    for (uint32_t k = from, end = from + size; c && k < end;) {
        const uint32_t left = SECTOR - k % SECTOR, n = end - k < left ? end - k : left;
        const int64_t at = (uint64_t)f->lba + k / SECTOR < d->sectors ? dp_saturn_disc_index(d, f->lba * SECTOR + k) : -1;
        if (at >= (int64_t)d->image->size) memset(known + at, c, n);
        k += n;
    }
}

// No format says what the file holds: only its use can.
static int is_untyped(const DpSaturnDisc *d, unsigned i)
{
    return d->kind[i] == SATURN_FILE_UNKNOWN || (d->kind[i] == SATURN_FILE_PRS && d->inner[i] == SATURN_FILE_UNKNOWN);
}

static uint8_t use_class(unsigned use)
{
    for (unsigned p = 0; p < SATURN_PLACES; p++) if (use >> p & 1u && place_class(p)) return place_class(p);
    return 0;
}

// "vdp2+sound" for a set of places
static const char *places_name(unsigned places, char *out, size_t room)
{
    size_t n = 0;
    out[0] = 0;
    for (unsigned p = 0; p < SATURN_PLACES; p++)
        if (places >> p & 1u) n += (size_t)snprintf(out + n, room - n, "%s%s", n ? "+" : "", saturn_place_name((SaturnPlace)p));
    return out;
}
#endif

int dp_saturn_disc_uses(DpSaturnDisc *d, const char *path)
{
#ifdef HAS_FILES
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512];
    if (!fgets(line, sizeof line, f) || strncmp(line, "# saturn file uses v1:", 22)) { fclose(f); errno = EINVAL; return 0; }
    while (fgets(line, sizeof line, f)) {
        char name[sizeof d->files->path];
        unsigned full, plain, work, sound, vdp1, vdp2, color, video;
        if (sscanf(line, "%119[^\t]\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u", name, &full, &plain, &work, &sound, &vdp1, &vdp2, &color, &video) != 9) continue;
        for (unsigned i = 0; i < d->count; i++) {
            if (d->full[i] != full || plain >= full || strcmp(d->files[i].path, name)) continue;
            const uint32_t half = (full - plain) / 2;   // of the bytes that can be told from others
            unsigned use = 0;
            // pictures share their file: both video memories count together, each is named from a tenth
            if (video > half) use = (vdp1 > half / 5 ? 1u << SATURN_PLACE_VDP1 : 0) | (vdp2 > half / 5 ? 1u << SATURN_PLACE_VDP2 : 0);
            else if (sound > half) use = 1u << SATURN_PLACE_SOUND;
            else if (color > half) use = 1u << SATURN_PLACE_COLOR;
            else if (work > half) use = 1u << SATURN_PLACE_WORK;
            // several records in one file: a place that says what the bytes are wins over work RAM, where all goes through
            if (use && (!d->use[i] || d->use[i] == 1u << SATURN_PLACE_WORK)) d->use[i] = (uint8_t)use;
        }
    }
    const int ok = !ferror(f);
    fclose(f);
    return ok;
#else
    (void)d; (void)path;
    errno = ENOTSUP;
    return 0;
#endif
}

uint8_t *dp_saturn_disc_known(const DpSaturnDisc *d)
{
    if (!d || !d->count) return NULL;
    uint8_t *known = calloc(d->image->size + dp_saturn_disc_size(d), 1);
#ifdef HAS_FILES
    for (unsigned i = 0; known && i < d->count; i++) {
        uint8_t c = map_class(d->kind[i]);
        if (d->kind[i] == SATURN_FILE_PRS && map_class(d->inner[i])) c = map_class(d->inner[i]);   // compressed: the type of what it holds
        if (d->kind[i] == SATURN_FILE_PART)   // one place, or none is sure
            for (unsigned p = 0; p < SATURN_PLACES; p++) if (d->inner[i] == 1u << p) c = place_class(p);
        if (is_untyped(d, i) && use_class(d->use[i])) c = use_class(d->use[i]);
        mark(d, known, &d->files[i], 0, d->files[i].size, c);
        SaturnLoad loads[SATURN_LOADS_MAX];
        for (unsigned l = 0, n = file_loads(d, i, loads); l < n; l++) mark(d, known, &d->files[i], loads[l].offset, loads[l].size, place_class(loads[l].place));
    }
#endif
    return known;
}

int dp_saturn_disc_report(const DpSaturnDisc *d, const uint8_t *flags, FILE *out, const char *list)
{
    if (!d) return 1;
    if (!d->count) {
        fprintf(out, "  disc: no file system read, first %u sectors of %u in the ROM space\n", d->used, d->sectors);
        return 1;
    }
    int ok = 1;
#ifdef HAS_FILES
    FILE *f = list ? fopen(list, "w") : NULL;
    if (list && !f) ok = 0;
    if (f) fprintf(f, "# deepeel saturn disc files v1: path\tlba\tsize\tformat\tholds\tin the ROM space\tread\texecuted\tseen in\n");
    struct { unsigned files, touched; uint64_t bytes, placed, read, run; } sum[SATURN_FILE_KINDS] = { 0 };
    for (unsigned i = 0; i < d->count; i++) {
        const SaturnFile *file = &d->files[i];
        uint64_t placed = 0, read = 0, run = 0;
        for (uint32_t k = 0; k < file->size; k += SECTOR) {
            const int64_t at = (uint64_t)file->lba + k / SECTOR < d->sectors ? dp_saturn_disc_index(d, (file->lba + k / SECTOR) * SECTOR) : -1;
            const uint32_t n = file->size - k < SECTOR ? file->size - k : SECTOR;
            if (at < 0) continue;
            placed += n;
            // the end of the program, less than a sector, is not shared with the boot image: what ran is seen there
            const SaturnSegment *boot = d->kind[i] == SATURN_FILE_PROGRAM ? &d->image->segments[1] : NULL;
            const uint8_t *twin = boot && k + n <= boot->size && boot->addr >= d->image->base &&
                                  (uint64_t)(boot->addr - d->image->base) + k + n <= d->image->size
                                      ? flags + (boot->addr - d->image->base) + k : NULL;
            for (uint32_t b = 0; b < n; b++) {
                const uint8_t seen = flags[at + b] | (twin ? twin[b] : 0);
                read += (seen & (DP_CORE_DATA | DP_CORE_COPIED | DP_CORE_COMPRESSED)) != 0;
                run += (seen & (DP_CORE_NATURAL | DP_CORE_FORCED)) != 0;
            }
        }
        const unsigned kind = d->kind[i];
        sum[kind].files++; sum[kind].touched += read || run;
        sum[kind].bytes += file->size; sum[kind].placed += placed; sum[kind].read += read; sum[kind].run += run;
        char places[40], seen_in[40];
        if (f) fprintf(f, "%s\t%u\t%u\t%s\t%s\t%llu\t%llu\t%llu\t%s\n", file->path, file->lba, file->size,
                       saturn_file_kind_name((SaturnFileKind)kind), kind == SATURN_FILE_PRS ? saturn_file_kind_name((SaturnFileKind)d->inner[i])
                       : d->inner[i] ? places_name(d->inner[i], places, sizeof places) : "-",
                       (unsigned long long)placed, (unsigned long long)read, (unsigned long long)run,
                       d->use[i] ? places_name(d->use[i], seen_in, sizeof seen_in) : "-");
    }
    if (f && fclose(f)) ok = 0;
    fprintf(out, "  disc files: %u, %u sectors of %u in the ROM space\n", d->count, d->used, d->sectors);
    for (unsigned k = 0; k < SATURN_FILE_KINDS; k++)
        if (sum[k].files) fprintf(out, "    %-8s %5u files %10llu bytes, %10llu in the ROM space, %u files used: %llu bytes read, %llu executed\n",
                                  saturn_file_kind_name((SaturnFileKind)k), sum[k].files, (unsigned long long)sum[k].bytes, (unsigned long long)sum[k].placed,
                                  sum[k].touched, (unsigned long long)sum[k].read, (unsigned long long)sum[k].run);
    unsigned held[SATURN_FILE_KINDS] = { 0 }, packed = 0;
    for (unsigned i = 0; i < d->count; i++) if (d->kind[i] == SATURN_FILE_PRS) { held[d->inner[i]]++; packed++; }
    if (packed) {
        fprintf(out, "    the prs hold:");
        for (unsigned k = 0; k < SATURN_FILE_KINDS; k++) if (held[k]) fprintf(out, " %s %u", saturn_file_kind_name((SaturnFileKind)k), held[k]);
        fprintf(out, "\n");
    }
    struct { unsigned files; uint64_t bytes; } by[4] = { 0 };   // no format: not seen, work RAM, video, sound or color
    for (unsigned i = 0; i < d->count; i++) {
        if (!is_untyped(d, i)) continue;
        const uint8_t c = use_class(d->use[i]);
        const unsigned k = !d->use[i] ? 0 : !c ? 1 : c == DP_MAP_DATA_VRAM ? 2 : 3;
        by[k].files++; by[k].bytes += d->files[i].size;
    }
    if (by[1].files + by[2].files + by[3].files)
        fprintf(out, "    no known format, by use: video %u files %llu bytes, sound or color %u files %llu bytes, work RAM only %u files %llu bytes, not seen %u files %llu bytes\n",
                by[2].files, (unsigned long long)by[2].bytes, by[3].files, (unsigned long long)by[3].bytes,
                by[1].files, (unsigned long long)by[1].bytes, by[0].files, (unsigned long long)by[0].bytes);
    uint64_t missing = sum[SATURN_FILE_UNKNOWN].bytes - sum[SATURN_FILE_UNKNOWN].placed + sum[SATURN_FILE_PRS].bytes - sum[SATURN_FILE_PRS].placed;
    if (missing) fprintf(out, "    %llu bytes of data files did not fit in the ROM space (%u MB)\n", (unsigned long long)missing, DP_SATURN_DISC_WINDOW >> 20);
#else
    (void)flags; (void)list;
#endif
    return ok;
}
