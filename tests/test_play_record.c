// The hands-on session's recording: written as it goes, read back, replayed on the same machine.
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "explore/play_record.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); return 1; } } while (0)

static struct { uint64_t frame; uint32_t sum; } st;
static void save(DpMachine *m, uint8_t *b) { (void)m; memcpy(b, &st, sizeof st); }
static void load(DpMachine *m, const uint8_t *b) { (void)m; memcpy(&st, b, sizeof st); }
static uint64_t frame(DpMachine *m) { (void)m; return st.frame; }
static void *alloc(size_t n) { return calloc(1, n); }
static void step(uint32_t pad) { st.sum = st.sum * 31u + pad; st.frame++; }

int main(void) {
    static DpMachine m;
    m.save = save; m.load = load; m.frame = frame;
    char path[64];
    snprintf(path, sizeof path, "play-record-%d.rec", (int)getpid());
    DpPlayRecord r = { 0 }, back = { 0 };
    st.frame = 7; st.sum = 1;
    play_record_start(&r, &m, alloc, sizeof st);
    CHECK(play_record_open(&r, path, sizeof st));
    for (unsigned i = 0; i < 500; i++) {
        step(play_record_pad(&r, &m, i * 3u));
        if (i % 60 == 59) CHECK(play_record_flush(&r));
    }
    const uint32_t end = st.sum;
    CHECK(play_record_flush(&r));
    play_record_close(&r);

    CHECK(!play_record_load(&back, &m, path, alloc, sizeof st + 1));   // another machine's state
    CHECK(st.sum == end);
    CHECK(play_record_load(&back, &m, path, alloc, sizeof st));
    CHECK(st.frame == 7 && st.sum == 1 && back.n == 500);
    for (unsigned i = 0; i < 500; i++) step(play_record_pad(&back, &m, 0xFFFFFFFFu));
    CHECK(st.sum == end);

    // Reopened right after loading: the copy is whole even if the session stops during the replay.
    CHECK(play_record_load(&back, &m, path, alloc, sizeof st));
    CHECK(play_record_open(&back, path, sizeof st));
    play_record_close(&back);
    CHECK(play_record_load(&back, &m, path, alloc, sizeof st) && back.n == 500);

    CHECK(truncate(path, (off_t)(sizeof(DpPlayHead) + sizeof st + 10)) == 0);
    CHECK(!play_record_load(&back, &m, path, alloc, sizeof st));
    unlink(path);
    free(r.start); free(r.pad); free(back.start); free(back.pad);
    puts("play_record: ok");
    return 0;
}
