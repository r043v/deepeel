// The written-page tracker against a full comparison: random writes, several collections.
#include "core/dirty.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PAGES = 3600, SIZE = PAGES * DP_DIRTY_PAGE };
static uint8_t *live, *copy;
static size_t copied;
static void take(void *user, size_t from, size_t to) { (void)user; memcpy(copy + from, live + from, to - from); copied += to - from; }

int main(void)
{
    live = aligned_alloc(DP_DIRTY_PAGE, SIZE); copy = malloc(SIZE);
    if (!live || !copy) return 1;
    memset(live, 1, SIZE); memset(copy, 0, SIZE);
    DpDirty *d = dp_dirty_open(live, SIZE);
    if (!d) { puts("written pages: not available here, full copies are used"); return 0; }
    srand(1);
    for (int round = 0; round < 200; round++) {
        copied = 0;
        if (!dp_dirty_collect(d, take, NULL)) { puts("FAIL collect"); return 1; }
        if (memcmp(live, copy, SIZE)) { printf("FAIL round %d differs\n", round); return 1; }
        if (round && copied > (size_t)20 * DP_DIRTY_PAGE) { printf("FAIL round %d copied %zu bytes for 20 writes\n", round, copied); return 1; }
        for (int i = 0; i < 20; i++) live[(size_t)rand() % SIZE]++;
    }
    dp_dirty_close(d);
    puts("written pages: 200 collections exact");
    return 0;
}
