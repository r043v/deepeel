// A BizHawk 2.x GB input log names its keys "P1 Up|P1 Down|...": the controller prefix must not shift
// the characters of a frame (regression: the prefix used to become a key of its own).
#include "explore/tas.h"
#include "core/dpmasks.h"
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

int main(void) {
    int bad = check_vbm();
    bad |= check("#Up|Down|Left|Right|Start|Select|B|A|Power|", "plain");
    bad |= check("#P1 Up|P1 Down|P1 Left|P1 Right|P1 Start|P1 Select|P1 B|P1 A|P1 Power|", "prefixed");
    return bad;
}
