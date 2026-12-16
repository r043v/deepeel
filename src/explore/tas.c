/* tas.c: TAS movie loading.  See tas.h.  Every format reduces to one mask
 * byte per frame; button names and bit orders of each format are mapped to
 * the deepeel joypad layout at load time. */
#define _GNU_SOURCE
#include "tas.h"
#include "../core/sha1.h"
#include "../core/zip.h"
#include "../core/bizhawk.h"

#include <sys/stat.h>
#include <dirent.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DP_TAS_MAX_FRAMES (64u * 1024 * 1024) // 64 M frames: 64 MiB of masks

static int emit(DpTas *out, uint8_t mask, char *err, size_t errsz) {
    if (out->frames >= DP_TAS_MAX_FRAMES) {
        snprintf(err, errsz, "movie too long");
        return 0;
    }
    if (out->frames % 65536 == 0) {
        uint8_t *p = realloc(out->masks, out->frames + 65536);
        if (!p) {
            snprintf(err, errsz, "out of memory");
            return 0;
        }
        out->masks = p;
    }
    out->masks[out->frames++] = mask;
    return 1;
}

#ifndef DP_FIRMWARE_DIR
#define DP_FIRMWARE_DIR "../m0boy/roms"
#endif

// --- shared button-name mapping (bk2 log keys and mnemonic strings) ---------
static uint8_t btn_mask(const char *n) {
    if (!strcmp(n, "a") || !strcmp(n, "b")) {
        // single-letter name: ambiguous in text ("A" the button); the caller
        // passes lowercase names only for full words, letters come positionally
    }
    if (!strcmp(n, "up") || !strcmp(n, "u")) return 0x40;
    if (!strcmp(n, "down") || !strcmp(n, "d")) return 0x80;
    if (!strcmp(n, "left") || !strcmp(n, "l")) return 0x20;
    if (!strcmp(n, "right") || !strcmp(n, "r")) return 0x10;
    if (!strcmp(n, "start") || !strcmp(n, "s") || !strcmp(n, "st")) return 0x08;
    if (!strcmp(n, "select") || !strcmp(n, "se")) return 0x04;
    if (!strcmp(n, "b")) return 0x02;
    if (!strcmp(n, "a")) return 0x01;
    return 0; // Power, L/R shoulders, motion sensors: ignored on GB
}

// --- bk2 / plain input log ---------------------------------------------------
static int log_parse_positional(const uint8_t *d, size_t n, DpTas *out, char *err, size_t errsz) {
    const char *p = (const char *)d, *end = (const char *)d + n;
    uint8_t key_mask[64];
    int power_key = -1;
    int nkey = 0;
    int in_input = 0, any_frame = 0;
    char line[4096];
    while (p < end) {
        size_t len = 0;
        while (p + len < end && p[len] != '\n' && len < sizeof line - 1) len++;
        memcpy(line, p, len);
        line[len] = 0;
        p += len + (p + len < end ? 1 : 0);
        // strip CR
        size_t ll = strlen(line);
        if (ll && line[ll - 1] == '\r') line[ll - 1] = 0;
        if (!strncmp(line, "[Input]", 7)) {
            in_input = 1;
            continue;
        }
        if (!strncmp(line, "[/Input]", 8)) {
            in_input = 0;
            continue;
        }
        if (!strncmp(line, "LogKey:", 7)) {
            nkey = 0;
            power_key = -1;
            // one key per '|' field ("#P1 Up|P1 Down|..."): a field may hold a space ("P1 Up"), so only
            // '|' separates; the controller prefix is dropped, the button name is what remains
            char *tok = strtok(line + 7, "|");
            while (tok && nkey < 64) {
                while (*tok == '#' || *tok == ' ' || *tok == '\t') tok++;
                if ((tok[0] == 'P' || tok[0] == 'p') && isdigit((unsigned char)tok[1]) && tok[2] == ' ') tok += 3;
                for (char *c = tok; *c; c++) *c = (char)tolower((unsigned char)*c);
                if (!strcmp(tok, "power")) power_key = nkey;
                key_mask[nkey++] = btn_mask(tok);
                tok = strtok(NULL, "|");
            }
            continue;
        }
        if (line[0] != '|') continue;
        // a frame line: pipe-separated segments.  Within a segment, one
        // character per button of the LogKey in order (a bk2 frame is
        // typically "|.........|", all buttons of one controller in a single
        // segment); '.' = released, anything else = pressed
        char fl[4096];
        snprintf(fl, sizeof fl, "%s", line + 1);
        uint8_t mask = 0;
        int idx = 0, seen = 0;
        for (char *c = fl; *c; c++) {
            if (*c == '|') { // next controller: restart the LogKey
                idx = 0;
                continue;
            }
            if (*c == '\n' || *c == '\r') break;
            if (nkey && idx < nkey) {
                if (*c != '.') {
                    mask |= key_mask[idx];
                    if (idx == power_key) out->has_power_event = 1;
                }
                idx++;
            } else {
                // no LogKey: classic GB mnemonic order R L U D B A Select Start
                static const uint8_t pos[8] = {0x10, 0x20, 0x40, 0x80, 0x02, 0x01, 0x04, 0x08};
                if (*c != '.') mask |= idx < 8 ? pos[idx] : 0;
                idx++;
            }
            seen = 1;
        }
        if (!seen) continue;
        if (!emit(out, mask, err, errsz)) return 0;
        any_frame = 1;
        (void)in_input;
    }
    if (!any_frame) {
        snprintf(err, errsz, "no input frames found");
        return 0;
    }
    return 1;
}

