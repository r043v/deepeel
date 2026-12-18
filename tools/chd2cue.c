// chd2cue: extract a CD-ROM CHD into per-track .bin files and a .cue sheet (libchdr).
// Usage: chd2cue IN.chd OUTDIR   (writes OUTDIR/<base>.cue and OUTDIR/<base> (Track N).bin)
// Build: cc -O2 chd2cue.c -I<libchdr>/include -L... -lchdr-static -lchdr-lzma -lminiz -lzstd -lm
#include <libchdr/chd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME_RAW 2352u

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: chd2cue IN.chd OUTDIR\n"); return 2; }
    chd_file *chd;
    if (chd_open(argv[1], CHD_OPEN_READ, NULL, &chd) != CHDERR_NONE) { fprintf(stderr, "cannot open %s\n", argv[1]); return 1; }
    const chd_header *h = chd_get_header(chd);
    const unsigned unit = h->unitbytes, per_hunk = h->hunkbytes / unit;
    unsigned char *hunk = malloc(h->hunkbytes);
    const char *base = strrchr(argv[1], '/'); base = base ? base + 1 : argv[1];
    char stem[512]; snprintf(stem, sizeof stem, "%s", base);
    char *dot = strrchr(stem, '.'); if (dot) *dot = 0;
    char path[1200];
    snprintf(path, sizeof path, "%s/%s.cue", argv[2], stem);
    FILE *cue = fopen(path, "w");
    if (!cue) { perror(path); return 1; }
    unsigned frame_base = 0;   // first CHD frame of the current track (frames are padded to a multiple of 4)
    for (int idx = 0; idx < 99; idx++) {
        char meta[512]; uint32_t len = 0;
        int tn = 0, frames = 0, pregap = 0, postgap = 0; char type[32] = "", sub[32] = "", pgtype[32] = "", pgsub[32] = "";
        if (chd_get_metadata(chd, CDROM_TRACK_METADATA2_TAG, idx, meta, sizeof meta, &len, NULL, NULL) == CHDERR_NONE) {
            if (sscanf(meta, "TRACK:%d TYPE:%31s SUBTYPE:%31s FRAMES:%d PREGAP:%d PGTYPE:%31s PGSUB:%31s POSTGAP:%d",
                       &tn, type, sub, &frames, &pregap, pgtype, pgsub, &postgap) < 4) break;
        } else if (chd_get_metadata(chd, CDROM_TRACK_METADATA_TAG, idx, meta, sizeof meta, &len, NULL, NULL) == CHDERR_NONE) {
            if (sscanf(meta, "TRACK:%d TYPE:%31s SUBTYPE:%31s FRAMES:%d", &tn, type, sub, &frames) < 4) break;
        } else break;
        const int audio = !strcmp(type, "AUDIO");
        char bin[1200]; snprintf(bin, sizeof bin, "%s (Track %d).bin", stem, tn);
        char full[1300]; snprintf(full, sizeof full, "%s/%s", argv[2], bin);
        FILE *out = fopen(full, "wb");
        if (!out) { perror(full); return 1; }
        for (int f = 0; f < frames; f++) {
            const unsigned fr = frame_base + (unsigned)f, hn = fr / per_hunk, off = (fr % per_hunk) * unit;
            static unsigned cur = ~0u;
            if (hn != cur) { if (chd_read(chd, hn, hunk) != CHDERR_NONE) { fprintf(stderr, "read error hunk %u\n", hn); return 1; } cur = hn; }
            if (audio && !strcmp(type, "AUDIO")) {   // CHD stores CD audio big-endian, a .bin wants little-endian
                unsigned char swap[FRAME_RAW];
                for (unsigned i = 0; i < FRAME_RAW; i += 2) { swap[i] = hunk[off + i + 1]; swap[i + 1] = hunk[off + i]; }
                fwrite(swap, 1, FRAME_RAW, out);
            } else
                fwrite(hunk + off, 1, FRAME_RAW, out);
        }
        fclose(out);
        frame_base += ((unsigned)frames + 3u) & ~3u;
        const char *mode = audio ? "AUDIO" : !strcmp(type, "MODE1_RAW") || !strcmp(type, "MODE1") ? "MODE1/2352" :
                           !strcmp(type, "MODE2_RAW") ? "MODE2/2352" : "MODE2/2352";
        fprintf(cue, "FILE \"%s\" BINARY\n  TRACK %02d %s\n", bin, tn, mode);
        if (pregap > 0 && pgtype[0] == 'V')   // pregap stored in the file: INDEX 00 at its start
            fprintf(cue, "    INDEX 00 00:00:00\n    INDEX 01 %02d:%02d:%02d\n", pregap / 4500, pregap / 75 % 60, pregap % 75);
        else {
            if (pregap > 0) fprintf(cue, "    PREGAP %02d:%02d:%02d\n", pregap / 4500, pregap / 75 % 60, pregap % 75);
            fprintf(cue, "    INDEX 01 00:00:00\n");
        }
        fprintf(stderr, "track %d %s frames %d pregap %d (%s)\n", tn, type, frames, pregap, pgtype);
    }
    fclose(cue);
    chd_close(chd);
    printf("%s\n", path);
    return 0;
}
