// platforms.h: the one registry of everything the tools know about a platform by name.
// Adding a console to the campaign, `desync run`, the watch or `desync explain` is one row in platforms.c
// (plus its machine/ISA and the exploration command it names); no other table repeats these facts.
#ifndef DP_PLATFORMS_H
#define DP_PLATFORMS_H

#include <stddef.h>
#include <stdint.h>

typedef struct DpPlatInfo {
    const char *id;
    const char *cli[3];          // command words after the program name that start an exploration ("z80 explore sms")
    const char *systems;         // TASVideos systems ("GB,GBC"), NULL when the site has none
    const char *exts;            // campaign ROM extensions, lower case, each surrounded by spaces (" .gb .gbc "); NULL = not a campaign platform
    const char *infer_exts;      // extensions that identify the platform unambiguously (" .sfc .smc "), NULL = none
    const char *bh_core, *bh_wbx, *bh_label, *bh_extra;   // BizHawk reference core / wbx project / tile label / extra options (NULL core = no driver)
    int bh_play;                 // the BizHawk tile plays sessions
    uint32_t wram_base, wram_mirror_base, wram_mirror_size; int has_wram;   // CPU bus address of the first work-RAM byte and its mirror
    // what `desync run` can do (a new platform gets one row; the checks read these, not the name)
    int bundled_reference, timing, batch, resume, boot, compat, apu;
    int own_domains;             // the producers declare their own comparison domains (no shared "wram" block)
    int no_pointer_scan;         // exploration commands get --no-pointer-scan
    const char *profile_opt;     // option that makes an exploration write its recompiler profile (the opcodes it executed); NULL = none. The campaign merges them into <out>/coverage.sh2
    int side_crop;               // picture columns hidden on each side by the live window (the machine's blank border, e.g. Neo Geo 320 -> 304 visible)
} DpPlatInfo;

const DpPlatInfo *dp_platform_find(const char *id);       // NULL when unknown
const DpPlatInfo *dp_platform_by_ext(const char *path);   // by infer_exts; NULL when ambiguous or unknown
size_t dp_platform_count(void);
const DpPlatInfo *dp_platform_at(size_t i);

#endif
