#include <stdio.h>
#include "../src/platform/saturn/saturn_platform.h"
#include "../src/explore/core.h"
#include "../src/core/coverage.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); return 1; } } while (0)

enum { BASE = 0x06004000 };

static int check_slot(SaturnImage *image, int invert)
{
    DpMachine *m = dp_machine_saturn(image);
    CHECK(m);
    CHECK(m->run(m) && m->pc(m) == BASE + 2);  // CLRT
    if (invert) CHECK(m->invert_condition(m, 0));
    CHECK(m->run(m));  // BF/S includes the PC-relative load in its slot
    CHECK(m->pc(m) == BASE + (invert ? 6 : 0x20));
    DpRegState regs;
    CHECK(m->get_regs(m, &regs));
    CHECK(regs.known[1] == 15 && regs.v[1] == BASE + (invert ? 0x120 : 0x100));
    CHECK(m->run(m) && m->pc(m) == regs.v[1]);  // JMP @R1; NOP
    m->close(m);
    return 0;
}

static int check_range(const DpCoreResult *r, unsigned offset, unsigned length, unsigned expected)
{
    const unsigned sources = ((expected & DP_CORE_NATURAL) ? DP_SRC_FORK_NATURAL : 0) |
                             ((expected & DP_CORE_FORCED) ? DP_SRC_FORK_FORCED : 0);
    for (unsigned i = offset; i < offset + length; ++i) {
        if ((r->flags[i] & (DP_CORE_NATURAL | DP_CORE_FORCED)) != expected ||
            (r->src_flags[i] & ((1u << DP_SRC_COUNT) - 1)) != sources) {
            fprintf(stderr, "offset %x flags %x sources %x expected %x/%x\n",
                    i, r->flags[i], r->src_flags[i], expected, sources);
            return 1;
        }
    }
    return 0;
}

static int explore(SaturnImage *image, int allow_indirect)
{
    DpMachine *m = dp_machine_saturn(image);
    CHECK(m);
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.max_total = 1000;
    cfg.max_path_steps = 32;
    cfg.no_sessions = 1;
    cfg.attract_frames = 0;
    cfg.no_taint_cut = allow_indirect;
    DpCoreResult r;
    CHECK(dp_core_explore(m, image->size, &cfg, &r));
    CHECK(r.forks == 1 && r.taint_cut_indirect == !allow_indirect);
    // Closure finds the fallthrough JMP even when the forced path stops before it.
    CHECK(r.flags[6] & DP_CORE_STATIC);
    CHECK(!(r.flags[0x120] & DP_CORE_STATIC));
    for (unsigned i = 0; i < 4; ++i) {
        CHECK(r.flags[0x60 + i] & DP_CORE_DATA);
        CHECK(!(r.flags[0x48 + i] & DP_CORE_DATA));  // Only natural reads count.
    }
    CHECK(!check_range(&r, 0x20, 4, DP_CORE_NATURAL));
    CHECK(!check_range(&r, 0x100, 4, DP_CORE_NATURAL));
    unsigned forced = allow_indirect ? DP_CORE_FORCED : 0;
    CHECK(!check_range(&r, 6, 4, forced));
    CHECK(!check_range(&r, 0x120, 4, forced));
    dp_core_result_free(&r);
    m->close(m);
    return 0;
}

static int check_table(SaturnImage *image, int disable, int relative)
{
    DpMachine *m = dp_machine_saturn(image);
    CHECK(m);
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.max_total = 1000;
    cfg.max_path_steps = 32;
    cfg.no_sessions = 1;
    cfg.attract_frames = 0;
    cfg.no_dispatch_forks = disable;
    DpCoreResult r;
    CHECK(dp_core_explore(m, image->size, &cfg, &r));
    // The same table may be walked both at dispatch and during final closure.
    CHECK(r.closure_jp_tables && r.closure_jp_entries == 3 * r.closure_jp_tables);
    CHECK(r.dispatch_forks == (disable ? 0u : 3u));
    unsigned forced = disable ? 0 : DP_CORE_FORCED;
    CHECK(!check_range(&r, 0x80, 4, forced));
    CHECK(!check_range(&r, relative ? 0x20 : 0xa0, 4, DP_CORE_NATURAL | forced));
    CHECK(!check_range(&r, 0xc0, 4, forced));
    CHECK(!check_range(&r, 0xe0, 4, 0));
    unsigned width = relative ? 2 : 4;
    unsigned table = relative ? 0xa0 : 0x40;
    for (unsigned i = 0; i < 4 * width; ++i) {
        int selected = i >= width && i < 2 * width;
        CHECK(!!(r.flags[table + i] & DP_CORE_DATA) == selected);
    }
    for (unsigned i = 0; i < 4; ++i) {
        CHECK(!(r.flags[0xe0 + i] & DP_CORE_STATIC));
        if (disable) {
            CHECK(r.flags[0x80 + i] & DP_CORE_STATIC);
            CHECK(r.flags[0xc0 + i] & DP_CORE_STATIC);
        }
    }
    dp_core_result_free(&r);
    m->close(m);
    return 0;
}

static int check_roots(SaturnImage *image, int scan)
{
    DpMachine *m = dp_machine_saturn(image);
    CHECK(m);
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.max_total = 1000;
    cfg.max_path_steps = 32;
    cfg.no_sessions = 1;
    cfg.attract_frames = 0;
    if (scan) {
        cfg.rom_image = image->bytes;
        cfg.rom_image_size = image->size;
    }
    DpCoreResult r;
    CHECK(dp_core_explore(m, image->size, &cfg, &r));
    CHECK(r.static_roots == (scan ? 2u : 0u));
    CHECK(!check_range(&r, 0, 4, DP_CORE_NATURAL));
    for (unsigned offset = 0x20; offset <= 0x60; offset += 0x20) {
        CHECK(!check_range(&r, offset, 8, 0));
        for (unsigned i = 0; i < 8; ++i) {
            // Image hints alone cannot promote a routine to confirmed code.
            CHECK(!(r.flags[offset + i] & DP_CORE_STATIC));
            CHECK(!!r.prov[offset + i] == (scan && offset != 0x40));
        }
    }
    dp_core_result_free(&r);
    m->close(m);
    return 0;
}

int main(int argc, char **argv)
{
    SaturnImage image;
    char error[256];
    CHECK(argc == 5 && saturn_image_open(&image, argv[1], BASE, BASE, error, sizeof error));
    CHECK(image.size == 0x180);
    CHECK(!check_slot(&image, 0));
    CHECK(!check_slot(&image, 1));
    CHECK(!explore(&image, 0));
    CHECK(!explore(&image, 1));
    saturn_image_close(&image);
    for (int relative = 0; relative <= 1; ++relative) {
        CHECK(saturn_image_open(&image, argv[2 + relative], BASE, BASE, error, sizeof error));
        CHECK(!check_table(&image, 1, relative));
        CHECK(!check_table(&image, 0, relative));
        saturn_image_close(&image);
    }
    CHECK(saturn_image_open(&image, argv[4], BASE, BASE, error, sizeof error));
    CHECK(!check_roots(&image, 0));
    CHECK(!check_roots(&image, 1));
    saturn_image_close(&image);
    return 0;
}
