#include "dpmovie.h"
#include "dpmachine.h"
#include "dpjson.h"
#include "dputil.h"
#include "zip.h"
#include "../platform/nes/tas.h"
#include "../platform/pce/tas.h"
#include "../platform/md/movie.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t dp_movie_nes_pad(uint8_t b) {   // NES pad: A B Select Start U D L R = bits 0..7
    uint32_t k = 0;
    if (b & 0x01) k |= DP_IN_B1; if (b & 0x02) k |= DP_IN_B2; if (b & 0x08) k |= DP_IN_START; if (b & 0x04) k |= DP_IN_SELECT;
    if (b & 0x10) k |= DP_IN_UP; if (b & 0x20) k |= DP_IN_DOWN; if (b & 0x40) k |= DP_IN_LEFT; if (b & 0x80) k |= DP_IN_RIGHT;
    return k;
}
uint32_t dp_movie_pce_pad(uint8_t b) {   // PCE pad: I II Select Run U R D L
    uint32_t k = 0;
    if (b & 0x01) k |= DP_IN_B1; if (b & 0x02) k |= DP_IN_B2; if (b & 0x08) k |= DP_IN_START; if (b & 0x04) k |= DP_IN_SELECT;
    if (b & 0x10) k |= DP_IN_UP; if (b & 0x40) k |= DP_IN_DOWN; if (b & 0x80) k |= DP_IN_LEFT; if (b & 0x20) k |= DP_IN_RIGHT;
    return k;
}
uint32_t dp_movie_md_pad(uint8_t b) {   // GMV / BK2: 0-3 directions, 16 A, 32 B, 64 C, 128 Start
    uint32_t k = b & 0x0F;
    if (b & 0x10) k |= DP_IN_B1;   // C12: A and C stay distinct buttons
    if (b & 0x20) k |= DP_IN_B2;
    if (b & 0x40) k |= DP_IN_C;
    if (b & 0x80) k |= DP_IN_START;
    return k;
}

static int convert(const uint8_t *src, uint32_t n, uint32_t (*fn)(uint8_t), DpMovie *out) {
    out->masks = malloc((n ? n : 1) * sizeof *out->masks);
    if (!out->masks) return 0;
    for (uint32_t f = 0; f < n; f++) out->masks[f] = fn(src[f]);
    out->frames = n;
    return 1;
}

// The Saturn core pad layout is shared, but BKM places X/Y/Z before A/B/C.
static int saturn_parse_input(FILE *f, int bk2, int port2, DpMovie *out, char *err, size_t errsz) {
    static const unsigned bits[2][13] = {
        { 0, 1, 2, 3, 7, 8, 9, 10, 4, 5, 6, 11, 12 },
        { 0, 1, 2, 3, 7, 4, 5, 6, 8, 9, 10, 11, 12 }
    };
    static const char log_key[] = "LogKey:#Power|Reset|Previous Disk|Next Disk|"
        "#P1 Up|P1 Down|P1 Left|P1 Right|P1 Start|P1 A|P1 B|P1 C|P1 X|P1 Y|P1 Z|P1 L|P1 R|"
        "#P2 Up|P2 Down|P2 Left|P2 Right|P2 Start|P2 A|P2 B|P2 C|P2 X|P2 Y|P2 Z|P2 L|P2 R|";
    const unsigned command_count = bk2 ? 4 : 1;
    const unsigned pad_start = command_count + 2;
    const unsigned end = pad_start + 27;
    const char *why = "out of memory";
    uint32_t cap = 4096, n = 0;
    uint32_t *m = malloc(cap * sizeof *m);
    int has_key = !bk2;
    char line[256];
    if (!m) goto fail;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (bk2 && !strncmp(line, "LogKey:", 7)) {
            why = "unsupported Saturn BK2 controller layout";
            if (strcmp(line, log_key)) goto fail;
            has_key = 1;
        }
        if (line[0] != '|') continue;
        why = "invalid Saturn input layout";
        if (!has_key || strlen(line) != end + 1 || line[pad_start - 1] != '|' ||
            line[pad_start + 13] != '|' || line[end] != '|') goto fail;
        why = "unsupported Saturn system command";
        if (strspn(line + 1, ". ") != command_count) goto fail;
        uint32_t mask = 0;
        for (unsigned p = 0; p < 2; p++)
            for (unsigned i = 0; i < 13; i++) {
                const char c = line[pad_start + p * 14 + i];
                if (c != '.' && c != ' ') mask |= 1u << (bits[bk2][i] + p * 16);
            }
        why = "input uses a disconnected Saturn controller";
        if (bk2 && !port2 && (mask >> 16)) goto fail;
        if (n == cap) {
            why = "out of memory";
            if (cap > UINT32_MAX / 2 / sizeof *m) goto fail;
            uint32_t *grown = realloc(m, (size_t)cap * 2 * sizeof *m);
            if (!grown) goto fail;
            m = grown;
            cap *= 2;
        }
        m[n++] = mask;
        if (!bk2 && (mask >> 16)) port2 = 1;
    }
    why = "cannot read Saturn movie inputs";
    if (ferror(f) || !n) goto fail;
    if (port2)
        for (uint32_t i = 0; i < n; i++) m[i] |= UINT32_C(0x80000000);
    out->masks = m;
    out->frames = n;
    return 1;

