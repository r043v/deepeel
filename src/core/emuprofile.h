#pragma once
// Compatibility profiles of source emulators: the environment knobs that make the kernel replay a movie the way the
// emulator that recorded it ran it (not hardware fidelity). One table, shared by the campaign and `desync run`, so a
// new recorder only needs a row in emuprofile.c.
#include <stddef.h>
typedef struct { const char *key, *value; int replay_only; } DpEmuKnob;   // replay_only: invalid with an aligned --dsy2 capture
typedef struct { const char *platform, *emu_prefix; const DpEmuKnob *knobs; size_t n; const char *note; } DpEmuProfile;
const DpEmuProfile *dp_emu_profile_find(const char *platform, const char *emu);   // NULL: no profile (default kernel)
size_t dp_emu_profile_count(void);
const DpEmuProfile *dp_emu_profile_at(size_t i);
// setenv(key, value, 0) for each knob; aligned != 0 skips the replay-only ones. Returns the number applied.
int dp_emu_profile_apply(const char *platform, const char *emu, int aligned);
