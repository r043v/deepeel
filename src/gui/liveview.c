// liveview.c: `deepeel live FRAME...` — the supervisor's game screen. Every exploring child publishes its screen
// through --live-frame (w, h, frame, total, ARGB: platform-neutral); this shows the freshest one in the shared
// live window at native size, frame and source in the title. Esc or q closes.
#include "canvas.h"
#include "livewin.h"
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static int newest_in(const char *path, struct stat *best, char *out, size_t cap) {
    struct stat sb;
    if (stat(path, &sb)) return 0;
    if (S_ISDIR(sb.st_mode)) {   /* a campaign data directory: watch every child's .frame */
        DIR *d = opendir(path);
        if (!d) return 0;
        struct dirent *e;
        int found = 0;
        char sub[PATH_MAX];
        while ((e = readdir(d)))
            if (e->d_name[0] != '.') {
                snprintf(sub, sizeof sub, "%s/%s", path, e->d_name);
                if (newest_in(sub, best, out, cap)) found = 1;
            }
        closedir(d);
        return found;
    }
    size_t l = strlen(path);
    if (!S_ISREG(sb.st_mode) || l < 6 || strcmp(path + l - 6, ".frame")) return 0;
#ifdef _WIN32
    if (sb.st_mtime > best->st_mtime) {
#else
    if (sb.st_mtim.tv_sec > best->st_mtim.tv_sec ||
        (sb.st_mtim.tv_sec == best->st_mtim.tv_sec && sb.st_mtim.tv_nsec > best->st_mtim.tv_nsec)) {
#endif
        *best = sb;
        snprintf(out, cap, "%s", path);
        return 1;
    }
    return 0;
}

static int newest_frame(char *out, size_t cap, char **files, int nfiles) {
    struct stat best; memset(&best, 0, sizeof best);
#ifdef _WIN32
    best.st_mtime = -1;
#else
    best.st_mtim.tv_sec = -1;
#endif
    int found = 0;
    for (int i = 0; i < nfiles; ++i) if (newest_in(files[i], &best, out, cap)) found = 1;
    return found;
}
/* A frame file: w, h, frame (u64), total (u32), then w*h ARGB pixels. Returns 1 when the pixels were read. */
static int read_frame(const char *path, DpCanvas *c, uint64_t *frame, uint32_t *total) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint32_t hd[3];
    uint64_t fr;
    int ok = fread(hd, 4, 3, f) == 3 && fread(&fr, 8, 1, f) == 1;
    if (ok) {
        *total = hd[2];
        *frame = fr;
        ok = hd[0] > 0 && hd[0] <= 4096 && hd[1] > 0 && hd[1] <= 4096 &&
             (!c || (c->w == (int)hd[0] && c->h == (int)hd[1])) &&
             fread(c->px, 4, (size_t)hd[0] * hd[1], f) == (size_t)hd[0] * hd[1];
    }
    fclose(f);
    return ok;
}

int dp_live_command(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: deepeel live FRAME... (the --live-frame files of exploring children)\n"); return 2; }
    char path[PATH_MAX];
    DpCanvas *c = NULL;
    uint64_t frame = 0, shown_at = 0;
    uint32_t total = 0;
    char title[256];
    for (;;) {
        if (!newest_frame(path, sizeof path, argv + 2, argc - 2)) { fprintf(stderr, "deepeel live: no readable frame file\n"); return 2; }
        if (!c || !read_frame(path, c, &frame, &total)) {
            FILE *f = fopen(path, "rb");
            uint32_t hd[2] = {320, 224};
            if (f) { if (fread(hd, 4, 2, f) != 2) hd[0] = 320, hd[1] = 224; fclose(f); }
            dp_canvas_free(c);
            c = dp_canvas_new((int)hd[0], (int)hd[1], 0xff000000u);
            if (!c) { fprintf(stderr, "deepeel live: out of memory\n"); return 1; }
            continue;
        }
        if (frame != shown_at) {
            snprintf(title, sizeof title, "deepeel live: %s — frame %llu", path, (unsigned long long)frame);
            shown_at = frame;
        }
        struct timespec ts = { .tv_sec = 0, .tv_nsec = 16 * 1000 * 1000 };
        nanosleep(&ts, NULL);
        if (dp_livewin_show(c, title) != DP_LIVEWIN_SHOWN) break;
    }
    dp_livewin_close();
    dp_canvas_free(c);
    return 0;
}