fail:
    if (err && errsz) snprintf(err, errsz, "%s at frame %u", why, n + 1);
    free(m);
    return 0;
}

static int saturn_movie_load(const char *path, DpMovie *out, char *err, size_t errsz) {
    size_t size;
    uint8_t *raw = du_read_file(path, &size);
    if (!raw) {
        if (err && errsz) snprintf(err, errsz, "cannot read %s", path);
        return 0;
    }
    const int bk2 = dp_zip_is(raw, size);
    int port2 = 0, ok = 0;
    uint8_t *input = raw;
    if (bk2) {
        size_t settings_size;
        uint8_t *settings = dp_zip_read(raw, size, "=SyncSettings.json", &settings_size, NULL);
        JVal *json = settings ? dpj_parse((const char *)settings) : NULL;
        const JVal *sync = dpj_get(json, "o");
        const double p2 = dpj_num(dpj_get(sync, "Port2"), -1);
        const JVal *tap1 = dpj_get(sync, "Port1Multitap");
        const JVal *tap2 = dpj_get(sync, "Port2Multitap");
        const int valid = dpj_num(dpj_get(sync, "Port1"), -1) == 1 && (p2 == 0 || p2 == 1) &&
            dpj_is(tap1, J_BOOL) && !tap1->boolean && dpj_is(tap2, J_BOOL) && !tap2->boolean;
        const char *initial_time = dpj_str(dpj_get(sync, "InitialTime"), "");
        const JVal *realtime = dpj_get(sync, "UseRealTime");
        const double language = dpj_num(dpj_get(sync, "Language"), -1);
        if (strlen(initial_time) == sizeof out->saturn_initial_time - 1 &&
            dpj_is(realtime, J_BOOL) && !realtime->boolean &&
            language >= 0 && language <= 5 && (unsigned)language == language) {
            memcpy(out->saturn_initial_time, initial_time, sizeof out->saturn_initial_time);
            out->saturn_language = (unsigned)language;
        }
        dpj_free(json);
        free(settings);
        if (!valid) {
            if (err && errsz) snprintf(err, errsz, "unsupported Saturn BK2 port configuration");
            free(raw);
            return 0;
        }
        port2 = p2 == 1;
        input = dp_zip_read(raw, size, "=Input Log.txt", &size, NULL);
        free(raw);
    }
    FILE *f = input && size ? fmemopen(input, size, "rb") : NULL;
    if (f) {
        ok = saturn_parse_input(f, bk2, port2, out, err, errsz);
        fclose(f);
    } else if (err && errsz) snprintf(err, errsz, "cannot open Saturn input log");
    free(input);
    return ok;
}

