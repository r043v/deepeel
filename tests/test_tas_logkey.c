// A BizHawk 2.x GB input log names its keys "P1 Up|P1 Down|...": the controller prefix must not shift
// the characters of a frame (regression: the prefix used to become a key of its own).
#include "explore/tas.h"
#include "core/dpmasks.h"
#include "core/dpmachine.h"
#include "core/dpmovie.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int check(const char *key, const char *tag) {
    char path[256], err[256] = "";
    snprintf(path, sizeof path, "%s/tas_logkey_%d.txt", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)(size_t)tag[0]);
    FILE *f = fopen(path, "w");
    if (!f) return 1;
    // frames: Up, Right+A, Start, Select+B, Down+Left
    fprintf(f, "[Input]\nLogKey:%s\n|U........|\n|...R...A.|\n|....S....|\n|.....sB..|\n|.DL......|\n[/Input]\n", key);
    fclose(f);
    DpTas t;
    memset(&t, 0, sizeof t);
    if (!dp_tas_load(path, &t, err, sizeof err) || t.frames != 5) { printf("%s: load failed (%s)\n", tag, err); remove(path); return 1; }
    const uint8_t want[5] = { 0x40, 0x11, 0x08, 0x06, 0xA0 };
    int bad = 0;
    for (int i = 0; i < 5; i++)
        if (t.masks[i] != want[i]) { printf("%s: frame %d mask %02x, want %02x\n", tag, i, t.masks[i], want[i]); bad = 1; }
    dp_tas_free(&t);
    remove(path);
    return bad;
}

static int check_vbm(void) {
    const char *path = "test_tas_timeline.vbm";
    uint8_t data[0x46] = {
        [0] = 'V', [1] = 'B', [2] = 'M', [3] = 0x1a, [4] = 1,
        [0x0c] = 2, [0x15] = 1, [0x30] = 1, [0x3c] = 0x40,
        [0x40] = 0x41, [0x42] = 0x06, [0x44] = 0x18
    };
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    size_t written = fwrite(data, 1, sizeof data, f);
    int bad = fclose(f) != 0 || written != sizeof data;
    DpTas movie;
    char err[256] = "";
    if (!bad && dp_tas_load(path, &movie, err, sizeof err)) {
        bad = movie.timeline_frames != 2 || movie.frames != 3 ||
              movie.masks[0] != 0x41 ||
              movie.masks[1] != 0x06 ||
              movie.masks[2] != 0x18;
        dp_tas_free(&movie);
    } else bad = 1;

    size_t n;
    uint8_t *masks = dp_movie_masks(path, &n);
    const uint8_t want[] = {0x21, 0x50, 0x88};
    bad |= !masks || n != sizeof want || memcmp(masks, want, sizeof want);
    free(masks);
    f = fopen(path, "wb");
    if (!f) bad = 1;
    else {
        written = fwrite(data, 1, sizeof data - 2, f);
        bad |= fclose(f) != 0 || written != sizeof data - 2;
        if (dp_tas_load(path, &movie, err, sizeof err)) {
            dp_tas_free(&movie);
            bad = 1;
        }
    }
    remove(path);
    if (bad) fprintf(stderr, "VBM timeline or input conversion failed: %s\n", err);
    return bad;
}

// a Game Boy Advance recording: two controllers, ten buttons
static int check_gba_vbm(void) {
    uint8_t d[0x40 + 12] = { 'V', 'B', 'M', 0x1a, 1 };
    const char *path = "test_tas_gba.vbm";
    d[0x0C] = 2; d[0x15] = 3; d[0x16] = 1; d[0x3C] = 0x40;
    d[0x40] = 0x41; d[0x41] = 0x01;                  // frame 0: A Up R
    d[0x42] = 0xFF;                                  // controller 2, ignored
    d[0x44] = 0x08; d[0x45] = 0x02;                  // frame 1: Start L
    const uint32_t want[3] = { DP_IN_B1 | DP_IN_UP | DP_IN_X, DP_IN_START | DP_IN_C, 0 };
    char err[256] = "";
    int bad = 0;
    for (int pass = 0; pass < 2; pass++) {           // the second one starts from a savestate: refused
        d[0x14] = (uint8_t)pass;
        FILE *f = fopen(path, "wb");
        if (!f) return 1;
        size_t w = fwrite(d, 1, sizeof d, f);
        bad |= fclose(f) != 0 || w != sizeof d;
        DpMovie m;
        const int ok = dp_movie_load("gba", path, &m, err, sizeof err);
        bad |= ok == pass;
        if (ok) { bad |= m.frames != 3 || m.timeline_frames != 2 || memcmp(m.masks, want, sizeof want); dp_movie_free(&m); }
    }
    remove(path);
    if (bad) fprintf(stderr, "GBA VBM: %s\n", err);
    return bad;
}

// BizHawk 2 writes the GBA sensors as numbers ended by commas, ahead of the buttons.
static int check_gba_sensors(void) {
    const char *path = "test_tas_sensors.txt";
    char err[256] = "";
    FILE *f = fopen(path, "w");
    if (!f) return 1;
    fprintf(f, "[Input]\nLogKey:#Tilt X|Tilt Y|Tilt Z|Light Sensor|Up|Down|Left|Right|Start|Select|B|A|L|R|Power|\n");
    for (int i = 0; i < 600; i++) fprintf(f, "|    0,    0,    0,  100,...........|\n");
    fprintf(f, "|    0,  -12,    0,  100,U...S..A.R.|\n[/Input]\n");
    fclose(f);
    DpMovie movie;
    int bad = !dp_movie_load("gba", path, &movie, err, sizeof err);
    if (bad) printf("sensors: %s\n", err);
    else {
        bad = movie.frames != 601 || movie.masks[0] || movie.masks[599] ||
              movie.masks[600] != (DP_IN_UP | DP_IN_START | DP_IN_B1 | DP_IN_X);
        if (bad) printf("sensors: first %x last %x\n", movie.masks[0], movie.masks[movie.frames - 1]);
        dp_movie_free(&movie);
    }
    remove(path);
    return bad;
}

int main(void) {
    int bad = check_vbm() | check_gba_sensors() | check_gba_vbm();
    bad |= check("#Up|Down|Left|Right|Start|Select|B|A|Power|", "plain");
    bad |= check("#P1 Up|P1 Down|P1 Left|P1 Right|P1 Start|P1 Select|P1 B|P1 A|P1 Power|", "prefixed");
    return bad;
}
