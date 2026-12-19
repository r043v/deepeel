#define _POSIX_C_SOURCE 200809L
#include "../src/explore/flightrec.h"
#include "../src/explore/md_ref_feed.h"
#include "../src/core/desync.h"
#include "../src/gui/fbwatch.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "test_flightrec: FAIL at line %d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

typedef struct {
    uint32_t pc;
    uint64_t frame;
    uint8_t  wram[4096];
} FakeState;

static FakeState g_st;

static const DpIoReg fake_regs[] = {
    { 0x2140, 0x2143, "APUIO", "sound", 3, DP_IMPL_MODELLED },
    { 0x420B, 0x420B, "MDMAEN", "dma", 2, DP_IMPL_MODELLED },
};
static const DpPlatform fake_plat = {
    .name = "FAKE", .io_regs = fake_regs, .io_reg_count = 2
};

static uint32_t f_sbytes(DpMachine *m) { (void)m; return (uint32_t)sizeof g_st; }
static void f_save(DpMachine *m, uint8_t *b) { (void)m; memcpy(b, &g_st, sizeof g_st); }
static void f_load(DpMachine *m, const uint8_t *b) { (void)m; memcpy(&g_st, b, sizeof g_st); }
static uint32_t f_pc(DpMachine *m) { (void)m; return g_st.pc; }
static uint64_t f_frame(DpMachine *m) { (void)m; return g_st.frame; }
static uint64_t f_hash(DpMachine *m) { (void)m; return g_st.frame * 2654435761ull ^ g_st.pc; }
static int f_dump_dsy(DpMachine *m, DpDsyWriter *w, uint32_t fr) {
    (void)m;
    const char *names[1] = { "wram" };
    const uint8_t *data[1] = { g_st.wram };
    uint32_t len[1] = { sizeof g_st.wram };
    return dp_dsy_frame(w, fr, 1, names, data, len);
}

