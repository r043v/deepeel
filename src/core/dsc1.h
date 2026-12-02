// dsc1.h: the one writer of the DSC1 screen stream (header-only, C and C++, no dependency), shared by
// screencmp.c and the native bsnes harness.  "DSC1", then records { u32 frame, u16 w, u16 h, w*h RGB565 LE }.
// The BizHawk (C#) and FCEUX (Lua) drivers write the same bytes; tests/test_screencmp.c reads them back.
#pragma once
#include <stdint.h>
#include <stdio.h>

static inline void dp_dsc1_magic(FILE *f) { fwrite("DSC1", 1, 4, f); }

// px: 0x00RRGGBB, w*h pixels
static inline void dp_dsc1_record(FILE *f, uint32_t frame, const uint32_t *px, unsigned w, unsigned h) {
    uint8_t hd[8] = { (uint8_t)frame, (uint8_t)(frame >> 8), (uint8_t)(frame >> 16), (uint8_t)(frame >> 24),
                      (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)h, (uint8_t)(h >> 8) };
    fwrite(hd, 1, 8, f);
    for (size_t i = 0, n = (size_t)w * h; i < n; i++) {
        uint32_t p = px[i];
        uint16_t v = (uint16_t)(((p >> 19) & 31) << 11 | ((p >> 10) & 63) << 5 | ((p >> 3) & 31));
        uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) };
        fwrite(b, 1, 2, f);
    }
}
