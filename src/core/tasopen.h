// tasopen.h: the one way an exploration command opens a TAS movie, the same on every console:
//   file or TASVideos id -> local cache / download -> right console -> right ROM
//   -> source emulator (TASVideos API) -> its compatibility profile -> pad masks.
// A console keeps only what is its own (Game Boy boot ROM, Saturn and Neo Geo clocks, SNES SRAM).
#ifndef DP_TASOPEN_H
#define DP_TASOPEN_H

#include "dpmovie.h"
#include "../explore/core.h"

typedef struct {
    const char *platform;        // profile id ("gb", "nes", "md", "sms"...)
    const char *rom_path;        // what the TASVideos lookup hashes
    const uint8_t *rom;          // the ROM file as loaded; NULL = the console cannot be checked by hash (disc, arcade set)
    size_t rom_size;
    const char *spec;            // --tas: movie file or TASVideos id NNNN[M|S]
} DpTasRequest;

// spec -> local movie file (an id is downloaded once into the tasdb cache).  1 on success.
int dp_tas_resolve(const char *spec, char *path, size_t cap, char *err, size_t errsz);
// Refuse a movie recorded for another console or, unless --tas-any-rom, on another ROM.  1 = go on.
int dp_tas_check(const DpTasRequest *rq, const char *path, int any_rom, char *err, size_t errsz);
// Name the emulator that recorded the movie and apply its compatibility profile; fills cfg->tas_emu, tas_name,
// tas_rom, dsy_rom and dsy_movie.  The name comes from --tas-emu, else $DEEPEEL_TAS_EMU (movies the site does
// not have), else the TASVideos API: a replay stops when none answers.  With --random-movie the movie is only
// a source of pad segments: no emulator is needed and no profile applies.  Call before creating the machine.
int dp_tas_source(const DpTasRequest *rq, const char *path, uint32_t frames, DpCoreConfig *cfg, char *err, size_t errsz);
// All of the above, then the movie's pad masks into *movie and cfg.  1 on success; *movie is freed by the caller.
int dp_tas_open(const DpTasRequest *rq, DpCoreConfig *cfg, DpMovie *movie, char *err, size_t errsz);

// For a boot done by an HLE instead of the BIOS: the movie frames the real one spent are dropped from the replay.
void dp_tas_skip_boot(DpCoreConfig *cfg, uint32_t frames);

#endif
