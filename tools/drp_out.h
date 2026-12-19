// drp_out.h: write a DRP1 frame stream (src/core/refpipe.h wire format) into a plain file.  `deepeel desync ingest FILE OUT.dsy --aligned`
// turns it into a DSY4 capture: the producers that cannot link the capture writer (small tools, hooks) share this one framing.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static inline void drp_head(FILE *f) { fwrite("DRP1", 1, 4, f); }
// One frame of `n` blocks (names[i], data[i], lens[i]).
static inline void drp_frame(FILE *f, uint32_t frame, unsigned n, const char *const *names, const void *const *data, const uint32_t *lens) {
    uint32_t size = 2;
    for (unsigned i = 0; i < n; i++) size += 1 + (uint32_t)strlen(names[i]) + 4 + lens[i];
    uint16_t cnt = (uint16_t)n;
    fwrite(&frame, 4, 1, f); fwrite(&size, 4, 1, f); fwrite(&cnt, 2, 1, f);
    for (unsigned i = 0; i < n; i++) {
        uint8_t nl = (uint8_t)strlen(names[i]);
        fwrite(&nl, 1, 1, f); fwrite(names[i], 1, nl, f); fwrite(&lens[i], 4, 1, f); fwrite(data[i], 1, lens[i], f);
    }
}
static inline void drp_frame1(FILE *f, uint32_t frame, const char *name, const void *data, uint32_t len) { drp_frame(f, frame, 1, &name, &data, &len); }
