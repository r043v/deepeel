// desync_src.h: reference producers for the platforms the SNES/GB drivers do not cover.  One executable, no scripts:
//   desync bizhawk-reference SYSTEM ROM MOVIE OUT.dsy [--frames N] [--from-frame N] [--core NAME]   (md nes pce sms ngp, mono)
//   desync cygne-reference EMULATOR ROM MOVIE OUT.dsy [--frames N] [--from-frame N]               (ws)
//   desync lr-reference CORE.so ROM MOVIE OUT.dsy [--frames N] [--from-frame N]                     (any libretro core)
//   desync lr-feed CORE.so ROM MOVIE FEED [--frames N]                                               (screen tile for the watch)
// The two first write the per-frame DSY4 stream `desync run` compares with m0boy's; the third publishes frames on a
// reference feed (src/explore/md_ref_feed.h), paced by the candidate's leader counter.
#ifndef DP_DESYNC_SRC_H
#define DP_DESYNC_SRC_H
#include "dputil.h"
#include <sys/types.h>
int dp_desync_bizhawk_reference(int argc, char **argv);
int dp_desync_lr_reference(int argc, char **argv);
// WonderSwan: the Cygne core of the recording BizHawk release, compiled from its tag (desync_cygne.c)
int dp_desync_cygne_reference(int argc, char **argv);
char *dp_cygne_prepare(const char *emulator);   // its cygne_ref, built on first use; NULL with du_err set
int dp_desync_lr_feed(int argc, char **argv);
// BizHawk plumbing shared with the watch: finds bizhawk_dsy.exe and the BizHawk tree, checks mono, unpacks the core's
// waterbox image (`wbx` may be NULL).  Returns 1, or 0 with du_err set.
int dp_bizhawk_prepare(const char *wbx, char **bizhawk_dsy, char **hawk_dir);
// the bizhawk_dsy core name and waterbox image of a platform ("md" -> "gen"/"gpgx"); 0 when BizHawk has no such core
int dp_bizhawk_core_of(const char *platform, const char **core, const char **wbx);
int dp_movie_core_is_pcehawk(const char *movie);   // a PC Engine BK2 recorded on PCEHawk (BizHawk <= 2.4), not TurboNyma
const char *dp_gb_movie_core(const char *movie);   // gb | gbbios | gbhawk: the BizHawk Game Boy core that recorded a BK2
long dp_bizhawk_write_saturn_masks(const char *movie, const char *path, long limit);
// the same for a GBA movie: u16le per frame, KEYINPUT bit order, 1 = held; the number of frames, -1 on error
long dp_write_gba_masks(const char *movie, const char *path, long limit);
int dp_bizhawk_write_masks(const char *movie, const char *path, long n);   // pad 1 to `path`, pad 2 to `path`.p2 when the movie has one
// spawns `mono bizhawk_dsy CORE ROM MASKS OUT.dsy N` with the environment it needs (extra env entries appended)
pid_t dp_bizhawk_spawn(const char *bh, const char *hawk, const char *core, const char *rom, const char *masks, const char *out, long n, const Strv *extra_env, const char *log);
#endif
