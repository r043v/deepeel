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
    size_t total = 0;
    for (int round = 0; round < 200; round++) {
        copied = 0;
        if (!dp_dirty_collect(d, take, NULL)) { puts("FAIL collect"); return 1; }
        if (memcmp(live, copy, SIZE)) { printf("FAIL round %d differs\n", round); return 1; }
        if (round) total += copied;
        for (int i = 0; i < 20; i++) live[(size_t)rand() % SIZE]++;
    }
    dp_dirty_close(d);
    // at most 20 pages a round were written; the kernel also reports pages it swapped, so the bound is on the whole run
    if (total > (size_t)199 * 40 * DP_DIRTY_PAGE) { printf("FAIL %zu bytes copied for 199 rounds of 20 writes\n", total); return 1; }
    puts("written pages: 200 collections exact");
    return 0;
}