// LogKey movies go through the shared BizHawk reader (src/core/bizhawk.c); the controller prefix is dropped
// and the button name mapped by btn_mask.  Logs without a LogKey keep the positional grammar above.
static int log_parse(const uint8_t *d, size_t n, DpTas *out, char *err, size_t errsz) {
    if (!memmem(d, n, "LogKey:", 7)) return log_parse_positional(d, n, out, err, errsz);
    DpBzMovie m;
    if (!dp_bz_load(d, n, &m, err, errsz)) return 0;
    uint8_t km[512];
    unsigned nk = m.nkeys < 512 ? m.nkeys : 512;
    for (unsigned i = 0; i < nk; i++) {
        char low[DP_BZ_NAME];
        const char *t = m.keys[i].name;
        if ((t[0] == 'P' || t[0] == 'p') && isdigit((unsigned char)t[1]) && t[2] == ' ') t += 3;
        size_t k = 0;
        for (; *t && k + 1 < sizeof low; t++) low[k++] = (char)tolower((unsigned char)*t);
        low[k] = 0;
        km[i] = m.keys[i].axis ? 0 : btn_mask(low);
    }
    int ok = 1;
    for (uint32_t f = 0; f < m.nframes && ok; f++) {
        uint8_t mask = 0;
        for (unsigned i = 0; i < nk; i++) if (km[i] && dp_bz_held(&m, f, (int)i)) mask |= km[i];
        ok = emit(out, mask, err, errsz);
    }
    dp_bz_free(&m);
    return ok;
}

// --- VBM ---------------------------------------------------------------------
// VBM button bits match the deepeel layout exactly
// (A=1 B=2 Select=4 Start=8 Right=16 Left=32 Up=64 Down=128).

