// static_walk.h: direct-flow static walk of a second CPU's image, and the v1 lines it produces.
#ifndef DP_STATIC_WALK_H
#define DP_STATIC_WALK_H
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../core/dpmachine.h"

// Walks `img` (64 KiB at most) from `roots` through fall-through, direct branches and calls; `emit` gets every
// decoded instruction once.  Addresses are offsets in the image.
void dp_static_walk(const DpIsa *isa, const uint8_t *img, size_t n, const uint16_t *roots, unsigned nroots,
                    void (*emit)(void *u, uint32_t pc, const uint8_t *b, unsigned len), void *u);

// A v1 line of a second-CPU instruction in RAM (~ bit 63, length in bits 32-34, bytes below): its offset is a
// RAM address, not a ROM index.  Bits 35-62 are zero, which no banking context with bit 63 set leaves them.
static inline int dp_cov_line_is_ram(const char *line) {
    const char *t = strchr(line, '~');
    return t && (strtoull(t + 1, NULL, 16) >> 35) == (1ull << 28);
}

#endif
