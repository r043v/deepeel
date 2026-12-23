/* saturnpads: the pad timeline of a Saturn movie for a native player (the m0boy
 * Saturn host, `saturn_host IMAGE --pads OUT.pads`), through the loader the
 * replay itself uses (dp_movie_load: LogKey columns, 3D control pad axes,
 * Saturnus shoulder thresholds).  No ad-hoc re-parse of the input log.
 *
 * The movie is resolved through the TASVideos API first (the check of
 * `deepeel tasdb emu`): nothing is written for a timeline the database does
 * not know.  The publication/submission id is read from the database directory
 * layout (movies/<game>/<NNNN[M|S]>/) or given with --id.
 *
 * Output: 8 bytes per frame, little endian: the 16-bit mask (bit0 Up, 1 Down,
 * 2 Left, 3 Right, 4 A, 5 B, 6 C, 7 Start, 8 X, 9 Y, 10 Z, 11 L, 12 R; 1 =
 * pressed) then the axes X, Y, R, L (0..255). */
#include "core/tasdb.h"
#include "core/dpmovie.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *movie_id(const char *path) {
    const char *slash = strrchr(path, '/'), *name = slash ? slash + 1 : path;
    const size_t n = strlen(name);
    return n > 1 && strchr("MS", name[n - 1]) && strspn(name, "0123456789") == n - 1 ? name : NULL;
}

int main(int argc, char **argv) {
    const char *movie = 0, *rom = 0, *out = 0, *id = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--id") && i + 1 < argc) id = argv[++i];
        else if (!strcmp(argv[i], "--dir") && i + 1 < argc) setenv("DEEPEEL_TASDB", argv[++i], 1);
        else if (!movie) movie = argv[i];
        else if (!rom) rom = argv[i];
        else if (!out) out = argv[i];
    }
    if (!movie || !rom || !out) {
        fprintf(stderr, "usage: saturnpads [--id NNNN[M|S]] [--dir TASDB] MOVIE ROM OUT.pads\n");
        return 2;
    }
    DpMovie m;
    char err[256];
    if (!dp_movie_load("saturn", movie, &m, err, sizeof err)) {
        fprintf(stderr, "saturnpads: %s\n", err);
        return 1;
    }
    if (dp_tasdb_emu(rom, (long)m.frames, id ? id : movie_id(movie), rom)) {
        fprintf(stderr, "saturnpads: the TASVideos API does not resolve %s (%u frames); no timeline written\n", movie, m.frames);
        dp_movie_free(&m);
        return 1;
    }
    FILE *f = fopen(out, "wb");
    if (!f) {
        perror(out);
        dp_movie_free(&m);
        return 1;
    }
    for (uint32_t i = 0; i < m.frames; i++) {
        const DpSaturnPad *pad = m.saturn_pads ? &m.saturn_pads[i] : 0;
        const uint32_t mask = pad ? pad->buttons : m.masks[i];   /* with a pad table, masks[] holds its indices */
        unsigned char record[8] = {
            (unsigned char)mask, (unsigned char)(mask >> 8),
            pad ? pad->axes[0] : 128, pad ? pad->axes[1] : 128, pad ? pad->axes[2] : 0, pad ? pad->axes[3] : 0
        };
        fwrite(record, 1, sizeof record, f);
    }
    if (fclose(f)) {
        perror(out);
        dp_movie_free(&m);
        return 1;
    }
    fprintf(stderr, "saturnpads: %u frames (%s pad) -> %s\n", m.frames, m.saturn_pads ? "3D control" : "digital", out);
    dp_movie_free(&m);
    return 0;
}
