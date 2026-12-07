// deepeel desync events CAPTURE.dsy [--writes|--reads] [--first-frame N] [--last-frame N]
//   [--address A]... [--device main|sound|video|board] [--max N]
//
// Decode the raw Neo Geo bus trace ('ng_events' domain, produced by --dsy-events:
// one 28-byte row per event — cycle u64, kind, device, domain, pad, address,
// offset, size, value u32) and report bus accesses with their frame and cycle.
// During the BIOS boot frames every main-CPU write is a BIOS write, so this is
// what the original BIOS writes and when; pass --last-frame to bound the boot
// phase (the HLE offset reported by the host gives that bound directly).
#include "dsy_reader.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* NgEventKind / NgDevice order from the runtime (neogeo.h) — the trace rows
 * store these small integers directly. */
enum { NGK_READ, NGK_WRITE, NGK_EXEC, NGK_IRQ, NGK_BANK, NGK_FRAME, NGK_RESET, NGK_SCANLINE, NGK_IRQ_RAISE, NGK_ANIMATION, NGK_COUNT };
static const char *KIND[NGK_COUNT] = {"read", "write", "exec", "irq", "bank", "frame", "reset", "scanline", "irq_raise", "animation"};
static const char *DEVICE[] = {"main", "sound", "video", "board"};

int dp_desync_ng_events(int argc, char **argv) {
    const char *path = NULL;
    int want_write = 1, want_read = 0;
    long first_frame = 0, last_frame = 0x7fffffffL, max = 4096;
    uint32_t addr[256]; int naddr = 0; int device = -1;
    for (int i = 0; i < argc; i++) {
        const char *a = argv[i];
        #define NEXT (i + 1 < argc ? argv[++i] : (fprintf(stderr, "desync events: %s needs a value\n", a), exit(2), (char *)0))
        if (!strcmp(a, "--writes")) { want_write = 1; want_read = 0; }
        else if (!strcmp(a, "--reads")) { want_read = 1; }
        else if (!strcmp(a, "--both")) { want_read = 1; want_write = 1; }
        else if (!strcmp(a, "--first-frame")) first_frame = atol(NEXT);
        else if (!strcmp(a, "--last-frame")) last_frame = atol(NEXT);
        else if (!strcmp(a, "--max")) max = atol(NEXT);
        else if (!strcmp(a, "--address") && naddr < 256) addr[naddr++] = (uint32_t)strtoul(NEXT, NULL, 0);
        else if (!strcmp(a, "--device")) {
            const char *d = NEXT;
            for (unsigned k = 0; k < sizeof DEVICE / sizeof *DEVICE; k++) if (!strcmp(d, DEVICE[k])) device = (int)k;
            if (device < 0) { fprintf(stderr, "desync events: unknown device %s\n", d); return 2; }
        }
        else if (a[0] != '-' && !path) path = a;
        else { fprintf(stderr, "desync events: unknown option %s\n", a); return 2; }
    }
    if (!path) {
        fprintf(stderr, "usage: deepeel desync events CAPTURE.dsy [--writes|--reads|--both] [--first-frame N] [--last-frame N] [--address A]... [--device main|sound|video|board] [--max N]\n");
        return 2;
    }
    DsyReader r;
    if (!dsy_open(&r, path, 0)) { fprintf(stderr, "desync events: cannot read %s\n", path); return 2; }
    DsyRec rec;
    long shown = 0;
    while (dsy_next(&r, &rec) == 1) {
        const DsyBlk *ev = dsy_find(&rec, "ng_events");
        if (ev && rec.frame >= first_frame && rec.frame <= last_frame) {
            for (size_t off = 0; off + 28 <= ev->len; off += 28) {
                const uint8_t *p = ev->d + off;
                uint64_t cycle = 0; for (int k = 7; k >= 0; k--) cycle = cycle << 8 | p[k];
                unsigned kind = p[8], dev = p[9];
                uint32_t address = p[12] | p[13] << 8 | p[14] << 16 | (uint32_t)p[15] << 24;
                uint32_t size = p[20] | p[21] << 8 | p[22] << 16 | (uint32_t)p[23] << 24;
                uint32_t value = p[24] | p[25] << 8 | p[26] << 16 | (uint32_t)p[27] << 24;
                if (want_write && kind == NGK_WRITE) ;
                else if (want_read && kind == NGK_READ) ;
                else continue;
                if (device >= 0 && dev != (unsigned)device) continue;
                int hit = !naddr;
                for (int k = 0; k < naddr; k++) hit |= address == addr[k];
                if (!hit) continue;
                printf("f%ld %s %s cycle %" PRIu64 " %06x <- %0*x (%u b)\n", rec.frame,
                       KIND[kind], dev < 4 ? DEVICE[dev] : "?", cycle, address,
                       size * 2, value, size);
                if (++shown >= max) { dsy_rec_free(&rec); dsy_close(&r); return 0; }
            }
        }
        dsy_rec_free(&rec);
    }
    dsy_close(&r);
    return 0;
}
