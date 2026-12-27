#include <stdio.h>
#include "../src/platform/saturn/saturn_platform.h"
#include "../src/explore/core.h"
#include "../src/core/coverage.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); return 1; } } while (0)

enum { BASE = 0x06004000 };

static int check_write(const char *path, int overwrite)
{
    SaturnImage image;
    char error[256];
    CHECK(saturn_image_open(&image, path, BASE, BASE, error, sizeof error));
    CHECK(image.size == 0x100);
    DpMachine *m = dp_machine_saturn(&image);
    CHECK(m);
    // Stop before fetching the target, then check the executed opcode via R2.
    for (unsigned step = 0; step < 5; ++step) CHECK(m->run(m));
    CHECK(m->pc(m) == BASE + 0x20);
    for (unsigned i = 0x20; i < 0x22; ++i)
        CHECK(m->rom_index(m, BASE + i) == (overwrite ? -1 : (int)i));
    DpRegState regs;
    CHECK(m->get_regs(m, &regs) && regs.known[2] == 15);
    uint32_t before = regs.v[2];
    CHECK(m->run(m) && m->pc(m) == BASE + 0x22);
    CHECK(m->get_regs(m, &regs) && regs.v[2] == (overwrite ? before : 7u));
    m->close(m);

    m = dp_machine_saturn(&image);
    CHECK(m);
    DpCoreConfig cfg;
    dp_core_config_default(&cfg);
    cfg.max_total = 1000;
    cfg.max_path_steps = 32;
    cfg.no_sessions = 1;
    cfg.attract_frames = 0;
    cfg.rom_image = image.bytes;
    cfg.rom_image_size = image.size;
    DpCoreResult r;
    CHECK(dp_core_explore(m, image.size, &cfg, &r));
    CHECK(r.exec_outside == (unsigned)overwrite);
    CHECK(r.exec_wram_rom == 0);
    // Include the preceding NOP, the loop and its delay slot.
    for (unsigned i = 0x1e; i < 0x26; ++i) {
        int replaced = overwrite && (i == 0x20 || i == 0x21);
        if (replaced) CHECK(!(r.flags[i] & DP_CORE_STATIC));
        CHECK((r.flags[i] & (DP_CORE_NATURAL | DP_CORE_FORCED)) == (replaced ? 0 : DP_CORE_NATURAL));
        CHECK((r.src_flags[i] & ((1u << DP_SRC_COUNT) - 1)) == (replaced ? 0 : DP_SRC_FORK_NATURAL));
    }
    dp_core_result_free(&r);
    m->close(m);
    saturn_image_close(&image);
    return 0;
}

int main(int argc, char **argv)
{
    CHECK(argc == 3);
    CHECK(!check_write(argv[1], 0));
    CHECK(!check_write(argv[2], 1));
    return 0;
}
