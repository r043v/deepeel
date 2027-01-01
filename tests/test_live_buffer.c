#define _GNU_SOURCE
#include "../src/explore/live_buffer.h"
#ifdef __linux__
#include <sched.h>
#include <signal.h>
#include <time.h>
#include <sys/wait.h>

// A writer process publishes without pause and is killed mid-stream: every image the reader takes is whole.
static int two_processes(void) {
    char token[64];
    intptr_t owner = 0;
    DpLiveBuffer *b = live_map(token, 1, &owner);
    if (!b) return 10;
    const pid_t pid = fork();
    if (pid < 0) return 11;
    if (!pid) {
        DpLiveBuffer *w = live_map(token, 0, NULL);   // the fd is inherited; live_map closes this process's copy
        if (!w) _exit(1);
        for (uint32_t n = 1;;)
            if (live_claim(w)) {
                for (unsigned i = 0; i < 4096; i++) w->pixels[i] = n;
                w->frame = n; w->seq = n; w->ready = 1; n++;
                live_release(w);
                sched_yield();   // a writer that takes the block again at once can starve the reader (seen under ASan)
            }
    }
    unsigned seen = 0, last = 0;
    for (const time_t end = time(NULL) + 20; seen < 200 && time(NULL) < end;) {
        if (!live_claim(b)) { sched_yield(); continue; }
        if (b->ready && b->seq != last) {
            if (b->seq < last) return 12;
            last = b->seq;
            for (unsigned i = 0; i < 4096; i++) if (b->pixels[i] != last || b->frame != last) return 13;
            seen++;
        }
        live_release(b);
        sched_yield();
    }
    kill(pid, SIGKILL);
    waitpid(pid, NULL, 0);
    live_claim(b);   // killed while writing, it leaves the block claimed: the reader keeps its last copy and never waits
    live_unmap(b, owner);
    return seen == 200 ? 0 : 14;
}
// A descriptor of another size is not a block.
static int wrong_size(void) {
    const int fd = syscall(SYS_memfd_create, "short", 0);
    char token[64];
    if (fd < 0 || ftruncate(fd, sizeof(DpLiveBuffer) / 2)) return 15;
    snprintf(token, sizeof token, "%d", fd);
    if (live_map(token, 0, NULL)) return 16;
    close(fd);
    return 0;
}

// A worker restarted in the same slot gets a new block: nothing of the old image shows, and the old writer, still mapped,
// cannot reach it.  A slow reader holding the block is never waited for: the writer is turned away at once.
static int restart_and_slow_reader(void) {
    char token[64];
    intptr_t owner = 0;
    DpLiveBuffer *first = live_map(token, 1, &owner);
    if (!first) return 20;
    snprintf(token, sizeof token, "%d", dup((int)owner));
    DpLiveBuffer *old = live_map(token, 0, NULL);
    if (!old || !live_claim(old)) return 21;
    old->pixels[0] = 7; old->seq = 5; old->ready = 1;
    live_release(old);
    live_unmap(first, owner);
    DpLiveBuffer *next = live_map(token, 1, &owner);
    if (!next || next->ready || next->seq || next->pixels[0]) return 22;
    if (!live_claim(old)) return 23;
    old->pixels[0] = 9;
    live_release(old);
    if (next->pixels[0]) return 24;
    if (!live_claim(next)) return 25;   // the reader, slow
    for (int i = 0; i < 1000; i++) if (live_claim(next)) return 26;
    live_release(next);
    if (!live_claim(next)) return 27;
    live_release(next);
    live_unmap(next, owner);
    live_unmap(old, 0);
    // no block (a token that is not a descriptor, as where memfd is missing): the caller is told, and keeps its frame file
    snprintf(token, sizeof token, "none");
    return live_map(token, 0, NULL) ? 28 : 0;
}
#endif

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
#ifdef __linux__
    int r = wrong_size();
    if (!r) r = restart_and_slow_reader();
    if (!r) r = two_processes();
    return r;
#else
    return 0;
#endif
}
