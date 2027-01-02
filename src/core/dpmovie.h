#ifndef DP_MOVIE_H
#define DP_MOVIE_H
#include <stddef.h>
#include <stdint.h>
/* C6/E12: one movie type for the kernel. Every platform loader (NES FM2/BK2, PCE, Mega Drive
 * GMV/BK2) yields per-frame pad bytes in its own layout; dp_movie_load converts them once to
 * the kernel's DpInput masks (core/dpmachine.h) so the explorer sees a single representation. */
typedef struct DpSaturnPad { uint32_t buttons; uint8_t axes[4]; } DpSaturnPad;
typedef struct {
    uint32_t *masks;
    uint32_t frames;
    uint32_t timeline_frames; // when the recorded length differs from replay
    uint8_t *sram;
    size_t sram_size;
    struct DpSaturnPad *saturn_pads;
    char saturn_initial_time[20];
    unsigned saturn_language;
    /* Neo Geo: the RTC the movie pins (BK2 SyncSettings "RTCSettings.
     * InitialTime"; UseRealTime must be false).  Not part of the input log,
     * so it travels with the movie for the replay to stamp on the machine. */
    uint32_t neogeo_rtc;
    unsigned neogeo_rtc_valid;
    /* Neo Geo: MAME BIOS short name the movie was made with ("euro" default);
     * the TASVideos API rule still applies before a replay runs. */
    char neogeo_bios[32];
    /* BK2 buttons the loader did not turn into machine input: how many frames lost one, and which columns.
     * A replay with any is not the movie (dp_movie_load finds this the same way for every console). */
    uint32_t lost_frames;
    char lost_names[128];
} DpMovie;
#define DP_MOVIE_RESET (1u << 13)
#define DP_MOVIE_RESET_DELAY_SHIFT 14
int dp_movie_snes_load(const char *path, DpMovie *out, char *err, size_t errsz);
/* Load a supported platform movie. Returns 1 on success. */
uint32_t dp_movie_gb_pad(uint8_t b);
int dp_movie_load(const char *plat, const char *path, DpMovie *out, char *err, size_t errsz);
void dp_movie_free(DpMovie *m);
/* Parse the BizHawk / MAME RTC form "YYYY-MM-DDTHH:MM:SS" (or a bare
 * "YYYY-MM-DD", or a decimal Unix epoch) into seconds since 1970.  Returns 1
 * on success.  Exposed for the CLI's --rtc override. */
int dp_rtc_parse(const char *s, uint32_t *out);
/* The per-platform conversions, exposed for tests. */
uint32_t dp_movie_nes_pad(uint8_t b);
uint32_t dp_movie_pce_pad(uint8_t b);
uint32_t dp_movie_md_pad(uint8_t b);
#endif
