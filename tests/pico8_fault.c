/* Integration test only. Corrupt a copy at the writer boundary for one frame. */
#include "dsy4/writer.h"
#include <stdlib.h>
#include <string.h>

extern __typeof__(dp_dsy_frame) __real_dp_dsy_frame;

int __wrap_dp_dsy_frame(DpDsyWriter *writer, uint32_t frame, unsigned n,
                        const char *const *names, const uint8_t *const *data,
                        const uint32_t *sizes) {
    const char *target = getenv("P8_TEST_FAULT");
    /* "shared-only": a producer without the native domains, which come last. */
    if (target && !strcmp(target, "shared-only")) {
        unsigned kept = 0;
        while (kept < n && strcmp(names[kept], "audio")) ++kept;
        return __real_dp_dsy_frame(writer, frame, kept, names, data, sizes);
    }
    if (frame != 302 || !target)
        return __real_dp_dsy_frame(writer, frame, n, names, data, sizes);
    const uint8_t *blocks[n];
    memcpy(blocks, data, sizeof blocks);
    for (unsigned i = 0; i < n; ++i) {
        if (strcmp(names[i], target)) continue;
        if (!sizes[i]) return 0;
        uint8_t *copy = malloc(sizes[i]);
        if (!copy) return 0;
        memcpy(copy, data[i], sizes[i]);
        copy[0] ^= 1;
        blocks[i] = copy;
        int ok = __real_dp_dsy_frame(writer, frame, n, names, blocks, sizes);
        free(copy);
        return ok;
    }
    return 0;
}
