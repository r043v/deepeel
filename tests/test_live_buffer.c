#define _GNU_SOURCE
#include "../src/explore/live_buffer.h"

int main(void) {
    char token[64];
    intptr_t owner = 0;
    DpLiveBuffer *reader = live_map(token, 1, &owner);
    if (!reader) return 1;
#ifndef _WIN32
    snprintf(token, sizeof token, "%d", dup((int)owner));
#endif
    DpLiveBuffer *writer = live_map(token, 0, NULL);
    if (!writer || !live_claim(writer) || live_claim(reader)) return 2;
    writer->frame = UINT64_C(0x100000001);
    writer->pixels[512 * 512 - 1] = 1234;
    live_release(writer);
    live_unmap(writer, 0);
    if (!live_claim(reader) || reader->frame != UINT64_C(0x100000001) ||
        reader->pixels[512 * 512 - 1] != 1234) return 3;
    live_release(reader);
    // a writer of another format is turned away
    reader->version = DP_LIVE_VERSION + 1;
#ifndef _WIN32
    snprintf(token, sizeof token, "%d", dup((int)owner));
#endif
    if (live_map(token, 0, NULL)) return 4;
    live_unmap(reader, owner);
    return 0;
}
