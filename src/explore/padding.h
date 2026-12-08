#ifndef DP_EXPLORE_PADDING_H
#define DP_EXPLORE_PADDING_H

#include <stddef.h>
#include <stdint.h>

// Runs of at least 64 bytes of one conventional fill value are a static hint.
static inline int dp_likely_padding(const uint8_t *rom, size_t n) {
    if (!rom || n < 64 || (rom[0] != 0 && rom[0] != 0xff)) return 0;
    for (size_t i = 1; i < n; i++)
        if (rom[i] != rom[0]) return 0;
    return 1;
}

#endif
