#include "../../core/dpmovie.h"
#include "../../core/dpmachine.h"
#include "../../core/zip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zlib.h>

static const uint32_t pads[] = {
    DP_IN_B2, DP_IN_Y, DP_IN_SELECT, DP_IN_START, DP_IN_UP, DP_IN_DOWN,
    DP_IN_LEFT, DP_IN_RIGHT, DP_IN_B1, DP_IN_X, DP_IN_C, DP_IN_Z
};

static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int smv(const uint8_t *p, size_t n, DpMovie *out) {
    if (n < 32 || memcmp(p, "SMV\x1a", 4) || le32(p + 4) != 1 ||
        p[20] != 1 || !(p[21] & 1)) return 0;
    uint32_t frames = le32(p + 16), sram = le32(p + 24), input = le32(p + 28);
    if (sram < 32 || sram >= input || input > n || (uint64_t)frames + 1 > (n - input) / 2) return 0;
    z_stream stream = {0};
    uint8_t save[0x20000 + 1];
    if (inflateInit2(&stream, 31) != Z_OK) return 0;
    stream.next_in = (Bytef *)p + sram;
    stream.avail_in = input - sram;
    stream.next_out = save;
    stream.avail_out = sizeof save;
    int status = inflate(&stream, Z_FINISH);
    inflateEnd(&stream);
    if (status != Z_STREAM_END || stream.total_out != 0x20000) return 0;
    out->sram = malloc(stream.total_out);
    if (!out->sram) return 0;
    memcpy(out->sram, save, stream.total_out);
    out->sram_size = stream.total_out;
    out->masks = calloc(frames, sizeof *out->masks);
    if (!out->masks) return 0;
    out->frames = frames;
    /* Sample 0 is the baseline controller state loaded on movie open before
     * frame 1; sample f (f >= 1) is latched at scanline 224 of frame f, just
     * before VBlank auto-joypad reads it.  Keeping sample 0 at masks[0] keeps
     * every sample aligned with snes9x's V_Counter == 224 boundary. */
    p += input;
    for (uint32_t f = 0; f < frames; f++, p += 2) {
        uint16_t word = p[0] | p[1] << 8;
        if (word == 0xffff) out->masks[f] = DP_MOVIE_RESET;
        else for (unsigned b = 0; b < 12; b++) if (word & (0x8000u >> b)) out->masks[f] |= pads[b];
    }
    return 1;
}

static int text_movie(char *p, int lsnes, DpMovie *out) {
    static const char *const names[] = {"B","Y","Select","Start","Up","Down","Left","Right","A","X","L","R"};
    uint32_t keys[12] = {0}, seen = 0;
    size_t cap = 0;
    char *save = NULL;
    for (char *line = strtok_r(p, "\r\n", &save); line; line = strtok_r(NULL, "\r\n", &save)) {
        uint32_t mask = 0;
        const char *buttons;
        int subframe = 0;
        if (lsnes) {
            if (!strcmp(line, ".. 0 0")) continue;
            unsigned hi, lo;
            int offset = 0;
            subframe = line[0] == '.' && line[1] == '.';
            if ((line[0] != 'F' && !subframe) || (line[1] != '.' && line[1] != 'R') ||
                sscanf(line + 2, " %u %u|%n", &hi, &lo, &offset) != 2 || !offset) return 0;
            if (line[1] == 'R') {
                uint64_t delay = (uint64_t)hi * 10000 + lo;
                if (delay >= (1u << (32 - DP_MOVIE_RESET_DELAY_SHIFT))) return 0;
                mask = DP_MOVIE_RESET | (uint32_t)delay << DP_MOVIE_RESET_DELAY_SHIFT;
            } else if (hi || lo) return 0;
            buttons = line + 2 + offset;
            size_t blen = strlen(buttons);
            if (blen == 67) {
                /* legacy lsnes ygamepad16: four 16-character controller
                 * groups; player 1 is the first 12 columns of group 1 */
                for (unsigned g = 1; g < 4; g++) if (buttons[g * 17 - 1] != '|') return 0;
            } else if (blen != 12) return 0;
        } else {
            if (!strncmp(line, "LogKey:", 7)) {
                char *group = strstr(line + 7, "#P1 ");
                if (!group) return 0;
                group += 1;
                for (unsigned i = 0; i < 12; i++) {
                    if (strncmp(group, "P1 ", 3)) return 0;
                    group += 3;
                    char *end = strchr(group, '|');
                    if (!end) return 0;
                    unsigned k = 0;
                    while (k < 12 && (strlen(names[k]) != (size_t)(end - group) ||
                                       strncmp(names[k], group, (size_t)(end - group)))) k++;
                    if (k == 12 || (seen & (1u << k))) return 0;
                    seen |= 1u << k;
                    keys[i] = pads[k];
                    group = end + 1;
                }
                continue;
            }
            if (line[0] != '|') continue;
            if (seen != 0xfff) return 0;
            const char *group = line + 1;
            while (*group == '.') group++;
            if (*group != '|') return 0;
            buttons = group + 1;
            if (strlen(buttons) < 13 || buttons[12] != '|') return 0;
            for (const char *tail = buttons + 13; *tail; tail++)
                if (*tail != '.' && *tail != '|') return 0;
        }
        for (unsigned b = 0; b < 12; b++) if (buttons[b] != '.') mask |= lsnes ? pads[b] : keys[b];
        if (subframe) {
            if (!out->frames || mask != out->masks[out->frames - 1]) return 0;
            continue;
        }
        if (out->frames == cap) {
            cap = cap ? cap * 2 : 4096;
            uint32_t *next = realloc(out->masks, cap * sizeof *next);
            if (!next) return 0;
            out->masks = next;
        }
        out->masks[out->frames++] = mask;
    }
    return out->frames != 0;
}

int dp_movie_snes_load(const char *path, DpMovie *out, char *err, size_t errsz) {
    FILE *f = fopen(path, "rb");
    uint8_t *raw = NULL;
    size_t n = 0;
    if (f) {
        if (!fseek(f, 0, SEEK_END)) {
            long size = ftell(f);
            if (size > 0 && size <= 64 * 1024 * 1024 && !fseek(f, 0, SEEK_SET)) {
                raw = malloc((size_t)size);
                if (raw) n = fread(raw, 1, (size_t)size, f);
            }
        }
        fclose(f);
    }
    int ok = 0;
    const char *ext = strrchr(path, '.');
    if (n && ext && !strcasecmp(ext, ".smv")) ok = smv(raw, n, out);
    else if (n && ext && (!strcasecmp(ext, ".lsmv") || !strcasecmp(ext, ".bk2"))) {
        int lsnes = !strcasecmp(ext, ".lsmv");
        size_t len = 0;
        uint8_t *entry = dp_zip_read(raw, n, lsnes ? "input" : "Input Log.txt", &len, NULL);
        char *log = entry ? realloc(entry, len + 1) : NULL;
        if (log) {
            log[len] = 0;
            ok = text_movie(log, lsnes, out);
        }
        free(log ? (void *)log : entry);
    }
    free(raw);
    if (!ok) {
        dp_movie_free(out);
        if (err && errsz) snprintf(err, errsz, "unsupported or damaged SNES movie: %s", path);
    }
    return ok;
}