static uint32_t vbm_u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static int vbm_parse(const uint8_t *d, size_t n, DpTas *out, char *err, size_t errsz) {
    if (n >= 4 && !memcmp(d, "VBM\x1a", 4)) {
        if (n < 0x40 || vbm_u32(d + 4) != 1) {
            snprintf(err, errsz, "VBM: invalid header or unsupported version");
            return 0;
        }
        if (d[0x16] & 0x05) {
            snprintf(err, errsz, "VBM: Game Boy Advance and Super Game Boy recordings are unsupported");
            return 0;
        }
        uint8_t start_flags = d[0x14];
        uint8_t ctl = d[0x15] & 0x0F;
        if (!ctl) ctl = 1;
        uint32_t offset = vbm_u32(d + 0x3C);
        if (offset < 0x40 || offset >= n) {
            snprintf(err, errsz, "VBM: no controller data");
            return 0;
        }
        out->is_cgb = (d[0x16] & 0x02) != 0;
        out->anchored = (start_flags & 0x03) != 0;
        out->recorder = DP_TAS_REC_VBA; // binary VBM: VBA-rr / VBA-M
        out->recorder_rev = d[0x30];
        out->echo_old = !(d[0x17] & 0x40);
        // $30 minor version, $31 ROM header checksum, $32-$33 global checksum
        out->has_cksum = 1;
        out->hdr_ck = d[0x31];
        out->global_ck = (uint16_t)(d[0x32] | d[0x33] << 8);
        int nctl = 0;
        for (int i = 0; i < 4; i++)
            if (ctl & (1 << i)) nctl++;
        size_t fsize = (size_t)nctl * 2;
        uint32_t recorded = vbm_u32(d + 0x0C);
        // VBA stores length minus one for compatibility. Keep its extra
        // input for replay, and use the recorded length for TASVideos lookup.
        size_t nframes = (n - offset) / fsize;
        if ((uint64_t)recorded + 1 > nframes) {
            snprintf(err, errsz, "VBM: truncated controller data");
            return 0;
        }
        out->timeline_frames = recorded;
        for (size_t f = 0; f < nframes; f++) {
            const uint8_t *fr = d + offset + f * fsize;
            if (!emit(out, fr[0], err, errsz)) return 0; // controller 1
        }
        return out->frames > 0;
    }
    // text header: "VBM_MOVIE v1\r\n...\r\n\r\n" then 4-byte frames
    if (n > 12 && !memcmp(d, "VBM_MOVIE", 9)) {
        const uint8_t *p = memmem(d, n, "\r\n\r\n", 4);
        if (!p) p = memmem(d, n, "\n\n", 2);
        if (!p) {
            snprintf(err, errsz, "VBM: text header without frame data");
            return 0;
        }
        p += (p[0] == '\r' && p[1] == '\n' && p[2] == '\r') ? 4 : 2;
        size_t avail = n - (size_t)(p - d);
        out->anchored = 1; // text v1 starts from SRAM or savestate; best-effort
        out->recorder = DP_TAS_REC_VBA; // text header: an early VBA recorder
        out->recorder_rev = 0;
        for (size_t off = 0; off + 4 <= avail; off += 4) {
            uint8_t ctl = p[off + 1];
            if (ctl > 1) continue; // controllers 2..4: skip the frame slot
            if (!emit(out, p[off], err, errsz)) return 0;
        }
        return out->frames > 0;
    }
    return 0;
}

