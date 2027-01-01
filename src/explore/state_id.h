// What a saved state was made with, kept beside it so the campaign's Play can tell before it opens it.
// The campaign sets DEEPEEL_STATE_CONFIG ("platform ..\nbios ..\noptions ..\nformat ..\n"); its children write, for each state,
// <dir>/.id-<name>: hidden, so that no listing of the states ever takes it for one.  A state without it (older
// campaigns, native scouts) stays usable and is reported as unverified.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define DP_STATE_CONFIG_ENV "DEEPEEL_STATE_CONFIG"

static inline int state_id_path(const char *state, char *out, size_t cap) {
    const char *name = strrchr(state, '/');
    const int dir = name ? (int)(name - state) + 1 : 0;
    return snprintf(out, cap, "%.*s.id-%s", dir, state, state + dir) < (int)cap;
}

// pads: the buttons the machine has plugged (DpMachine.input_bits, input_bits_ext, port2).  emu: the recorder whose
// compatibility settings the writer ran under, NULL for none.
static inline void state_id_write(const char *state, unsigned pads, unsigned ext, int port2, const char *emu) {
    char path[1600], tmp[1610];
    if (!state_id_path(state, path, sizeof path)) return;
    unlink(path);   // never left describing an earlier state of the same name
    const char *config = getenv(DP_STATE_CONFIG_ENV);
    if (!config) return;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    int ok = fprintf(f, "deepeel-state-id 1\nversion %s\n%spads %x %x %d\nemu %s\n",
                     DEEPEEL_VERSION, config, pads, ext, port2, emu && *emu ? emu : "-") > 0;
    if (fclose(f) || !ok || rename(tmp, path)) unlink(tmp);
}

// a state renamed into place takes its description with it
static inline void state_id_rename(const char *from, const char *to) {
    char a[1600], b[1600];
    if (state_id_path(from, a, sizeof a) && state_id_path(to, b, sizeof b) && rename(a, b)) unlink(b);
}

typedef struct { int verified; char version[24], emu[128]; } DpStateId;

static inline int state_id_field(const char *text, const char *key, char *out, size_t cap) {
    const size_t n = strlen(key);
    for (const char *l = text; l && *l; l = strchr(l, '\n'), l = l ? l + 1 : NULL)
        if (!strncmp(l, key, n) && l[n] == ' ') {
            snprintf(out, cap, "%.*s", (int)strcspn(l + n + 1, "\n"), l + n + 1);
            return 1;
        }
    return 0;
}

// NULL: the state may be opened (id->verified 0: nothing says how it was made), else why not.  `pads`: the line a
// machine writes ("pads %x %x %d"), NULL when the caller has no machine to compare with.
static inline const char *state_id_refusal(const char *state, const char *pads, DpStateId *id) {
    DpStateId none;
    if (!id) id = &none;
    memset(id, 0, sizeof *id);
    const char *config = getenv(DP_STATE_CONFIG_ENV);
    char path[1600], text[4096];
    if (!config || !state_id_path(state, path, sizeof path)) return NULL;
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    const size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    if (strncmp(text, "deepeel-state-id 1\n", 19)) return "unknown state description";
    static const struct { const char *key, *why; } same[] = {
        { "platform", "other platform profile" }, { "bios", "other BIOS" }, { "options", "other machine options" } };
    for (int i = 0; i < 3; i++) {
        char had[1024], has[1024];
        if (!state_id_field(text, same[i].key, had, sizeof had) || !state_id_field(config, same[i].key, has, sizeof has) ||
            strcmp(had, has)) return same[i].why;
    }
    if (pads) {
        char had[64];
        if (!state_id_field(text, "pads", had, sizeof had) || strcmp(had, pads)) return "other peripherals";
    }
    // the layout of the states (DpPlatInfo.state_format), 0 when either side does not say
    char had_format[16] = "0", has_format[16] = "0";
    state_id_field(text, "format", had_format, sizeof had_format);
    state_id_field(config, "format", has_format, sizeof has_format);
    if (strcmp(had_format, has_format)) return "other state format";
    // another deepeel of the same layout is only announced
    state_id_field(text, "version", id->version, sizeof id->version);
    state_id_field(text, "emu", id->emu, sizeof id->emu);
    id->verified = 1;
    return NULL;
}