static int neogeo_movie_load(const char *path, DpMovie *out, char *err, size_t errsz)
{
    static const char key[] = "LogKey:Coin 1|Coin 2|Service 1|Service Mode|1 Player Start|2 Players Start|"
        "#P1 A|P1 B|P1 C|P1 D|P1 Down|P1 Left|P1 Right|P1 Up|"
        "#P2 A|P2 B|P2 C|P2 D|P2 Down|P2 Left|P2 Right|P2 Up|";
    static const uint32_t system[] = {DP_IN_Y, DP_IN_Z, DP_IN_MODE, 1u << 14,
                                     DP_IN_START, DP_IN_START << DP_IN_PORT2};
    static const uint32_t pad[] = {DP_IN_B1, DP_IN_B2, DP_IN_C, DP_IN_X,
                                   DP_IN_DOWN, DP_IN_LEFT, DP_IN_RIGHT, DP_IN_UP};
    size_t size, len;
    uint8_t *raw = du_read_file(path, &size);
    uint8_t *log = raw ? dp_zip_read(raw, size, "=Input Log.txt", &len, NULL) : NULL;
    size_t settings_len;
    uint8_t *settings = raw ? dp_zip_read(raw, size, "=SyncSettings.json", &settings_len, NULL) : NULL;
    free(raw);
    const char *why = "missing Neo Geo BK2 log or sync settings";
    uint32_t *masks = NULL, frames = 0;
    if (!log || !settings) goto fail;
    JVal *json = dpj_parse((const char *)settings);
    const JVal *sync = dpj_get(json, "o"), *rtc = dpj_get(sync, "RTCSettings");
    const JVal *realtime = dpj_get(rtc, "UseRealTime");
    const char *initial = dpj_str(dpj_get(rtc, "InitialTime"), "");
    const char *bios = dpj_str(dpj_get(dpj_get(sync, "DriverSettings"), "[tophuntr] bios"), "");
    int matches = dpj_is(realtime, J_BOOL) && !realtime->boolean &&
        !strcmp(initial, "2010-01-01T00:00:00") && !strcmp(bios, "us-v2");
    dpj_free(json);
    why = "expected the Top Hunter US MVS v2 BIOS and fixed RTC 2010-01-01";
    if (!matches) goto fail;
    why = "invalid Neo Geo BK2 controller layout";
    int keyed = 0;
    size_t capacity = len / 26;
    if (!capacity || capacity > UINT32_MAX || capacity > SIZE_MAX / sizeof *masks) goto fail;
    masks = malloc(capacity * sizeof *masks);
    if (!masks) { why = "out of memory"; goto fail; }
    for (size_t pos = 0; pos < len;) {
        const uint8_t *line = log + pos;
        size_t count = 0;
        while (pos + count < len && line[count] != '\n') ++count;
        pos += count + 1;
        if (count && line[count - 1] == '\r') --count;
        if (count >= 7 && !memcmp(line, "LogKey:", 7)) {
            if (count != sizeof key - 1 || memcmp(line, key, count)) goto fail;
            keyed = 1;
        } else if (count && line[0] == '|') {
            if (!keyed || count != 26 || line[7] != '|' || line[16] != '|' ||
                line[25] != '|' || frames >= capacity) goto fail;
            uint32_t bits = 0;
            for (unsigned i = 0; i < 6; ++i)
                if (line[i + 1] != '.' && line[i + 1] != ' ') bits |= system[i];
            for (unsigned p = 0; p < 2; ++p)
                for (unsigned i = 0; i < 8; ++i)
                    if (line[8 + p * 9 + i] != '.' && line[8 + p * 9 + i] != ' ')
                        bits |= pad[i] << (p * DP_IN_PORT2);
            masks[frames++] = bits;
        }
    }
    if (!frames) goto fail;
    free(log);
    free(settings);
    out->masks = masks;
    out->frames = frames;
    return 1;

fail:
    if (err && errsz) snprintf(err, errsz, "%s at frame %u", why, frames + 1);
    free(masks);
    free(log);
    free(settings);
    return 0;
}

int dp_movie_load(const char *plat, const char *path, DpMovie *out, char *err, size_t errsz) {
    memset(out, 0, sizeof *out);
    int ok = 0;
    if (!strcmp(plat, "snes")) return dp_movie_snes_load(path, out, err, errsz);
    if (!strcmp(plat, "neogeo")) return neogeo_movie_load(path, out, err, errsz);
    if (!strcmp(plat, "saturn")) return saturn_movie_load(path, out, err, errsz);
    if (!strcmp(plat, "nes")) {
        DpNesTas t; memset(&t, 0, sizeof t);
        if (dp_nes_tas_load(path, &t, err, errsz)) ok = convert(t.masks, t.frames, dp_movie_nes_pad, out);
        dp_nes_tas_free(&t);
    } else if (!strcmp(plat, "pce")) {
        DpPceTas t; memset(&t, 0, sizeof t);
        if (dp_pce_tas_load(path, &t, err, errsz)) ok = convert(t.pads, t.frames, dp_movie_pce_pad, out);
        dp_pce_tas_free(&t);
    } else if (!strcmp(plat, "md")) {
        DpMdMovie t; memset(&t, 0, sizeof t);
        if (dp_md_movie_load(path, &t, err, errsz)) {
            ok = convert(t.pads, t.frames, dp_movie_md_pad, out);
            // two-player movie: pad 2 rides in bits 16-23 of the mask, bit 31 = second pad plugged in
            if (ok && t.pads2) for (uint32_t f = 0; f < t.frames; f++) out->masks[f] |= (dp_movie_md_pad(t.pads2[f]) << DP_IN_PORT2) | 0x80000000u;
        }
        dp_md_movie_free(&t);
    } else if (err && errsz) { strncpy(err, "unknown platform", errsz - 1); err[errsz - 1] = 0; }
    return ok;
}

void dp_movie_free(DpMovie *m) { free(m->masks); free(m->sram); memset(m, 0, sizeof *m); }