// --- BizHawk header: "SHA1 <40 hex>", "GameName <name>" -------------------------
static int hexv(int c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static void bk2_header(const uint8_t *h, size_t n, DpTas *out) {
    size_t i = 0;
    int dmg_boot = 0, gbhawk = 0;
    while (i < n) {
        size_t j = i;
        while (j < n && h[j] != '\n') j++;
        const char *l = (const char *)h + i;
        size_t len = j - i;
        if (len && l[len - 1] == '\r') len--;
        if (len >= 45 && !strncmp(l, "SHA1 ", 5)) {
            int ok = 1;
            for (int k = 0; k < 20 && ok; k++) {
                int a = hexv(l[5 + 2 * k]), b = hexv(l[6 + 2 * k]);
                if (a < 0 || b < 0) ok = 0;
                else out->sha1[k] = (uint8_t)(a << 4 | b);
            }
            out->has_sha1 = ok;
        } else if (len == 59 && !strncmp(l, "GBC_Firmware_World ", 19)) {
            out->has_cgb_bios_hash = 1;
            for (int k = 0; k < 20; k++) {
                int a = hexv(l[19 + 2 * k]), b = hexv(l[20 + 2 * k]);
                if (a < 0 || b < 0) { out->has_cgb_bios_hash = 0; break; }
                out->cgb_bios_hash[k] = (uint8_t)(a << 4 | b);
            }
        } else if (len == 11 && !strncmp(l, "IsCGBMode 1", 11)) {
            out->is_cgb = 1;
        } else if (len > 40 && !strncmp(l, "GB_Firmware", 11) &&
                   memmem(l, len, "4ED31EC6B0B175BB109C0EB5FD3D193DA823339F", 40)) {
            // the original DMG boot ROM: the movie starts at power-on and the
            // cartridge's code only begins at $0100 once it has run
            dmg_boot = 1;
        } else if (len == 24 && !memcmp(l, "emuVersion Version 2.3.0", 24)) {
            out->bizhawk_23 = 1;
        } else if (len >= 12 && !strncmp(l, "Core Gambatte", 13)) {
            out->gambatte = 1;
        } else if (len >= 11 && !strncmp(l, "Core GBHawk", 11)) {
            gbhawk = 1;
            out->gbhawk = 1;
        } else if (len > 9 && !strncmp(l, "GameName ", 9)) {
            size_t g = len - 9 < sizeof out->game - 1 ? len - 9 : sizeof out->game - 1;
            memcpy(out->game, l + 9, g);
            out->game[g] = 0;
        }
        i = j + 1;
    }
    // The original DMG boot offset is shared by the Gambatte and GBHawk
    // replay profiles. Other cores and boot ROMs keep frame-0 alignment.
    if (dmg_boot && (out->gambatte || gbhawk)) out->boot_frames = DP_TAS_GAMBATTE_DMG_BOOT_FRAMES;
}

int dp_tas_rom_match(const DpTas *t, const uint8_t *rom, size_t rom_size, char *why, size_t whysz) {
    if (t->has_sha1) {
        uint8_t h[20];
        dp_sha1(rom, rom_size, h);
        int ok = !memcmp(h, t->sha1, 20);
        char a[41], b[41];
        for (int k = 0; k < 20; k++) {
            snprintf(a + 2 * k, 3, "%02x", t->sha1[k]);
            snprintf(b + 2 * k, 3, "%02x", h[k]);
        }
        snprintf(why, whysz, "movie SHA-1 %s%s%s%s, ROM SHA-1 %s", a, t->game[0] ? " (" : "",
                 t->game[0] ? t->game : "", t->game[0] ? ")" : "", b);
        return ok;
    }
    if (t->has_cksum && rom_size >= 0x150) {
        uint8_t hc = rom[0x14D];
        uint16_t gc = (uint16_t)(rom[0x14E] << 8 | rom[0x14F]);
        int ok = hc == t->hdr_ck && gc == t->global_ck;
        snprintf(why, whysz, "movie checksums %02x/%04x, ROM %02x/%04x", t->hdr_ck, t->global_ck, hc, gc);
        return ok;
    }
    snprintf(why, whysz, "movie records no ROM identity");
    return -1;
}

// --- dispatch ------------------------------------------------------------------
static int tas_load_buf(uint8_t *d, size_t n, DpTas *out, char *err, size_t errsz, int depth);

// one zip layer: header entry for the savestate flag, log entry for input;
// a zip without a log entry (a site download wrapping the .bk2) recurses on
// its first entry
static int tas_load_zip(uint8_t *d, size_t n, DpTas *out, char *err, size_t errsz, int depth) {
    size_t hn = 0;
    uint8_t *hdr = dp_zip_read(d, n, "header", &hn, NULL);
    if (hdr) {
        if (strcasestr((const char *)hdr, "startsfromsavestate true") ||
            strcasestr((const char *)hdr, "startsfromsaveram true")) out->anchored = 1;
        bk2_header(hdr, hn, out);
        free(hdr);
    }
    out->recorder = DP_TAS_REC_BIZHAWK;
    if (out->anchored) {   /* the Core.bin savestate (zstd) the inputs apply to */
        out->state = dp_zip_read(d, n, "core.bin", &out->state_n, NULL);
        if (!out->state) out->anchored = 0;
    }
    size_t sn = 0;
    uint8_t *sync = dp_zip_read(d, n, "syncsettings", &sn, NULL);
    if (sync) {
        char *z = malloc(sn + 1);
        if (z) {
            memcpy(z, sync, sn);
            z[sn] = 0;
            if (strstr(z, "\"EqualLengthFrames\":true")) out->equal_frames = 1;
            if (strstr(z, "\"GBACGB\":true")) out->gba_cgb = 1;
            const char *rt = strstr(z, "\"RTCDivisorOffset\":");
            if (rt) out->rtc_div_offset = atoi(rt + 19);
            free(z);
        }
        free(sync);
    }
    size_t ln = 0;
    uint8_t *log = dp_zip_read(d, n, "input log", &ln, NULL);
    if (!log) log = dp_zip_read(d, n, "log", &ln, NULL);
    if (!log) log = dp_zip_read(d, n, ".txt", &ln, NULL);
    if (log) {
        int ok = tas_load_buf(log, ln, out, err, errsz, depth + 1);
        free(log);
        return ok;
    }
    size_t an = 0;
    char name[128];
    uint8_t *any = dp_zip_read(d, n, NULL, &an, name);
    if (!any) {
        snprintf(err, errsz, "zip: no readable entry");
        return 0;
    }
    int ok = tas_load_buf(any, an, out, err, errsz, depth + 1);
    free(any);
    return ok;
}

static int tas_load_buf(uint8_t *d, size_t n, DpTas *out, char *err, size_t errsz, int depth) {
    if (depth > 3) {
        snprintf(err, errsz, "too many nested containers");
        return 0;
    }
    if (dp_zip_is(d, n)) return tas_load_zip(d, n, out, err, errsz, depth);
    if ((n >= 4 && !memcmp(d, "VBM\x1a", 4)) || (n > 12 && !memcmp(d, "VBM_MOVIE", 9)))
        return vbm_parse(d, n, out, err, errsz);
    if (memchr(d, '|', n < 4096 ? n : 4096)) return log_parse(d, n, out, err, errsz);
    snprintf(err, errsz, "unknown movie format");
    return 0;
}

int dp_tas_load(const char *path, DpTas *out, char *err, size_t errsz) {
    memset(out, 0, sizeof *out);
    err[0] = 0;
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(err, errsz, "cannot read %s", path);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > (1 << 30)) {
        fclose(f);
        snprintf(err, errsz, "%s: empty or too large", path);
        return 0;
    }
    uint8_t *d = malloc((size_t)sz);
    if (!d || fread(d, 1, (size_t)sz, f) != (size_t)sz) {
        free(d);
        fclose(f);
        snprintf(err, errsz, "cannot read %s", path);
        return 0;
    }
    fclose(f);
    snprintf(out->source, sizeof out->source, "%s", path);
    int ok = tas_load_buf(d, (size_t)sz, out, err, errsz, 0);
    free(d);
    if (!ok) { dp_tas_free(out); return 0; }
    if (!out->timeline_frames) out->timeline_frames = out->frames;
    if (out->boot_frames > 0 && out->masks && out->frames > (uint32_t)out->boot_frames) {
        // the frames the boot ROM spent are not the cartridge's: drop their
        // (idle) input so frame 0 is the one that holds $0100
        memmove(out->masks, out->masks + out->boot_frames, (out->frames - (uint32_t)out->boot_frames) * sizeof *out->masks);
        out->frames -= (uint32_t)out->boot_frames;
    } else out->boot_frames = 0;
    return ok;
}