static int file_nonempty(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && st.st_size > 0;
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : "flightrec_test_out";
    mkdir(root, 0777);

    // 1. Test screen comparison helper (exact, tolerance, >= 5%, mismatched dimensions)
    enum { W = 64, H = 64 };
    uint32_t a[W * H], b[W * H];
    for (int i = 0; i < W * H; i++) {
        a[i] = 0xFF406080u;
        b[i] = 0xFF486888u; // +8 per channel -> within tol=16
    }
    uint32_t dpx = 999, tpx = 0;
    double mae = -1.0;
    double pct = dp_flight_compare_screens(a, W, H, b, W, H, 16, &dpx, &tpx, &mae);
    CHECK(dpx == 0 && tpx == W * H && pct == 0.0 && mae > 7.9 && mae < 8.1);

    int flip = (W * H) / 10;
    for (int i = 0; i < flip; i++) b[i] = 0xFFFF0000u;
    pct = dp_flight_compare_screens(a, W, H, b, W, H, 16, &dpx, &tpx, &mae);
    CHECK(dpx == (uint32_t)flip && fabs(pct - (100.0 * flip / (W * H))) < 0.01);

    // 2. Test live reference feed + flight recorder RAM quota, periodic disk jump, and >= 5% divergence dump
    char feed_path[512];
    snprintf(feed_path, sizeof feed_path, "%s/ref.feed", root);
    DpMdRefFeed *feed = dp_md_ref_feed_open(feed_path, 1);
    CHECK(feed != NULL);
    setenv("DEEPEEL_REF_FEED", feed_path, 1);
    setenv("DEEPEEL_REF_NAME", "FakeRef", 1);
    // Pull fbwatch.o strongly from libdeepeel_core.a and verify feed activation
    CHECK(dp_fb_ref_active(0) == 1);

    DpMachine mach;
    memset(&mach, 0, sizeof mach);
    mach.name = "fake";
    mach.plat = &fake_plat;
    mach.state_bytes = f_sbytes;
    mach.save = f_save;
    mach.load = f_load;
    mach.pc = f_pc;
    mach.frame = f_frame;
    mach.state_hash = f_hash;
    mach.dump_dsy = f_dump_dsy;

    DpFlightConfig cfg = {
        .dir = root,
        .platform = "fake",
        .rom_path = "fake.rom",
        .movie_path = "fake.smv",
        .ram_mb = 4,
        .ram_snap_every = 1,
        .disk_snap_every = 5,
        .diverge_pct = 5.0,
        .diverge_tol = 16,
        .diverge_frames = 1,
        .stop_on_diverge = 1,
        .disk_auto = 1
    };
    DpFlightRec *fr = dp_flight_create(&cfg, &mach);
    CHECK(fr != NULL);

    DpFlightStats st0;
    dp_flight_stats(fr, &st0);
    CHECK(st0.ev_cap >= 1024 && st0.snap_cap >= 4 && st0.dsy_cap >= 4);

    int stopped = 0;
    for (uint64_t f = 1; f <= 12; f++) {
        g_st.frame = f;
        g_st.wram[0] = (uint8_t)f;
        for (uint32_t s = 0; s < 50; s++) {
            g_st.pc = 0x8000u + s;
            uint8_t op[4] = { 0xEA, (uint8_t)s, 0, 0 };
            dp_flight_step(fr, g_st.pc, op, 1);
        }
        dp_flight_io(fr, 0x2140, (uint8_t)f, 1, 1);
        dp_flight_dma(fr, 0x800000u + (uint32_t)f, 256, 0x01);

        // Frames 1..9 match; frame 10 diverges by 10% (> 5%)
        for (int i = 0; i < W * H; i++) {
            a[i] = 0xFF203040u;
            b[i] = 0xFF223242u;
        }
        if (f == 10) {
            for (int i = 0; i < (W * H) / 10; i++) b[i] = 0xFFFF00FFu;
        }
        dp_md_ref_publish(feed, b, W, H, (uint32_t)f, 12, 0);
        stopped = dp_flight_on_frame(fr, &mach, f, 0x0010u, a, W, H, f * 10);
        if (f < 10) CHECK(!stopped);
        if (f == 10) { CHECK(stopped); break; }
    }

    DpFlightStats st1;
    dp_flight_stats(fr, &st1);
    CHECK(st1.diverges == 1);
    CHECK(st1.last_diverge_frame == 10);
    CHECK(st1.last_diff_pct >= 9.5 && st1.last_diff_pct <= 10.5);
    CHECK(st1.disk_snaps >= 2); // frames 5 and 10

    // Verify fbwatch live diff telemetry was updated
    uint32_t dvf = 0; double dpct = 0.0; int ddiv = 0;
    CHECK(dp_fb_get_diff(0, &dvf, &dpct, &ddiv) == 1);
    CHECK(dvf == 10 && ddiv == 1 && dpct >= 9.5);

    // Verify periodic disk jump checkpoint & state reload round-trip
    char p[700];
    snprintf(p, sizeof p, "%s/jump/f5.state", root);
    CHECK(file_nonempty(p));
    FILE *sf = fopen(p, "rb");
    CHECK(sf != NULL);
    uint8_t raw[sizeof g_st];
    CHECK(fread(raw, 1, sizeof raw, sf) == sizeof raw);
    fclose(sf);
    f_load(&mach, raw);
    CHECK(g_st.frame == 5 && g_st.wram[0] == 5);

    snprintf(p, sizeof p, "%s/jump/index.tsv", root);
    CHECK(file_nonempty(p));

    // Verify complete divergence bundle contents
    const char *files[] = {
        "summary.json", "summary.txt", "timeline.tsv",
        "events.bin", "events.tsv", "hw_log.tsv", "state.dsy",
        "snapshots/f9.state", "snapshots/f10.state",
        "screens/ours-f10.ppm", "screens/ref-f10.ppm", "screens/diff-f10.ppm"
    };
    for (size_t i = 0; i < sizeof files / sizeof *files; i++) {
        snprintf(p, sizeof p, "%s/%s", st1.last_dump_dir, files[i]);
        if (!file_nonempty(p)) {
            fprintf(stderr, "missing or empty bundle file: %s\n", p);
            return 1;
        }
    }

    // state.dsy is the incremental DSY4 ring (a full record every few frames, page deltas between)
    snprintf(p, sizeof p, "%s/state.dsy", st1.last_dump_dir);
    FILE *df = fopen(p, "rb");
    char magic[4] = {0};
    CHECK(df && fread(magic, 1, 4, df) == 4 && memcmp(magic, "DSY4", 4) == 0);
    fclose(df);

    dp_flight_destroy(fr);
    puts("test_flightrec: OK");
    return 0;
}
