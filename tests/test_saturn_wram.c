#include <stdio.h>
#include "../src/platform/saturn/saturn_platform.h"
#include "../src/explore/core.h"
#include "../src/core/coverage.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c); return 1; } } while (0)

enum { BASE = 0x06004000 };
enum { WORD_WRITE, HIGH_BYTE, LOW_BYTE, HIGH_THEN_LOW, SAME_REWRITE };

static int check_write(const char *path, int mode, int overwrite)
{
    SaturnImage image;
    char error[256];
    CHECK(saturn_image_open(&image, path, BASE, BASE, error, sizeof error));
    CHECK(image.size == 0x100);
    DpMachine *m = dp_machine_saturn(&image);
    CHECK(m);
    // Stop before fetching the target, then check the executed opcode via R2.
    unsigned step = 0;
    while (m->pc(m) != BASE + 0x20 && step++ < 16) {
        CHECK(m->run(m));
        if (mode == HIGH_THEN_LOW && overwrite) {
            // The high-byte store runs first, the low-byte store second.
            if (m->pc(m) == BASE + 0x06) {
                CHECK(m->rom_index(m, BASE + 0x20) == -1);
                CHECK(m->rom_index(m, BASE + 0x21) == 0x21);
            }
            if (m->pc(m) == BASE + 0x0c) {
                CHECK(m->rom_index(m, BASE + 0x20) == -1);
                CHECK(m->rom_index(m, BASE + 0x21) == -1);
            }
        }
    }
    CHECK(m->pc(m) == BASE + 0x20);
    int replaced = 0;
    if (overwrite) switch (mode) {
    case WORD_WRITE: case HIGH_THEN_LOW: replaced = 1 | 2; break;
    case HIGH_BYTE: replaced = 1; break;
    case LOW_BYTE: replaced = 2; break;
    case SAME_REWRITE: replaced = 0; break;
    }
    CHECK(m->rom_index(m, BASE + 0x20) == ((replaced & 1) ? -1 : 0x20));
    CHECK(m->rom_index(m, BASE + 0x21) == ((replaced & 2) ? -1 : 0x21));
    DpRegState regs;
    CHECK(m->get_regs(m, &regs) && regs.known[2] == 15);
    uint32_t before = regs.v[2], expected = 7;
    switch (mode) {
    case WORD_WRITE: expected = overwrite ? before : 7; break;
    case HIGH_BYTE: expected = overwrite ? before : 9; break;
    case LOW_BYTE: expected = overwrite ? 9 : 7; break;
    case HIGH_THEN_LOW: expected = overwrite ? before : 7; break;
    case SAME_REWRITE: expected = 7; break;
    }
    CHECK(m->run(m) && m->pc(m) == BASE + 0x22);
    CHECK(m->get_regs(m, &regs) && regs.v[2] == expected);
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
    // outside_rom() looks at the instruction head byte only: rewriting the low byte leaves
    // the head in the image, while the high byte or the whole word takes the instruction outside.
    const int ran_outside = overwrite && (mode == WORD_WRITE || mode == HIGH_BYTE || mode == HIGH_THEN_LOW);
    CHECK(r.exec_outside == (unsigned)ran_outside);
    CHECK(r.exec_wram_rom == 0);
    // Include the preceding NOP, the loop and its delay slot.
    for (unsigned i = 0x1e; i < 0x26; ++i) {
        int is_replaced = (i == 0x20 && (replaced & 1)) || (i == 0x21 && (replaced & 2));
        if (is_replaced) CHECK(!(r.flags[i] & DP_CORE_STATIC));
        CHECK((r.flags[i] & (DP_CORE_NATURAL | DP_CORE_FORCED)) == (is_replaced ? 0 : DP_CORE_NATURAL));
        CHECK((r.src_flags[i] & ((1u << DP_SRC_COUNT) - 1)) == (is_replaced ? 0 : DP_SRC_FORK_NATURAL));
        if (is_replaced)
            CHECK((r.flags[i] & (DP_CORE_START_NATURAL | DP_CORE_START_FORCED)) == 0);
    }
    if (overwrite && mode == HIGH_BYTE) {
        // One instruction runs outside the image, yet its untouched low byte keeps its provenance.
        CHECK((r.flags[0x21] & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_START_NATURAL | DP_CORE_START_FORCED)) ==
              DP_CORE_NATURAL);
        CHECK(r.hits[0x20] == 0 && r.hits[0x21] == 0);
    }
    if (overwrite && mode == LOW_BYTE) {
        // The untouched high byte is still the instruction head; the replaced low byte is not covered.
        CHECK((r.flags[0x20] & (DP_CORE_NATURAL | DP_CORE_START_NATURAL)) ==
              (DP_CORE_NATURAL | DP_CORE_START_NATURAL));
        CHECK(r.hits[0x20] > 0 && r.hits[0x21] == 0);
    }
    if (mode == SAME_REWRITE) {
        CHECK((r.flags[0x20] & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_START_NATURAL | DP_CORE_START_FORCED)) ==
              (DP_CORE_NATURAL | DP_CORE_START_NATURAL));
        CHECK((r.flags[0x21] & (DP_CORE_NATURAL | DP_CORE_FORCED | DP_CORE_START_NATURAL | DP_CORE_START_FORCED)) ==
              DP_CORE_NATURAL);
    }
    dp_core_result_free(&r);
    m->close(m);
    saturn_image_close(&image);
    return 0;
}

int main(int argc, char **argv)
{
    CHECK(argc == 11);
    static const int modes[] = { WORD_WRITE, HIGH_BYTE, LOW_BYTE, HIGH_THEN_LOW, SAME_REWRITE };
    for (unsigned i = 0; i < 5; ++i) {
        CHECK(!check_write(argv[1 + 2 * i], modes[i], 0));
        CHECK(!check_write(argv[2 + 2 * i], modes[i], 1));
    }
    return 0;
}
