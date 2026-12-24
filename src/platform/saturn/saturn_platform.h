#ifndef DP_SATURN_PLATFORM_H
#define DP_SATURN_PLATFORM_H

#include "../../core/dpmachine.h"
#include "saturn_hle.h"

const DpPlatform *dp_saturn_platform(void);
int dp_saturn_video_diff(int argc, char **argv);
const DpIsa *dp_isa_sh2(void);
// the BIOS image every machine created afterwards boots from (kept by the caller); NULL: the HLE stand-in
void dp_saturn_set_bios(const uint8_t *bios, size_t size);
// HLE quick boot (default) or the generated full boot phases (intro + security screen)
void dp_saturn_set_hle_boot(int full);
struct DpSaturnPad;
struct DpCoreResult;
void dp_saturn_bind_pads(DpMachine *m, const struct DpSaturnPad *pads, unsigned count);
int dp_saturn_replay_rtc(DpMachine *m, const char *initial_time, unsigned language);
/* Select the drive timing of the movie's authoring emulator (BizHawk Saturnus cdb.cpp) instead of the
 * Sega stroke model.  A movie was timed against that clock, so replay follows it. */
void dp_saturn_replay_saturnus_seek(DpMachine *m);
unsigned dp_saturn_hle_skipped_frames(DpMachine *m, const char *emulator, unsigned movie_frames);
DpMachine *dp_machine_saturn_hle(const SaturnImage *image, SaturnBiosProfile profile);
DpMachine *dp_machine_saturn(const SaturnImage *image);
// Enter playback mode for a machine dedicated to the CLI capture or window.
void dp_saturn_format_backup(DpMachine *m);
void dp_saturn_prepare_playback(DpMachine *m);
int dp_saturn_handoff_pending(DpMachine *m);
unsigned long long dp_saturn_game_entry_frame(DpMachine *m);   // first frame where the real BIOS reached the disc IP entry (0 until then)
int dp_saturn_boot_cached(DpMachine *m, const char *directory, const char *build_id,
                          int (*interrupted)(void), int *hit);
int dp_saturn_boot_to_ip(DpMachine *m, int (*interrupted)(void));
int dp_saturn_nvram_load(DpMachine *m, const char *path);
int dp_saturn_nvram_save(DpMachine *m, const char *path);
void dp_saturn_live_start(DpMachine *m, int sound);
int dp_saturn_live_frame(DpMachine *m, int *closed);
uint32_t dp_saturn_input_buttons(DpMachine *m, uint32_t mask);   // button bits of a set_input mask (resolves a film's pad-table index)
uint32_t dp_saturn_live_input(DpMachine *m);   // samples the played pad, feeds the machine, returns the mask
void dp_saturn_live_stop(DpMachine *m);
int dp_saturn_window_start(DpMachine *m, const char *title);
int dp_saturn_window_active(DpMachine *m);
int dp_saturn_window_closed(DpMachine *m);
void dp_saturn_window_title(DpMachine *m, const char *title);
int dp_saturn_window_present(DpMachine *m);

void dp_saturn_omit_capture_image(DpMachine *m);
// Render one frame for a targeted snapshot (no DSY writer): 0 drawn, -1 display off.
int dp_saturn_snapshot(DpMachine *m, unsigned *width, unsigned *height, uint32_t *argb);
int dp_saturn_capture_picture(DpMachine *m, struct DpDsyWriter *writer, uint32_t frame,
                              uint32_t argb[DP_PICTURE_MAX], int *width, int *height);
const struct DpPlatformHooks *dp_saturn_hooks(void);
int dp_saturn_profile_sites(DpMachine *m);
int dp_saturn_write_sites(DpMachine *m, const char *path);
void dp_saturn_cover_sh2(DpMachine *m);
int dp_saturn_write_sh2(DpMachine *m, const char *path);
void dp_saturn_report(DpMachine *m, FILE *out);
// The explorer's ROM space: the boot image, then at most DP_SATURN_DISC_WINDOW bytes of the disc's user data (2048 bytes
// per sector, chosen by saturn_disc.c), so that what the game loads from the CD is attributed to the disc.  Call it
// before the machine is cloned; *known (free it): DP_MAP_* of the bytes whose file format is recognized, or NULL.
#define DP_SATURN_DISC_WINDOW (32u << 20)
// `uses` (or NULL): see dp_saturn_disc_uses; NULL with errno when it cannot be read.
uint8_t *dp_saturn_rom_build(DpMachine *m, size_t *size, uint8_t **known, const char *uses);
uint8_t *dp_saturn_rom_file(const char *path, size_t *size);   // the same space from the image file alone; free it
int dp_saturn_report_files(DpMachine *m, const struct DpCoreResult *r, FILE *out, const char *list);

#endif
