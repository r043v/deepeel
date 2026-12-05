#ifndef DP_SATURN_PLATFORM_H
#define DP_SATURN_PLATFORM_H

#include "../../core/dpmachine.h"
#include "saturn_image.h"

const DpPlatform *dp_saturn_platform(void);
const DpIsa *dp_isa_sh2(void);
// the BIOS image every machine created afterwards boots from (kept by the caller); NULL: the HLE stand-in
void dp_saturn_set_bios(const uint8_t *bios, size_t size);
int dp_saturn_replay_rtc(DpMachine *m, const char *initial_time, unsigned language);
unsigned dp_saturn_hle_skipped_frames(DpMachine *m, const char *emulator, unsigned movie_frames);
// Seeds the BIOS work area of the post-BIOS state (the BIOS is shunted, not executed) through write32.
void dp_saturn_hle_seed(void *context, void (*write32)(void *context, uint32_t address, uint32_t value));
typedef enum {
    DP_SATURN_BIOS_DEFAULT,
    DP_SATURN_BIOS_JP_100,
    DP_SATURN_BIOS_US_100A,
} DpSaturnBiosProfile;

int dp_saturn_hle_seed_profile(Saturn *runtime, const SaturnImage *image, DpSaturnBiosProfile profile);
DpMachine *dp_machine_saturn_hle(const SaturnImage *image, DpSaturnBiosProfile profile);
DpMachine *dp_machine_saturn(const SaturnImage *image);
// Enter playback mode for a machine dedicated to the CLI capture or window.
void dp_saturn_prepare_playback(DpMachine *m);
int dp_saturn_handoff_pending(DpMachine *m);
int dp_saturn_boot_cached(DpMachine *m, const char *directory, const char *build_id,
                          int (*interrupted)(void), int *hit);
int dp_saturn_boot_to_ip(DpMachine *m, int (*interrupted)(void));
int dp_saturn_nvram_load(DpMachine *m, const char *path);
int dp_saturn_nvram_save(DpMachine *m, const char *path);
void dp_saturn_live_start(DpMachine *m, int sound);
int dp_saturn_live_frame(DpMachine *m, int *closed);
void dp_saturn_live_input(DpMachine *m);
void dp_saturn_live_stop(DpMachine *m);
int dp_saturn_window_start(DpMachine *m, const char *title);
int dp_saturn_window_active(DpMachine *m);
int dp_saturn_window_closed(DpMachine *m);
void dp_saturn_window_title(DpMachine *m, const char *title);
int dp_saturn_window_present(DpMachine *m);

void dp_saturn_omit_capture_image(DpMachine *m);
int dp_saturn_capture_picture(DpMachine *m, struct DpDsyWriter *writer, uint32_t frame,
                              uint32_t argb[DP_PICTURE_MAX], int *width, int *height);
const struct DpPlatformHooks *dp_saturn_hooks(void);
void dp_saturn_cover_sh2(DpMachine *m);
int dp_saturn_write_sh2(DpMachine *m, const char *path);
void dp_saturn_report(DpMachine *m, FILE *out);
// The explorer's ROM space: the boot image, then the first DP_SATURN_DISC_WINDOW bytes of the disc's user data
// (2048 bytes per data sector), so that code the game loads from the CD is attributed to the disc.
#define DP_SATURN_DISC_WINDOW (16u << 20)
uint8_t *dp_saturn_rom_build(const SaturnImage *image, size_t *size);

#endif
