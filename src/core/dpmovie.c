#include "dpmovie.h"
#include "dpmachine.h"
#include "desync/json.h"
#include "dputil.h"
#include "zip.h"
#include "bizhawk.h"
#include "../explore/tas.h"
#include "../platform/nes/tas.h"
#include "../platform/pce/tas.h"
#include "../platform/md/movie.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

uint32_t dp_movie_gb_pad(uint8_t b) {
    return ((b & 0x40) ? DP_IN_UP : 0) |
           ((b & 0x80) ? DP_IN_DOWN : 0) |
           ((b & 0x20) ? DP_IN_LEFT : 0) |
           ((b & 0x10) ? DP_IN_RIGHT : 0) |
           ((b & 0x01) ? DP_IN_B1 : 0) |
           ((b & 0x02) ? DP_IN_B2 : 0) |
           ((b & 0x08) ? DP_IN_START : 0) |
           ((b & 0x04) ? DP_IN_SELECT : 0);
}

uint32_t dp_movie_nes_pad(uint8_t b) {   // NES pad: A B Select Start U D L R = bits 0..7
    uint32_t k = 0;
    if (b & 0x01) k |= DP_IN_B1;
    if (b & 0x02) k |= DP_IN_B2;
    if (b & 0x08) k |= DP_IN_START;
    if (b & 0x04) k |= DP_IN_SELECT;
    if (b & 0x10) k |= DP_IN_UP;
    if (b & 0x20) k |= DP_IN_DOWN;
    if (b & 0x40) k |= DP_IN_LEFT;
    if (b & 0x80) k |= DP_IN_RIGHT;
    return k;
}
uint32_t dp_movie_pce_pad(uint8_t b) {   // PCE pad: I II Select Run U R D L
    uint32_t k = 0;
    if (b & 0x01) k |= DP_IN_B1;
    if (b & 0x02) k |= DP_IN_B2;
    if (b & 0x08) k |= DP_IN_START;
    if (b & 0x04) k |= DP_IN_SELECT;
    if (b & 0x10) k |= DP_IN_UP;
    if (b & 0x40) k |= DP_IN_DOWN;
    if (b & 0x80) k |= DP_IN_LEFT;
    if (b & 0x20) k |= DP_IN_RIGHT;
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
static int saturn_parse_input(FILE *f, int bk2, int port2, int analog, DpMovie *out, char *err, size_t errsz) {
    static const unsigned bits[2][13] = {
        { 0, 1, 2, 3, 7, 8, 9, 10, 4, 5, 6, 11, 12 },
        { 0, 1, 2, 3, 7, 4, 5, 6, 8, 9, 10, 11, 12 }
    };
    static const char log_key[] = "LogKey:#Power|Reset|Previous Disk|Next Disk|"
        "#P1 Up|P1 Down|P1 Left|P1 Right|P1 Start|P1 A|P1 B|P1 C|P1 X|P1 Y|P1 Z|P1 L|P1 R|"
        "#P2 Up|P2 Down|P2 Left|P2 Right|P2 Start|P2 A|P2 B|P2 C|P2 X|P2 Y|P2 Z|P2 L|P2 R|";
    static const char analog_key[] = "LogKey:#Power|Reset|Previous Disk|Next Disk|"
        "#P1 Stick Horizontal|P1 Stick Vertical|P1 Left Shoulder|P1 Right Shoulder|"
        "P1 Up|P1 Down|P1 Left|P1 Right|P1 Start|P1 A|P1 B|P1 C|P1 X|P1 Y|P1 Z|"
        "#P2 Up|P2 Down|P2 Left|P2 Right|P2 Start|P2 A|P2 B|P2 C|P2 X|P2 Y|P2 Z|P2 L|P2 R|";
    DpSaturnPad *pads = NULL;
    unsigned shoulders = 0;
    const unsigned command_count = bk2 ? 4 : 1;
    const unsigned pad_start = command_count + 2;
    const unsigned buttons = analog ? 11 : 13;
    const char *why = "out of memory";
    uint32_t cap = 4096, n = 0;
    uint32_t *m = malloc(cap * sizeof *m);
    int has_key = !bk2;
    char line[512];
    if (analog && !(pads = malloc(cap * sizeof *pads))) goto fail;
    if (!m) goto fail;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (bk2 && !strncmp(line, "LogKey:", 7)) {
            why = "unsupported Saturn BK2 controller layout";
            if (strcmp(line, analog ? analog_key : log_key)) goto fail;
            has_key = 1;
        }
        if (line[0] != '|') continue;
        why = "invalid Saturn input layout";
        if (!has_key || strlen(line) < pad_start || line[pad_start - 1] != '|') goto fail;
        char *keys = line + pad_start;
        DpSaturnPad pad = {0};
        if (analog) {
            for (unsigned i = 0; i < 4; i++) {
                keys += strspn(keys, " ");
                size_t len = strspn(keys, "0123456789");
                if (!len || len > 3 || keys[len] != ',' || atoi(keys) > 255) goto fail;
                pad.axes[i] = (uint8_t)atoi(keys);
                keys += len + 1;
            }
            // Saturnus 2.2.1 passes BK2 shoulder bytes in log order to the R,L wire slots.
            for (unsigned i = 0; i < 2; i++) {
                unsigned bit = 1u << (12 - i);
                if (pad.axes[2 + i] >= 0x8e) shoulders |= bit;
                if (pad.axes[2 + i] <= 0x55) shoulders &= ~bit;
            }
        }
        if (strlen(keys) != buttons + 15 || keys[buttons] != '|' || keys[buttons + 14] != '|') goto fail;
        why = "unsupported Saturn system command";
        if (strspn(line + 1, ". ") != command_count) goto fail;
        uint32_t mask = 0;
        for (unsigned p = 0; p < 2; p++)
            for (unsigned i = 0; i < (p ? 13 : buttons); i++) {
                const char c = keys[p * (buttons + 1) + i];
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
            if (analog) {
                if (cap > UINT32_MAX / 2 / sizeof *pads) goto fail;
                DpSaturnPad *next = realloc(pads, (size_t)cap * 2 * sizeof *pads);
                if (!next) goto fail;
                pads = next;
            }
            cap *= 2;
        }
        if (analog) {
            pad.buttons = mask | shoulders | (port2 ? UINT32_C(0x80000000) : 0);
            pads[n] = pad;
            mask = 0x40000000u | n;
        }
        m[n++] = mask;
        if (!bk2 && (mask >> 16)) port2 = 1;
    }
    why = "cannot read Saturn movie inputs";
    if (ferror(f) || !n) goto fail;
    out->saturn_pads = pads;
    if (port2 && !analog)
        for (uint32_t i = 0; i < n; i++) m[i] |= UINT32_C(0x80000000);
    out->masks = m;
    out->frames = n;
    return 1;

fail:
    if (err && errsz) snprintf(err, errsz, "%s at frame %u", why, n + 1);
    free(pads);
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
    int port2 = 0, analog = 0, ok = 0;
    uint8_t *input = raw;
    if (bk2) {
        size_t settings_size;
        uint8_t *settings = dp_zip_read(raw, size, "=SyncSettings.json", &settings_size, NULL);
        JVal *json = settings ? dpj_parse((const char *)settings) : NULL;
        const JVal *sync = dpj_get(json, "o");
        const double p2 = dpj_num(dpj_get(sync, "Port2"), -1);
        const JVal *tap1 = dpj_get(sync, "Port1Multitap");
        const JVal *tap2 = dpj_get(sync, "Port2Multitap");
        analog = dpj_num(dpj_get(sync, "Port1"), -1) == 2;
        const int valid = (analog || dpj_num(dpj_get(sync, "Port1"), -1) == 1) && (p2 == 0 || p2 == 1) &&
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
        ok = saturn_parse_input(f, bk2, port2, analog, out, err, errsz);
        fclose(f);
    } else if (err && errsz) snprintf(err, errsz, "cannot open Saturn input log");
    free(input);
    return ok;
}

