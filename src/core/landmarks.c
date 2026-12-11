// landmarks.c: what the report can say about known memory fields, per machine (DpDsyNote hooks of the comparator)
#include "landmarks.h"
#include <stdio.h>
#include <string.h>

// Neo Geo MVS BIOS (sp-s2) WRAM landmarks: the boot / start-press handshake fields, at bus $10FD80-$10FDFF
// (offsets in the 64 KiB wram domain, which starts at $100000).  When a divergence lands in this page the
// inspect report names the fields on both sides instead of one raw byte offset.
static const struct { uint16_t off; const char *name; int bytes; } ng_marks[] = {
    {0xfd81, "user_request", 1},   // 2: title/attract, 3: start-game request (consumed -> mission start)
    {0xfd98, "in_mirror", 8},      // BIOS mirror of P1/P2/start/coin ports (a press updates here first)
    {0xfdaf, "decision", 6},       // game<->BIOS decision area ($10FDAF, $10FDB0, $10FDB4)
    {0xfdda, "countdown", 2},      // BIOS countdown ($10FDDA-B)
};

// both sides' landmark values as " name=A... B..."; x/y are the 64 KiB wram blocks of the diverging frame
static void ng_wram_note(const uint8_t *x, const uint8_t *y, char *out, size_t cap) {
    out[0] = 0;
    size_t n = (size_t)snprintf(out, cap, "neogeo bios:");
    for (size_t i = 0; i < sizeof ng_marks / sizeof *ng_marks && n < cap; i++) {
        n += (size_t)snprintf(out + n, cap - n, " %s A=", ng_marks[i].name);
        for (int k = 0; k < ng_marks[i].bytes && n < cap; k++)
            n += (size_t)snprintf(out + n, cap - n, "%02x", x[ng_marks[i].off + k]);
        n += (size_t)snprintf(out + n, cap - n, " B=");
        for (int k = 0; k < ng_marks[i].bytes && n < cap; k++)
            n += (size_t)snprintf(out + n, cap - n, "%02x", y[ng_marks[i].off + k]);
    }
    if (x[ng_marks[0].off] != y[ng_marks[0].off]) {
        const uint8_t a = x[ng_marks[0].off], b = y[ng_marks[0].off];
        if (!memcmp(x + ng_marks[1].off, y + ng_marks[1].off, ng_marks[1].bytes))
            snprintf(out + n, cap - n, "; the press is mirrored identically on both sides but only one consumed it (3 = start-game request)");
        else
            snprintf(out + n, cap - n, "; the BIOS start handshake diverged (3 = start-game request, seen %02x / %02x)", a, b);
    }
}

const DpDsyNote *dp_landmarks(const char *platform) {
    static const DpDsyNote neogeo = { "wram", 0x10000, ng_wram_note };
    return platform && !strcmp(platform, "neogeo") ? &neogeo : NULL;
}