int dp_tas_load_cgb_bios(DpTas *t, const char *path, char *err, size_t errsz) {
    if (!t->frames || !t->gambatte || !t->is_cgb || !t->has_cgb_bios_hash ||
        t->anchored || t->has_power_event || t->equal_frames) {
        snprintf(err, errsz, "CGB BIOS replay requires a power-on Gambatte BK2 with VBlank-driven frames");
        return 0;
    }
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(err, errsz, "cannot read CGB BIOS %s", path);
        return 0;
    }
    size_t n = fread(t->cgb_bios, 1, sizeof t->cgb_bios, f);
    int extra = fgetc(f), failed = ferror(f);
    fclose(f);
    if (n != sizeof t->cgb_bios || extra != EOF || failed) {
        snprintf(err, errsz, "expected a 2304-byte CGB BIOS");
        return 0;
    }
    uint8_t hash[20];
    dp_sha1(t->cgb_bios, sizeof t->cgb_bios, hash);
    if (memcmp(hash, t->cgb_bios_hash, sizeof hash)) {
        snprintf(err, errsz, "CGB BIOS SHA-1 differs from GBC_Firmware_World in the BK2");
        return 0;
    }
    /* BizHawk 2.3 Gambatte changes BIOS reads in GBA compatibility mode.
     * Verify the original firmware first; the override is not part of its hash. */
    if (t->gba_cgb) {
        static const uint8_t delta[13] = { 0xff, 0, 0xcd, 3, 0x35, 0xaa, 0x31, 0x90, 0x94, 0, 0, 0, 0 };
        for (unsigned i = 0; i < sizeof delta; ++i)
            t->cgb_bios[0xf3 + i] += delta[i];
    }
    t->cgb_bios_loaded = 1;
    return 1;
}

// the boot ROM the movie names (SHA-1) among the 2304-byte files under dir
static int find_cgb_bios(DpTas *t, const char *dir, int depth, char *out, size_t outsz) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    int found = 0;
    for (struct dirent *e; !found && (e = readdir(d));) {
        if (e->d_name[0] == '.') continue;
        char p[4096], err[96];
        if ((size_t)snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= sizeof p) continue;
        struct stat sb;
        if (lstat(p, &sb)) continue;
        if (S_ISDIR(sb.st_mode)) found = depth > 0 && find_cgb_bios(t, p, depth - 1, out, outsz);
        else if (S_ISREG(sb.st_mode) && sb.st_size == (off_t)sizeof t->cgb_bios && dp_tas_load_cgb_bios(t, p, err, sizeof err)) {
            snprintf(out, outsz, "%s", p);
            found = 1;
        }
    }
    closedir(d);
    return found;
}

int dp_tas_needs_cgb_bios(const DpTas *t) {
    return t->frames && t->gambatte && t->is_cgb && t->has_cgb_bios_hash;
}