static uint32_t rtc_days_from_civil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153u * (m + (m > 2 ? -3u : 9u)) + 2u) / 5u + d - 1u;
    unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return (uint32_t)(era * 146097 + (int)doe - 719468);
}

int dp_rtc_parse(const char *s, uint32_t *out)
{
    if (!s || !*s) return 0;
    int Y, M, D, h = 0, mi = 0, se = 0;
    int got = sscanf(s, "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &mi, &se);
    if (got != 6) got = sscanf(s, "%d-%d-%d", &Y, &M, &D);
    if (got == 6 || got == 3) {
        if (M < 1 || M > 12 || D < 1 || D > 31 || h < 0 || h > 23 ||
            mi < 0 || mi > 59 || se < 0 || se > 60) return 0;
        *out = rtc_days_from_civil(Y, (unsigned)M, (unsigned)D) * 86400u +
               (uint32_t)h * 3600u + (uint32_t)mi * 60u + (uint32_t)se;
        return 1;
    }
    char *end;
    errno = 0;
    unsigned long v = strtoul(s, &end, 10);
    if (errno || *end || v > 0xfffffffful) return 0;
    *out = (uint32_t)v;
    return 1;
}

static int neogeo_movie_load(const char *path, DpMovie *out, char *err, size_t errsz)
{
    /* Field names of the Arcade Neo Geo controller set; any order, any count:
     * the LogKey defines the layout and '#' controller prefixes are ignored. */
    static const struct { const char *name; uint32_t bits; } fields[] = {
        {"Coin 1", DP_IN_Y}, {"Coin 2", DP_IN_Z}, {"Service 1", DP_IN_MODE},
        /* BizHawk's "Service Mode" is MAME's TEST port switch (IPT_SERVICE, $300000 bit 7), the pin the BIOS
         * samples to enter the hardware-test menu: Service 1 is only the service credit. */
        {"Service Mode", DP_IN_TEST},
        {"1 Player Start", DP_IN_START}, {"2 Players Start", DP_IN_START << DP_IN_PORT2},
        {"P1 A", DP_IN_B1}, {"P1 B", DP_IN_B2}, {"P1 C", DP_IN_C}, {"P1 D", DP_IN_X},
        {"P1 Down", DP_IN_DOWN}, {"P1 Left", DP_IN_LEFT}, {"P1 Right", DP_IN_RIGHT}, {"P1 Up", DP_IN_UP},
        {"P2 A", DP_IN_B1 << DP_IN_PORT2}, {"P2 B", DP_IN_B2 << DP_IN_PORT2},
        {"P2 C", DP_IN_C << DP_IN_PORT2}, {"P2 D", DP_IN_X << DP_IN_PORT2},
        {"P2 Down", DP_IN_DOWN << DP_IN_PORT2}, {"P2 Left", DP_IN_LEFT << DP_IN_PORT2},
        {"P2 Right", DP_IN_RIGHT << DP_IN_PORT2}, {"P2 Up", DP_IN_UP << DP_IN_PORT2}
    };
    size_t size, len;
    uint8_t *raw = du_read_file(path, &size);
    uint8_t *log = raw ? dp_zip_read(raw, size, "=Input Log.txt", &len, NULL) : NULL;
    size_t settings_len;
    uint8_t *settings = raw ? dp_zip_read(raw, size, "=SyncSettings.json", &settings_len, NULL) : NULL;
    free(raw);
    const char *why = "missing Neo Geo BK2 log or sync settings";
    uint32_t *masks = NULL, frames = 0;
    uint32_t *bits = NULL;   // declared before the first goto: fail frees it
    if (!log || !settings) goto fail;
    JVal *json = dpj_parse((const char *)settings);
    const JVal *sync = dpj_get(json, "o"), *rtc = dpj_get(sync, "RTCSettings");
    const JVal *realtime = dpj_get(rtc, "UseRealTime");
    const char *initial = dpj_str(dpj_get(rtc, "InitialTime"), "");
    /* The MAME core stores the BIOS choice under "[<driver>] bios"; movies
     * without one use the driver's default BIOS ("euro", MAME index 0). Other
     * DriverSettings (DSW overrides) are ignored: the default hardware state
     * matches them. */
    const JVal *drivers = dpj_get(sync, "DriverSettings");
    char bios[32] = "";
    if (dpj_is(drivers, J_OBJ))
        for (size_t i = 0; i < drivers->n; ++i) {
            const char *k = drivers->keys[i];
            size_t l = strlen(k);
            if (l > 6 && !strcmp(k + l - 6, "] bios"))
                snprintf(bios, sizeof bios, "%s", dpj_str(dpj_get(drivers, k), ""));
        }
    /* Freeze must be deterministic: UseRealTime=false.  The pinned date is
     * used as-is (any date, not just the 2010 reference); an absent date
     * falls back to 2010-01-01. */
    int fixed = dpj_is(realtime, J_BOOL) && !realtime->boolean;
    uint32_t rtc_epoch = 315619200u;
    int rtc_valid = 0;
    if (fixed && *initial) {
        if (!dp_rtc_parse(initial, &rtc_epoch)) {
            dpj_free(json);
            why = "invalid Neo Geo BK2 RTC InitialTime";
            goto fail;
        }
        rtc_valid = 1;
    }
    dpj_free(json);
    why = "the movie does not pin a deterministic RTC (UseRealTime must be false)";
    if (!fixed) goto fail;
    out->neogeo_rtc = rtc_epoch;
    out->neogeo_rtc_valid = (unsigned)rtc_valid;
    why = "invalid Neo Geo BK2 controller layout";
    size_t nfields = 0;
    for (size_t pos = 0; pos < len;) {
        const uint8_t *line = log + pos;
        size_t count = 0;
        while (pos + count < len && line[count] != '\n') ++count;
        pos += count + 1;
        if (count && line[count - 1] == '\r') --count;
        if (count > 7 && !memcmp(line, "LogKey:", 7)) {
            const char *key = (const char *)line + 7;
            size_t keylen = count - 7;
            nfields = 1;
            for (size_t i = 0; i < keylen; ++i) if (key[i] == '|') ++nfields;
            free(bits);
            bits = malloc(nfields * sizeof *bits);
            if (!bits) { why = "out of memory"; goto fail; }
            size_t start = 0;
            for (size_t f = 0; f < nfields; ++f) {
                size_t stop = start;
                while (stop < keylen && key[stop] != '|') ++stop;
                const char *name = key + start;
                size_t l = stop - start;
                if (l && *name == '#') { ++name; --l; }   /* sticky controller prefix */
                bits[f] = 0;
                for (size_t i = 0; i < sizeof fields / sizeof *fields; ++i)
                    if (l == strlen(fields[i].name) && !memcmp(name, fields[i].name, l))
                        bits[f] = fields[i].bits;
                start = stop + 1;
            }
        } else if (count && line[0] == '|') {
            if (!nfields || frames >= (size_t)(len / 26) + 1024) goto fail;
            /* one character per field between the '|' separators */
            const uint8_t *s = line + 1, *end = line + count;
            uint32_t value = 0;
            for (size_t f = 0; s < end && f < nfields; ++f) {
                while (s < end && (*s == '|' || *s == '\r')) ++s;
                if (s >= end) break;
                if (*s != '.' && *s != ' ') value |= bits[f];
                ++s;
            }
            if (s < end) goto fail;
            if (frames >= UINT32_MAX) goto fail;
            uint32_t *next = realloc(masks, (frames + 1) * sizeof *masks);
            if (!next) { why = "out of memory"; goto fail; }
            masks = next;
            masks[frames++] = value;
        }
    }
    free(bits);
    if (!frames) goto fail;
    /* BizHawk writes one Input Log line per movie frame; the line is applied
     * at the frame boundary (VBlank), which is where the Neo Geo machine now
     * advances its frame counter. masks[f] is used directly for frame f. */
    free(log);
    free(settings);
    snprintf(out->neogeo_bios, sizeof out->neogeo_bios, "%s", *bios ? bios : "euro");
    out->masks = masks;
    out->frames = frames;
    return 1;

fail:
    if (err && errsz) snprintf(err, errsz, "%s at frame %u", why, frames + 1);
    free(bits);
    free(masks);
    free(log);
    free(settings);
    return 0;
}

// Consoles whose BizHawk movies need nothing but a pad table: the first column name present gives the bit.
typedef struct { const char *name[3]; uint32_t bit; int optional; } PadColumn;
static const PadColumn ngp_pad[] = {
    { { "Up", "P1 Up" }, DP_IN_UP }, { { "Down", "P1 Down" }, DP_IN_DOWN },
    { { "Left", "P1 Left" }, DP_IN_LEFT }, { { "Right", "P1 Right" }, DP_IN_RIGHT },
    { { "A", "P1 A" }, DP_IN_B1 }, { { "B", "P1 B" }, DP_IN_B2 }, { { "Option", "P1 Option" }, DP_IN_START },
};
static const PadColumn ws_pad[] = {   // the standard WonderSwan pad: X1 left, X3 right, Y1 up, Y3 down
    { { "Y1", "P1 Y1", "Up" }, DP_IN_UP }, { { "Y3", "P1 Y3", "Down" }, DP_IN_DOWN },
    { { "X1", "P1 X1", "Left" }, DP_IN_LEFT }, { { "X3", "P1 X3", "Right" }, DP_IN_RIGHT },
    { { "A", "P1 A" }, DP_IN_B1 }, { { "B", "P1 B" }, DP_IN_B2 }, { { "Start", "P1 Start" }, DP_IN_START },
    // the other four directions, when the log names them (dp_ws_set_input's bits)
    { { "X2", "P1 X2" }, DP_IN_SELECT, 1 }, { { "X4", "P1 X4" }, DP_IN_Y, 1 },
    { { "Y2", "P1 Y2" }, DP_IN_X, 1 }, { { "Y4", "P1 Y4" }, DP_IN_Z, 1 },
    // BizHawk's second set, read instead of the first while the console is turned on its side, and the turn itself
    { { "P2 Y1" }, DP_IN_UP << DP_IN_PORT2, 1 }, { { "P2 Y3" }, DP_IN_DOWN << DP_IN_PORT2, 1 },
    { { "P2 X1" }, DP_IN_LEFT << DP_IN_PORT2, 1 }, { { "P2 X3" }, DP_IN_RIGHT << DP_IN_PORT2, 1 },
    { { "P2 A" }, DP_IN_B1 << DP_IN_PORT2, 1 }, { { "P2 B" }, DP_IN_B2 << DP_IN_PORT2, 1 },
    { { "P2 Start" }, DP_IN_START << DP_IN_PORT2, 1 }, { { "P2 X2" }, DP_IN_SELECT << DP_IN_PORT2, 1 },
    { { "P2 X4" }, DP_IN_Y << DP_IN_PORT2, 1 }, { { "P2 Y2" }, DP_IN_X << DP_IN_PORT2, 1 },
    { { "P2 Y4" }, DP_IN_Z << DP_IN_PORT2, 1 },
    { { "Rotate" }, DP_IN_MODE, 1 },
};

// A WonderSwan movie word carries both sets; each press of Rotate toggles which one the machine reads.
// A movie that never uses the second set nor Rotate keeps plain one-pad words.
static void ws_rotation(DpMovie *m) {
    uint32_t turned = 0, held = 0, used = 0;
    for (uint32_t f = 0; f < m->frames; f++) used |= m->masks[f];
    if (!(used & (DP_IN_MODE | 0x7FFF0000u))) return;
    for (uint32_t f = 0; f < m->frames; f++) {
        const uint32_t now = m->masks[f] & DP_IN_MODE;
        if (now && !held) turned ^= DP_IN_TEST;
        held = now;
        m->masks[f] |= DP_IN_BOTH_PADS | turned;
    }
}

static const PadColumn gba_pad[] = {
    { { "Up", "P1 Up" }, DP_IN_UP }, { { "Down", "P1 Down" }, DP_IN_DOWN },
    { { "Left", "P1 Left" }, DP_IN_LEFT }, { { "Right", "P1 Right" }, DP_IN_RIGHT },
    { { "A", "P1 A" }, DP_IN_B1 }, { { "B", "P1 B" }, DP_IN_B2 }, { { "Start", "P1 Start" }, DP_IN_START },
    { { "Select", "P1 Select" }, DP_IN_SELECT }, { { "L", "P1 L" }, DP_IN_C }, { { "R", "P1 R" }, DP_IN_X },
};

static int pad_movie_load(const PadColumn *pad, unsigned npad, const char *path, DpMovie *out, char *err, size_t errsz) {
    size_t n = 0;
    uint8_t *d = du_read_file(path, &n);
    DpBzMovie bz; memset(&bz, 0, sizeof bz);
    if (!d || !dp_bz_load(d, n, &bz, err, errsz)) {
        if (!d && err && errsz) snprintf(err, errsz, "cannot read %s", path);
        free(d);
        return 0;
    }
    int key[32], ok = 1;
    if (npad > 32) { dp_bz_free(&bz); free(d); return 0; }
    for (unsigned i = 0; i < npad && ok; i++) {
        key[i] = -1;
        for (unsigned k = 0; k < 3 && key[i] < 0 && pad[i].name[k]; k++) key[i] = dp_bz_find(&bz, pad[i].name[k]);
        if (key[i] < 0 && !pad[i].optional) {
            if (err && errsz) snprintf(err, errsz, "movie LogKey lacks the pad column %s", pad[i].name[0]);
            ok = 0;
        }
    }
    if (ok && !(out->masks = malloc((bz.nframes ? bz.nframes : 1) * sizeof *out->masks))) {
        if (err && errsz) snprintf(err, errsz, "cannot allocate movie inputs");
        ok = 0;
    }
    if (ok) {
        out->frames = bz.nframes;
        for (uint32_t f = 0; f < bz.nframes; f++) {
            uint32_t m = 0;
            for (unsigned i = 0; i < npad; i++) if (key[i] >= 0 && dp_bz_held(&bz, f, key[i])) m |= pad[i].bit;
            out->masks[f] = m;
        }
        // Nobody holds the same buttons from the first frame to the last: the columns were misread.
        uint32_t same = 0;
        while (same < out->frames && out->masks[same] == out->masks[0]) same++;
        if (out->frames >= 600 && out->masks[0] && same == out->frames) {
            if (err && errsz) snprintf(err, errsz, "the same buttons are held on all %u frames: unknown column layout", same);
            free(out->masks); memset(out, 0, sizeof *out);
            ok = 0;
        }
    }
    dp_bz_free(&bz);
    free(d);
    return ok;
}

// VBA-rr recording of a Game Boy Advance game: one 16-bit word per frame and controller, KEYINPUT order.
static int gba_vbm_load(const uint8_t *d, size_t n, DpMovie *out, char *err, size_t errsz) {
    static const uint32_t bit[10] = { DP_IN_B1, DP_IN_B2, DP_IN_SELECT, DP_IN_START, DP_IN_RIGHT, DP_IN_LEFT, DP_IN_UP, DP_IN_DOWN, DP_IN_X, DP_IN_C };
    const char *why = NULL;
    #define LE32(o) ((uint32_t)d[o] | (uint32_t)d[(o) + 1] << 8 | (uint32_t)d[(o) + 2] << 16 | (uint32_t)d[(o) + 3] << 24)
    size_t at = 0, step = 0, frames = 0;
    if (n < 0x40 || LE32(4) != 1) why = "invalid header or unsupported version";
    else if (!(d[0x16] & 1)) why = "not a Game Boy Advance recording";
    else if (d[0x14] & 3) why = "the recording starts from a savestate or a save file, not from power-on";
    else {
        for (int i = 0; i < 4; i++) step += (d[0x15] >> i & 1) * 2u;
        if (!step) step = 2;
        at = LE32(0x3C);
        if (at < 0x40 || at >= n) why = "no controller data";
        else {
            frames = (n - at) / step;
            if ((uint64_t)LE32(0x0C) > frames || frames > UINT32_MAX) why = "truncated controller data";
        }
    }
    if (!why && !(out->masks = malloc((frames ? frames : 1) * sizeof *out->masks))) why = "out of memory";
    if (why) { if (err && errsz) snprintf(err, errsz, "VBM: %s", why); return 0; }
    out->timeline_frames = LE32(0x0C);   // the recorder keeps extra input after the recorded length
    #undef LE32
    for (size_t f = 0; f < frames; f++) {
        const uint8_t *w = d + at + f * step;   // controller 1
        const unsigned keys = w[0] | (unsigned)w[1] << 8;
        uint32_t m = 0;
        for (unsigned i = 0; i < 10; i++) if (keys >> i & 1) m |= bit[i];
        out->masks[f] = m;
    }
    out->frames = (uint32_t)frames;
    return 1;
}

static int gba_movie_load(const char *path, DpMovie *out, char *err, size_t errsz) {
    size_t n = 0;
    uint8_t *d = du_read_file(path, &n);
    if (!d) { if (err && errsz) snprintf(err, errsz, "cannot read %s", path); return 0; }
    const int vbm = n >= 4 && !memcmp(d, "VBM\x1a", 4);
    const int ok = vbm ? gba_vbm_load(d, n, out, err, errsz) : 0;
    free(d);
    return vbm ? ok : pad_movie_load(gba_pad, sizeof gba_pad / sizeof *gba_pad, path, out, err, errsz);
}

// Two frames on which the movie holds different buttons must give the machine different input: when they do not, the
// loader lost a button (an unmapped column, a second pad, a console switch).  Judged on the masks alone, so it covers
// every console's loader without knowing its layout.
typedef struct { uint32_t mask, pad, count; const uint64_t *bits; unsigned words; } LostRow;
static int lost_compare(const void *a, const void *b) {
    const LostRow *x = a, *y = b;
    if (x->mask != y->mask) return x->mask < y->mask ? -1 : 1;
    if (x->pad != y->pad) return x->pad < y->pad ? -1 : 1;
    for (unsigned w = 0; w < x->words; w++) if (x->bits[w] != y->bits[w]) return x->bits[w] < y->bits[w] ? -1 : 1;
    return 0;
}

static void movie_lost_inputs(const char *path, DpMovie *out) {
    size_t n = 0;
    uint8_t *d = du_read_file(path, &n);
    DpBzMovie bz; memset(&bz, 0, sizeof bz);
    char err[128];
    if (!d || !dp_bz_load(d, n, &bz, err, sizeof err)) { free(d); return; }   // not a BizHawk movie
    LostRow *row = NULL;
    uint64_t *lost = NULL;
    // only a log that has one line per mask can be compared frame by frame
    if (out->masks && bz.words && bz.nframes == out->frames && (row = malloc((size_t)bz.nframes * sizeof *row + 1)) &&
        (lost = calloc(bz.words, sizeof *lost))) {
        for (uint32_t f = 0; f < bz.nframes; f++)
            row[f] = (LostRow){out->masks[f], out->saturn_pads ? out->saturn_pads[f].buttons : 0, 1,
                               bz.bits + (size_t)f * bz.words, bz.words};
        qsort(row, bz.nframes, sizeof *row, lost_compare);
        for (uint32_t at = 0, end; at < bz.nframes; at = end) {
            // among the frames that give one machine input, the most frequent button set is the one it stands for
            uint32_t best = at, best_count = 0;
            for (end = at; end < bz.nframes && row[end].mask == row[at].mask && row[end].pad == row[at].pad;) {
                uint32_t next = end + 1;
                while (next < bz.nframes && !lost_compare(&row[end], &row[next])) next++;
                if (next - end > best_count) { best = end; best_count = next - end; }
                end = next;
            }
            for (uint32_t i = at; i < end; i++) {
                uint64_t differs = 0;
                for (unsigned w = 0; w < bz.words; w++) {
                    const uint64_t x = row[i].bits[w] ^ row[best].bits[w];
                    lost[w] |= x;
                    differs |= x;
                }
                if (differs) out->lost_frames++;
            }
        }
        size_t used = 0;
        for (unsigned k = 0; k < bz.nkeys && out->lost_frames; k++) {
            const DpBzKey *key = &bz.keys[k];
            if (key->axis || !(lost[key->slot / 64] >> (key->slot % 64) & 1)) continue;
            const int w = snprintf(out->lost_names + used, sizeof out->lost_names - used, "%s%s", used ? ", " : "", key->name);
            if (w < 0 || (size_t)w >= sizeof out->lost_names - used) break;
            used += (size_t)w;
        }
    }
    free(row);
    free(lost);
    dp_bz_free(&bz);
    free(d);
}

static int movie_load(const char *plat, const char *path, DpMovie *out, char *err, size_t errsz);

int dp_movie_load(const char *plat, const char *path, DpMovie *out, char *err, size_t errsz) {
    memset(out, 0, sizeof *out);
    if (!movie_load(plat, path, out, err, errsz)) return 0;
    if (!strcmp(plat, "ws")) ws_rotation(out);
    movie_lost_inputs(path, out);
    if (out->lost_frames)
        fprintf(stderr, "deepeel: WARNING: movie inputs not replayed on %u frames (columns %s): this replay is desynchronized\n",
                out->lost_frames, out->lost_names);
    return 1;
}

static int movie_load(const char *plat, const char *path, DpMovie *out, char *err, size_t errsz) {
    int ok = 0;
    if (!strcmp(plat, "snes")) return dp_movie_snes_load(path, out, err, errsz);
    if (!strcmp(plat, "ngp")) return pad_movie_load(ngp_pad, sizeof ngp_pad / sizeof *ngp_pad, path, out, err, errsz);
    if (!strcmp(plat, "ws")) return pad_movie_load(ws_pad, sizeof ws_pad / sizeof *ws_pad, path, out, err, errsz);
    if (!strcmp(plat, "gba")) return gba_movie_load(path, out, err, errsz);
    if (!strcmp(plat, "neogeo")) return neogeo_movie_load(path, out, err, errsz);
    if (!strcmp(plat, "saturn")) return saturn_movie_load(path, out, err, errsz);
    if (!strcmp(plat, "gb") || !strcmp(plat, "gbc")) {
        DpTas t;
        if (!dp_tas_load(path, &t, err, errsz)) return 0;
        ok = convert(t.masks, t.frames, dp_movie_gb_pad, out);
        if (ok) out->timeline_frames = t.timeline_frames;
        else if (err && errsz) snprintf(err, errsz, "cannot allocate movie inputs");
        dp_tas_free(&t);
    } else if (!strcmp(plat, "nes")) {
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

void dp_movie_free(DpMovie *m) { free(m->masks); free(m->saturn_pads); free(m->sram); memset(m, 0, sizeof *m); }
