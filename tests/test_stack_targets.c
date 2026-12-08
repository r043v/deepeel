#include "../src/explore/campaign.h"
#include "../src/explore/stack.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return 1; } \
} while (0)

int main(void) {
    const char *names[] = { "power-on" };
    const uint8_t sibling[] = { 0 };
    Stack stack;
    CHECK(stack_init(&stack, 32, 1, names, sibling));
    stack.targets_enabled = 1;
    stack.target_sector_count = 2;
    stack.target_sectors = calloc(stack.target_sector_count, sizeof *stack.target_sectors);
    CHECK(stack.target_sectors);

    char snapshot[] = "stack-snapshot-XXXXXX";
    int fd = mkstemp(snapshot);
    CHECK(fd >= 0);
    close(fd);
    Task *pads = stack_add(&stack, K_RANDOM, 0);
    CHECK(pads);
    snprintf(pads->snap, sizeof pads->snap, "%s", snapshot);
    pads->pass = CAMP_PROBE_RUNS - 1;
    pads->done = 1;
    stack_result(&stack, pads, 1.0, 4);
    CHECK(stack.nt == 2);
    Task *reserve = &stack.tk[1];
    CHECK(reserve->target_only && reserve->first == pads->first + 1);
    reserve->target = 1;
    reserve->target_value = 10.0;

    Task *broad = stack_add(&stack, K_FORK, 0);
    CHECK(broad);
    broad->target = CAMP_TARGET_SECTOR / CAMP_TARGET_BLOCK + 1;
    broad->target_value = 5.0;
    int targeted = 0;
    CHECK(stack_next(&stack, 1, 1, 1, 8, 1, &targeted) == broad && !targeted);
    stack.launches = 1;
    CHECK(stack_next(&stack, 1, 1, 1, 8, 1, &targeted) == reserve && targeted);
    stack.target_sectors[0].active = 1;
    CHECK(stack_next(&stack, 1, 1, 1, 8, 1, &targeted) == broad && targeted);
    stack.target_sectors[0].active = 0;
    stack.target_sectors[0].misses = CAMP_TARGET_MISSES;
    stack.target_sectors[0].remaining = 64;
    CHECK(stack_next(&stack, 0, 1, 1, 8, 1, &targeted) == NULL);
    CHECK(stack_next(&stack, 1, 1, 1, 0, 1, &targeted) == broad && !targeted);
    stack.launches = CAMP_FLOOR_EVERY - 1;
    stack.target_sectors[0].misses = 1;
    CHECK(stack_next(&stack, 1, 1, 1, 2, 1, &targeted) == broad && !targeted);
    stack.target_sectors[0].misses = CAMP_TARGET_MISSES;

    char saved[] = "stack-targets-XXXXXX";
    fd = mkstemp(saved);
    CHECK(fd >= 0);
    close(fd);
    CHECK(stack_save(&stack, saved));
    stack_free(&stack);

    CHECK(stack_init(&stack, 32, 1, names, sibling));
    stack.target_sector_count = 2;
    stack.target_sectors = calloc(stack.target_sector_count, sizeof *stack.target_sectors);
    CHECK(stack.target_sectors);
    CHECK(stack_load(&stack, saved) == 2);
    unlink(snapshot);
    unlink(saved);
    CHECK(stack.tk[0].target_only && !stack.tk[0].target && !stack.tk[0].targeting);
    CHECK(stack.target_sectors[0].misses == CAMP_TARGET_MISSES && stack.target_sectors[0].remaining == 64);
    for (unsigned i = 0; i < CAMP_IDLE_PARALLEL; i++) {
        Task *idle = stack_add(&stack, K_IDLE, 0);
        CHECK(idle);
        idle->pid = 1;
    }
    Task *idle = stack_add(&stack, K_IDLE, 0);
    CHECK(idle);
    CHECK(stack_next(&stack, 0, 0, 1, 0, 1, &targeted) == NULL);
    stack.tk[2].pid = 0;
    stack.tk[2].done = 1;
    CHECK(stack_next(&stack, 0, 0, 1, 0, 1, &targeted) == idle && !targeted);
    stack_launched(&stack, idle);
    CHECK(stack.picked[3] == 1 && stack.picked[0] == 0);
    stack_free(&stack);
    return 0;
}
