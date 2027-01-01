// platforms.h: the one registry of everything the tools know about a platform by name.
// Adding a console to the campaign, `desync run`, the watch or `desync explain` is one file in src/profiles
// and its name in platforms.c (plus its machine/ISA and the exploration command it names).
#ifndef DP_PLATFORMS_H
#define DP_PLATFORMS_H

#include <stddef.h>
#include <stdint.h>

// Where a console's exploration differs from the common defaults of dp_core_config_default.  A zero field keeps
// the default.  How forks are followed and judged is not declared here: it is the same everywhere (core_forced.h).
enum { DP_X_NO_CLOSURE = 1, DP_X_NO_SPEC = 2, DP_X_NO_INFER = 4, DP_X_CODE_IN_RAM = 8, DP_X_PACK_STATES = 16,
       DP_X_NO_IRQ_JITTER = 32, DP_X_LEAN_SESSIONS = 64 };
typedef struct DpExploreProfile {
    uint32_t visits;       // visits of one pc before its loop is cut
    uint32_t path_steps;   // longest path
    uint64_t total;        // step budget
    unsigned flags;        // DP_X_*
} DpExploreProfile;

enum {
    DP_SCOUT_NONE,
    DP_SCOUT_EARLY,            // built as soon as there is code, rebuilt when the coverage grows or the scouts find enough
    DP_SCOUT_FILMS             // built at once, without a map: plays the movies whole, then is rebuilt from what they ran
};

typedef struct DpPlatInfo {
    const char *id;
    const char *cli[3];          // command words after the program name that start an exploration ("z80 explore sms")
    const char *systems;         // TASVideos systems ("GB,GBC"), NULL when the site has none
    const char *skip_emulator;   // movies of this emulator all desync here: the campaign leaves them out (name from the TASVideos API); NULL = none
    const char *movie_platforms; // "Platform" names a BizHawk movie of this console carries, each surrounded by spaces
    const char *exts;            // campaign ROM extensions, lower case, each surrounded by spaces (" .gb .gbc "); NULL = not a campaign platform
    const char *infer_exts;      // extensions that identify the platform unambiguously (" .sfc .smc "), NULL = none
    const char *native_system;   // m0boy system name for the ROM -> native binary chain (src/deepeel_cli.c); NULL = no recompiler for this platform
    int scout;                   // the campaign plays the game m0boy builds (explore/auto.c): DP_SCOUT_*
    const char *bh_core, *bh_wbx, *bh_label, *bh_extra;   // BizHawk reference core / wbx project / tile label / extra options (NULL core = no driver)
    int bh_play;                 // the BizHawk tile plays sessions
    // what `desync run` can do (the checks read these, not the name).  timing = the instruction trace (CPU rows)
    // of both sides; the SNES one also carries bus rows.
    int bundled_reference, timing, batch, resume, boot, compat, apu;
    int own_domains;             // the producers declare their own comparison domains (no shared "wram" block)
    int no_pointer_scan;         // exploration commands get --no-pointer-scan
    const char *profile_opt;     // option that makes an exploration write its recompiler profile (the opcodes it executed); NULL = none. The campaign merges them into <out>/coverage.<profile_ext> (explore/profile_set.h)
    const char *profile_ext;     // extension of these files, without the dot
    int map_profile;             // map_opt also writes the entries of the profile given with profile_opt
    const char *map_opt, *map_ext;   // option and extension of a code map of its own the recompiler reads, written by the campaign's final pass; NULL = none
    DpExploreProfile explore;    // this console's departures from the exploration defaults
    DpExploreProfile disc;       // the same, added when the game comes from a disc
    unsigned state_format;       // layout of the machine's saved states: raise it when a state of before would load wrong.
                                 // Play refuses the other layouts (state_id.h); the loader still checks the size.
} DpPlatInfo;

const DpPlatInfo *dp_platform_find(const char *id);       // NULL when unknown
const DpPlatInfo *dp_platform_by_ext(const char *path);   // by infer_exts; NULL when ambiguous or unknown
size_t dp_platform_count(void);
const DpPlatInfo *dp_platform_at(size_t i);

#endif
