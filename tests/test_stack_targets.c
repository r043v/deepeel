#include "../src/explore/campaign.h"
#include "../src/explore/stack.h"
#include "../src/explore/table_gap.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define CHECK(condition) do { \
    if (!(condition)) { fprintf(stderr, "line %d: %s\n", __LINE__, #condition); return 1; } \
} while (0)

int main(void) {
    TableReads cache[TABLE_SLOTS] = {0};
    for (unsigned d = 1; d <= 15; d++) {
        uint64_t bits = 0;
        for (int i = -2; i <= 2; i++)
            if (i) bits |= UINT64_C(1) << (32 + i * (int)d);
        CHECK(table_gaps(bits, d) == (UINT64_C(1) << 32));
        CHECK(!table_gaps(bits & (bits - 1), d));
        CHECK(!table_gaps(bits | (UINT64_C(1) << 32), d));
    }
    // Same physical block, two readers, then an alias and a window expiry.
    for (unsigned i = 0; i < 5; i++)
        table_note(cache, i, i == 2 ? 1 : 0, 0x4000 + i, 0, 300);
    CHECK(table_gaps(cache[0].bits, 1) == 4);
    table_note(cache, 5, 0, 5, 1, 300);
    CHECK(cache[0].bits == 32);
    table_note(cache, 6, 0, 6, 301, 300);
    CHECK(cache[0].bits == 64);
    table_note(cache, 64 * TABLE_SLOTS, 0, 0, 302, 300);
    CHECK(cache[0].bits == 1);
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
    Task *native = stack_add(&stack, K_SCOUT, 0);
    CHECK(native);
    native->pid = 1;
    Task *empty = stack_add(&stack, K_IDLE, 0);
    CHECK(empty && !stack_next(&stack, 0, 0, 1, 0, 1, &targeted) && empty->done);
    for (unsigned i = 0; i < CAMP_IDLE_PARALLEL; i++) {
        Task *idle = stack_add(&stack, K_IDLE, 0);
        CHECK(idle);
        idle->snap[0] = 1;
        idle->pid = 1;
    }
    Task *idle = stack_add(&stack, K_IDLE, 0);
    CHECK(idle);
    idle->snap[0] = 1;
    CHECK(stack_next(&stack, 0, 0, 1, 0, 1, &targeted) == NULL);
    stack.tk[4].pid = 0;
    stack.tk[4].done = 1;
    CHECK(stack_next(&stack, 0, 0, 1, 0, 1, &targeted) == idle && !targeted);
    stack_launched(&stack, idle);
    CHECK(stack.picked[3] == 1 && stack.picked[0] == 0);
    stack_free(&stack);
    CHECK(stack_init(&stack, 32, 1, names, sibling));
    Task *boot = stack_add(&stack, K_RANDOM, 0);
    CHECK(boot);
    for (unsigned pass = 0; pass < CAMP_RANDOM_PASSES; pass++) {
        CHECK(stack.nt == pass + 1);
        boot = &stack.tk[pass];
        CHECK(boot->first == pass * CAMP_BOOT_RANDOM_TASKS);
        boot->done = 1;
        stack_result(&stack, boot, 1.0, CAMP_BOOT_RANDOM_TASKS);
    }
    CHECK(stack.nt == CAMP_RANDOM_PASSES);
    stack_free(&stack);
    // Distinct scenes at the same frame should not compete as neighbours.
    // The same scene at another frame shares its running-worker penalty.
    CHECK(stack_init(&stack, 32, 1, names, sibling));
    CHECK(stack_add_snapshot(&stack, 0, "a", 300, 7u << 16, 512, 1, 0, 0, 0, 0));
    CHECK(stack_add_snapshot(&stack, 0, "b", 9000, 7u << 16, 4096, 1, 0, 0, 0, 0));
    CHECK(stack_add_snapshot(&stack, 0, "c", 300, 8u << 16, 32, 1, 0, 0, 0, 0));
    stack.tk[0].pid = 1;
    stack_launched(&stack, &stack.tk[0]);
    CHECK(stack_next(&stack, 1, 1, 1, 0, 1, &targeted) == &stack.tk[2]);
    CHECK(stack.region[7].active == 1 && stack.region[8].active == 0);
    stack.tk[0].gain = CAMP_RANDOM_AGAIN;
    stack_result(&stack, &stack.tk[0], 1, CAMP_BOOT_RANDOM_TASKS);
    CHECK(stack.nt == 4 && stack.tk[3].key == stack.tk[0].key);
    CHECK(stack.region[7].got == CAMP_RANDOM_AGAIN);
    stack_free(&stack);
    // A fairness turn must not select a technique blocked before the first build.
    CHECK(stack_init(&stack, 32, 1, names, sibling));
    stack.boot_only = 1;
    stack.launches = CAMP_FLOOR_EVERY - 1;
    stack.picked[0] = stack.launches;
    Task *cold = stack_add(&stack, K_RANDOM, 0);
    CHECK(cold && stack_add(&stack, K_SPLICE, 0));
    CHECK(stack_next(&stack, 1, 1, 1, 0, 1, NULL) == cold);
    stack.boot_only = 0;
    CHECK(stack_next(&stack, 1, 1, 1, 0, 1, NULL)->kind == K_SPLICE);
    stack_free(&stack);
    // With only a second idle run waiting, which may not start, a film over its share takes the free place.
    CHECK(stack_init(&stack, 8, 1, names, sibling));
    Task *playing = stack_add(&stack, K_MOVIE, 0), *next_film = stack_add(&stack, K_MOVIE, 0);
    Task *idle_on = stack_add(&stack, K_IDLE, 0), *idle_wait = stack_add(&stack, K_IDLE, 0);
    CHECK(playing && next_film && idle_on && idle_wait);
    playing->pid = idle_on->pid = 1;
    snprintf(idle_on->snap, sizeof idle_on->snap, "a");
    snprintf(idle_wait->snap, sizeof idle_wait->snap, "b");
    CHECK(stack_next(&stack, 1, 4, 1, 0, 1, NULL) == next_film);
    stack_free(&stack);
    // 1, 2, 8 and 32 places, random stacks: a free place never stays empty while something may take it.
    unsigned long long rnd = 1;
#define DRAW(n) ((unsigned)((rnd = rnd * 6364136223846793005ull + 1442695040888963407ull) >> 33) % (n))
    static const long places[] = { 1, 2, 8, 32 };
    static const int kinds[] = { K_MOVIE, K_FORK, K_BOOT, K_RANDOM, K_SPLICE, K_IDLE };
    for (unsigned round = 0; round < 20000; round++) {
        const long cap = places[round % 4], fork_cap = cap / CAMP_FORK_SHARE > 1 ? cap / CAMP_FORK_SHARE : 1,
                   film_cap = cap * CAMP_FILM_PCT / 100 > 1 ? cap * CAMP_FILM_PCT / 100 : 1;
        CHECK(stack_init(&stack, 64, 1, names, sibling));
        stack.boot_only = !DRAW(5);
        stack.hold_random = !DRAW(5);
        stack.await_start = !DRAW(5);
        stack.launches = DRAW(64);
        const unsigned n = 1 + DRAW(40), busy = DRAW(101);
        const int forks_ok = DRAW(4) != 0;
        for (unsigned i = 0; i < n; i++) {
            Task *t = stack_add(&stack, kinds[DRAW(6)], 0);
            CHECK(t);
            if (DRAW(100) < busy) t->pid = 1;
            if (DRAW(2) || (t->kind == K_IDLE && t->pid)) snprintf(t->snap, sizeof t->snap, "s");   // an idle run always has its snapshot
            t->pass = DRAW(3); t->score = DRAW(200);
        }
        int admissible = 0;   // stated here apart from the scheduler's own test
        long idle = 0;
        for (size_t i = 0; i < stack.nt; i++) idle += stack.tk[i].kind == K_IDLE && stack.tk[i].pid;
        for (size_t i = 0; i < stack.nt; i++) {
            const Task *t = &stack.tk[i];
            if (t->pid) continue;
            if (t->kind == K_MOVIE || t->kind == K_BOOT) admissible = 1;
            else if (t->kind == K_IDLE && (!t->snap[0] || idle >= CAMP_IDLE_PARALLEL)) continue;
            else if (stack.boot_only && (t->kind != K_RANDOM || t->snap[0])) continue;
            else if (t->kind == K_RANDOM && (stack.hold_random || (stack.await_start && !t->snap[0]))) continue;
            else if (t->kind != K_FORK || forks_ok) admissible = 1;
        }
        CHECK(!!stack_next(&stack, forks_ok, fork_cap, film_cap, 0, 1, NULL) == admissible);
        stack_free(&stack);
    }
#undef DRAW
    // A full stack without an overflow file refuses, and says so.
    CHECK(stack_init(&stack, 2, 1, names, sibling));
    const Task item = { .kind = K_RANDOM };
    int kept;
    CHECK(stack_push(&stack, &item, &kept) && kept && stack_push(&stack, &item, &kept) && kept);
    CHECK(!stack_push(&stack, &item, &kept) && !kept && stack.dropped == 1);
    CHECK(!stack_add_snapshot(&stack, 0, "a", 300, 0, 1, 1, 0, 0, 0, 0) && stack.dropped == 1);   // left to the caller to retry
    stack_free(&stack);
    // With one, the refused items go to disk, survive a stop and a resume, and come back in order.
    const char spill[] = "stack-spill.tsv", state[] = "stack-state.tsv";
    unlink(spill);
    CHECK(stack_init(&stack, 2, 1, names, sibling));
    snprintf(stack.spill, sizeof stack.spill, "%s", spill);
    stack.spill_new = 1;
    for (unsigned i = 0; i < 6; i++) {
        Task t = { .kind = K_RANDOM, .first = i, .parent = 40 + i };
        CHECK(!stack_push(&stack, &t, &kept) == (i >= 2) && kept);
    }
    CHECK(stack.nt == 2 && stack_on_disk(&stack) == 4 && !stack.dropped);
    CHECK(!stack_refill(&stack));   // no room yet
    stack.tk[0].done = 1;
    stack_compact(&stack);
    CHECK(stack_refill(&stack) == 1 && stack.tk[1].first == 2 && stack.tk[1].uid == 3 && stack.tk[1].parent == 42);
    CHECK(stack_save(&stack, state));
    stack_free(&stack);
    CHECK(stack_init(&stack, 2, 1, names, sibling));
    snprintf(stack.spill, sizeof stack.spill, "%s", spill);   // resumed without --unbounded: the file is still read
    CHECK(stack_load(&stack, state) == 2 && stack_on_disk(&stack) == 3 && stack.next_uid == 7);
    stack.tk[0].done = stack.tk[1].done = 1;
    stack_compact(&stack);
    CHECK(stack_refill(&stack) == 2 && stack.tk[0].first == 3 && stack.tk[1].first == 4 && stack_on_disk(&stack) == 1);
    // A write cut short by a crash: the next record still gets through, the cut one is counted.
    FILE *f = fopen(spill, "a");
    CHECK(f && fputs("task\t4\t0\t", f) >= 0 && !fclose(f));
    stack.spill_new = 1;
    CHECK(!stack_push(&stack, &item, &kept) && kept && stack_on_disk(&stack) == 2);
    stack.tk[0].done = stack.tk[1].done = 1;
    stack_compact(&stack);
    CHECK(stack_refill(&stack) >= 1 && stack.tk[0].first == 5);
    stack.tk[0].done = 1;
    stack_compact(&stack);
    stack_refill(&stack);
    stack_refill(&stack);
    CHECK(!stack_on_disk(&stack) && !stack.dropped);
    // Killed after a deferral and before the next save: the older state still finds what the file holds.
    stack.tk[0].done = stack.tk[1].done = 1;
    stack_compact(&stack);
    CHECK(stack_push(&stack, &item, &kept) && stack_push(&stack, &item, &kept) && stack_save(&stack, state));
    CHECK(!stack_push(&stack, &item, &kept) && kept && !stack_push(&stack, &item, &kept) && kept);
    const unsigned long long uid = stack.next_uid;
    stack_free(&stack);
    CHECK(stack_init(&stack, 2, 1, names, sibling));
    snprintf(stack.spill, sizeof stack.spill, "%s", spill);
    CHECK(stack_load(&stack, state) == 2);
    stack_rescan(&stack);
    CHECK(stack_on_disk(&stack) == 2 && stack.next_uid == uid);
    stack.tk[0].done = stack.tk[1].done = 1;
    stack_compact(&stack);
    CHECK(stack_refill(&stack) == 2 && !stack_on_disk(&stack) && !stack.dropped && stack.next_uid == uid);
    stack_free(&stack);
    // The overflow file is gone: what it held is reported lost rather than waited for.
    unlink(spill);
    CHECK(stack_init(&stack, 2, 1, names, sibling));
    snprintf(stack.spill, sizeof stack.spill, "/dev/null");
    stack.deferred = 3;
    stack_refill(&stack);
    CHECK(!stack_on_disk(&stack) && stack.dropped == 3);
    stack_free(&stack);
    unlink(state);
    // The score experiment: a kind never measured is tried before one measured a lot, and old results fade.
    setenv("DEEPEEL_SCORE", "0.5,1", 1);
    CHECK(stack_init(&stack, 8, 1, names, sibling));
    Task *known = stack_add(&stack, K_RANDOM, 0), *unknown = stack_add(&stack, K_SPLICE, 0);
    CHECK(known && unknown);
    known->done = 1;
    known->gain = 1000;
    stack_result(&stack, known, 100.0, 4);
    stack_result(&stack, known, 100.0, 4);
    CHECK(stack.stat[0][0][0].secs == 150.0 && stack.stat[0][0][0].bytes == 1500.0);
    known->done = 0;
    stack.launches = 20;
    Task *first = stack_next(&stack, 1, 1, 1, 0, 0, NULL);
    CHECK(first && stack.pick_bonus >= 1.0);
    stack_free(&stack);
    unsetenv("DEEPEEL_SCORE");
    CHECK(stack_init(&stack, 8, 1, names, sibling));
    CHECK(stack.aging == 0 && stack.bonus == 0);
    stack_free(&stack);
    return 0;
}
