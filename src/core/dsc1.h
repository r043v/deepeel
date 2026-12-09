// dsc1.h: the one writer of the DSC1 screen stream (header-only, C and C++, no dependency), shared by
// screencmp.c and the native bsnes harness.  "DSC1", then records { u32 frame, u16 w, u16 h, w*h RGB565 LE }.
// The BizHawk (C#) and FCEUX (Lua) drivers write the same bytes; tests/test_screencmp.c reads them back.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline void dp_dsc1_magic(FILE *f) { fwrite("DSC1", 1, 4, f); }

// px: 0x00RRGGBB, w*h pixels
static inline void dp_dsc1_record(FILE *f, uint32_t frame, const uint32_t *px, unsigned w, unsigned h) {
    uint8_t hd[8] = { (uint8_t)frame, (uint8_t)(frame >> 8), (uint8_t)(frame >> 16), (uint8_t)(frame >> 24),
                      (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)h, (uint8_t)(h >> 8) };
    // one buffer, one fwrite: the header and the RGB565 picture leave in a single block
    size_t n = (size_t)w * h;
    uint8_t *buf = malloc(8 + n * 2);
    if (!buf) { fwrite(hd, 1, 8, f); return; }
    memcpy(buf, hd, 8);
    for (size_t i = 0; i < n; i++) {
        uint32_t p = px[i];
        uint16_t v = (uint16_t)(((p >> 19) & 31) << 11 | ((p >> 10) & 63) << 5 | ((p >> 3) & 31));
        buf[8 + 2 * i] = (uint8_t)v; buf[9 + 2 * i] = (uint8_t)(v >> 8);
    }
    fwrite(buf, 1, 8 + n * 2, f);
    free(buf);
}