int dp_tas_find_cgb_bios(DpTas *t, const char *rom_path, char *out, size_t outsz) {
    char dir[4096];
    const char *home = getenv("HOME"), *slash = strrchr(rom_path, '/'), *src = strrchr(t->source, '/');
    // next to the ROM, next to the movie, the user's deepeel directories, the m0boy checkout
    snprintf(dir, sizeof dir, "%.*s", slash ? (int)(slash - rom_path) : 1, slash ? rom_path : ".");
    if (find_cgb_bios(t, dir, 0, out, outsz)) return 1;
    if (src) {
        snprintf(dir, sizeof dir, "%.*s", (int)(src - t->source), t->source);
        if (find_cgb_bios(t, dir, 0, out, outsz)) return 1;
    }
    if (home) {
        snprintf(dir, sizeof dir, "%s/.config/deepeel", home);
        if (find_cgb_bios(t, dir, 2, out, outsz)) return 1;
        snprintf(dir, sizeof dir, "%s/.local/share/deepeel", home);
        if (find_cgb_bios(t, dir, 2, out, outsz)) return 1;
    }
#ifdef _WIN32
    char exe[4096];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) return 0;
    exe[n] = 0;
    char *exe_slash = strrchr(exe, '/');
    if (!exe_slash) return 0;
    *exe_slash = 0;
    snprintf(dir, sizeof dir, "%s/roms", exe);
    return find_cgb_bios(t, dir, 2, out, outsz);
#else
    return find_cgb_bios(t, DP_FIRMWARE_DIR, 2, out, outsz);
#endif
}

// The one console left where a BIOS file is mandatory: a Gambatte CGB movie runs through the boot ROM.  An HLE of
// that boot belongs here: set the post-boot state instead of loading the file, and drop the frames the real boot
// takes with dp_tas_skip_boot (core/tasopen.h), as the Saturn HLE does.
int dp_tas_gb_boot(DpTas *t, const char *rom_path, int cgb_cart, int cgb_build, char *err, size_t errsz) {
    const char *bios = getenv("DEEPEEL_TAS_CGB_BIOS");
    if (bios && *bios) {
        if (!cgb_cart || !cgb_build) { snprintf(err, errsz, "CGB BIOS requires a CGB cartridge and a DP_GBL_CGB build"); return 0; }
        if (!dp_tas_load_cgb_bios(t, bios, err, errsz) || !t->cgb_bios_loaded) return 0;
        fprintf(stderr, "deepeel: CGB BIOS identity verified (%s)\n", bios);
    } else if (cgb_build && cgb_cart && dp_tas_needs_cgb_bios(t)) {
        static char found[4096];
        if (!dp_tas_find_cgb_bios(t, rom_path, found, sizeof found)) {   // without its boot ROM the movie desyncs by construction
            snprintf(err, errsz, "the movie needs a CGB boot ROM that was not found (2304 bytes, put it next to the ROM or in ~/.config/deepeel)");
            return 0;
        }
        fprintf(stderr, "deepeel: CGB BIOS identity verified (%s)\n", found);
    }
    return 1;
}

uint8_t dp_tas_reference_pad(uint8_t pad) {
    return (uint8_t)(((pad & 0x40) >> 6) | ((pad & 0x80) >> 6) |
                    ((pad & 0x20) >> 3) | ((pad & 0x10) >> 1) |
                    ((pad & 0x01) << 5) | ((pad & 0x02) << 3) |
                    ((pad & 0x0C) << 4));
}

void dp_tas_free(DpTas *t) {
    if (!t) return;
    free(t->masks);
    free(t->state);
    memset(t, 0, sizeof *t);
}

void dp_tas_profile(const DpTas *t, char *out, size_t n) {
    const char *base = t->recorder == DP_TAS_REC_VBA ? (t->recorder_rev >= 1 ? "VBA-rr V8 (WRAM pattern, HRAM $FF)" : "VBA V7 (DIV read +4, LCD-off frame clock)")
                     : t->recorder == DP_TAS_REC_BIZHAWK ? (t->gambatte ? (t->equal_frames ? "BizHawk Gambatte (equal-length frames, DIV skew)" : "BizHawk Gambatte (vblank clock, DIV skew)")
                                                          : t->gbhawk ? "BizHawk GBHawk (pad latch, DIV phase)" : "BizHawk")
                     : "default (hardware timing)";
    snprintf(out, n, "%s%s%s%s", base, t->bizhawk_23 ? ", 2.3.x legacy clock" : "", t->cgb_bios_loaded ? ", CGB boot ROM" : "", t->boot_frames ? ", DMG boot frames dropped" : "");
}
